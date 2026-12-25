#include "server_exit.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "combat.h" // isInCombat
#include "critter.h" // critterIsDead / critterGetName
#include "game.h" // GameMode
#include "game_dialog.h" // gameDialogServerNodeActive
#include "map.h" // MapTransition / mapSetExitGate / mapTakeExit / mapGetLoadGeneration
#include "msg_channel.h"
#include "obj_types.h"
#include "object.h" // isExitGridAt
#include "presenter.h"
#include "proto_instance.h" // objectUse
#include "server_control.h" // serverControlSessionForSlot
#include "server_players.h"
#include "server_trade.h" // serverTradeInvolves
#include "tile.h" // tileDistanceBetween
#include "wire_defs.h" // kNoSessionId

namespace fallout {

namespace {

using Clock = std::chrono::steady_clock;

constexpr int kAnswerSeconds = 20;
constexpr int kAskAgainSeconds = 4; // after a "not yet", so crossing a wide exit asks once
constexpr int kMaxSlots = 32;
constexpr int kFirstPromptId = 0x40000000; // apart from the trade's, which count up from 1

bool gPending = false;
MapTransition gTransition;
int gLeaderSlot = -1;
unsigned int gGeneration = 0;
bool gFromGrid = false; // an exit grid; otherwise a ladder, stairs, an elevator or the car
Object* gCar = nullptr; // the trip is the car's
int gFromTile = 0;
int gFromElevation = 0;
int gPromptIds[kMaxSlots]; // 0 = this slot has nothing to answer
int gNextPromptId = kFirstPromptId;
Clock::time_point gDeadline;
Clock::time_point gAskAgainAt;

bool slotPresent(int slot)
{
    Object* actor = playerActorAt(slot);
    return actor != nullptr && playerActorOnline(slot) && !critterIsDead(actor)
        && serverControlSessionForSlot(slot) != kNoSessionId;
}

int slotCount()
{
    return playerActorCount() < kMaxSlots ? playerActorCount() : kMaxSlots;
}

// critterGetName hands out a shared buffer.
void copyName(int slot, char* out, size_t size)
{
    Object* actor = playerActorAt(slot);
    const char* name = actor != nullptr ? critterGetName(actor) : nullptr;
    snprintf(out, size, "%s", name != nullptr && name[0] != '\0' ? name : "Someone");
}

void tellEveryone(const char* text)
{
    for (int slot = 0; slot < slotCount(); slot++) {
        Object* actor = playerActorAt(slot);
        if (actor != nullptr && playerActorOnline(slot)) {
            presenter()->consoleMessageStyled(actor->netId, kMsgChannelSystem, text);
        }
    }
}

// Drop the question and take down every box still up.
void reset()
{
    for (int slot = 0; slot < kMaxSlots; slot++) {
        if (gPromptIds[slot] != 0) {
            Object* actor = slot < playerActorCount() ? playerActorAt(slot) : nullptr;
            if (actor != nullptr) {
                presenter()->promptClose(actor->netId, gPromptIds[slot]);
            }
            gPromptIds[slot] = 0;
        }
    }
    gPending = false;
    gLeaderSlot = -1;
}

bool everyoneAnswered()
{
    for (int slot = 0; slot < slotCount(); slot++) {
        if (gPromptIds[slot] != 0 && slotPresent(slot)) {
            return false;
        }
    }
    return true;
}

void go(const char* why)
{
    MapTransition transition = gTransition;
    Object* leader = playerActorAt(gLeaderSlot);
    fprintf(stderr, "f2_server: exit question: leaving (%s)\n", why);
    reset();
    if (gCar != nullptr) {
        // Its script runs only now, so a "no" leaves the story and the car as they were.
        ServerActorScope scope(leader);
        objectUse(leader, gCar);
        return;
    }
    mapTakeExit(&transition, leader);
}

// Something else may have taken the car off the map while the question was up.
bool carStillHere(int elevation)
{
    for (Object* obj = objectFindFirstAtElevation(static_cast<MapElevation>(elevation)); obj != nullptr;
         obj = objectFindNextAtElevation()) {
        if (obj == gCar) {
            return true;
        }
    }
    return false;
}

// mapSetExitGate's callback: true = hold the trip, we will take it ourselves.
bool holdExit(const MapTransition* transition, Object* actor, Object* car)
{
    const int leader = playerActorSlotOf(actor);
    if (leader < 0 || leader >= kMaxSlots || isInCombat()) {
        return false;
    }

    // The trip is on and the map changes at the end of this beat; one more step on the
    // exit is not a new question.
    if (mapTransitionPending()) {
        return true;
    }

    if (gPending) {
        // Walking onto the same exit is as good as pressing Yes.
        if (leader != gLeaderSlot && transition->map == gTransition.map && car == gCar && gPromptIds[leader] != 0) {
            serverExitAnswer(actor, gPromptIds[leader], true);
        }
        return true;
    }

    bool anyoneElse = false;
    for (int slot = 0; slot < slotCount(); slot++) {
        anyoneElse = anyoneElse || (slot != leader && slotPresent(slot));
    }
    if (!anyoneElse) {
        return false;
    }
    if (Clock::now() < gAskAgainAt) {
        return true;
    }

    gPending = true;
    gTransition = *transition;
    gLeaderSlot = leader;
    gGeneration = mapGetLoadGeneration();
    gCar = car;
    gFromGrid = car == nullptr && isExitGridAt(actor->tile, actor->elevation);
    gFromTile = actor->tile;
    gFromElevation = actor->elevation;
    gDeadline = Clock::now() + std::chrono::seconds(kAnswerSeconds);

    char name[64];
    copyName(leader, name, sizeof(name));
    char title[128];
    snprintf(title, sizeof(title), "%s wants to leave this area.", name);
    int asked = 0;
    for (int slot = 0; slot < slotCount(); slot++) {
        // Somebody in the middle of a trade cannot see the box; they count as ready.
        if (slot == leader || !slotPresent(slot) || serverTradeInvolves(playerActorAt(slot))) {
            continue;
        }
        gPromptIds[slot] = gNextPromptId++;
        if (gNextPromptId <= 0) {
            gNextPromptId = kFirstPromptId;
        }
        presenter()->promptAsk(playerActorAt(slot)->netId, gPromptIds[slot], title, "Are you ready to go?");
        asked++;
    }
    fprintf(stderr, "f2_server: exit question: %s (slot %d) to map %d, asked %d\n", name, leader, transition->map, asked);
    presenter()->consoleMessageStyled(actor->netId, kMsgChannelSystem, "Asking the others if they are ready to go...");
    return true;
}

} // namespace

void serverExitInit()
{
    const char* value = getenv("F2_SERVER_ASK_EXIT");
    if (value == nullptr || atoi(value) == 0) {
        return;
    }
    gAskAgainAt = Clock::now();
    mapSetExitGate(holdExit);
    fprintf(stderr, "f2_server: everybody is asked before the party leaves a map\n");
}

bool serverExitAnswer(Object* actor, int promptId, bool yes)
{
    const int slot = playerActorSlotOf(actor);
    if (!gPending || promptId == 0 || slot < 0 || slot >= kMaxSlots || gPromptIds[slot] != promptId) {
        return false;
    }
    char name[64];
    copyName(slot, name, sizeof(name));
    fprintf(stderr, "f2_server: exit question %d answered %s by %s\n", promptId, yes ? "YES" : "NO", name);
    if (yes) {
        presenter()->promptClose(actor->netId, promptId);
        gPromptIds[slot] = 0;
        return true; // serverExitTick leaves once nobody is left to answer
    }
    gPromptIds[slot] = 0;
    reset();
    gAskAgainAt = Clock::now() + std::chrono::seconds(kAskAgainSeconds);
    char line[160];
    snprintf(line, sizeof(line), "%s isn't ready to leave yet.", name);
    tellEveryone(line);
    return true;
}

bool serverExitWaiting(Object* actor)
{
    return gPending && actor != nullptr && playerActorSlotOf(actor) == gLeaderSlot;
}

void serverExitTick()
{
    if (!gPending) {
        return;
    }
    Object* leader = playerActorAt(gLeaderSlot);
    const char* why = nullptr;
    if (mapGetLoadGeneration() != gGeneration || mapTransitionPending()) {
        why = "the map is changing anyway";
    } else if (!slotPresent(gLeaderSlot)) {
        why = "the player at the exit is gone";
    } else if (isInCombat()) {
        why = "a fight started";
    } else if (gameDialogServerNodeActive()
        || GameMode::isInGameMode(GameMode::kDialog | GameMode::kBarter | GameMode::kWorldmap)) {
        why = "something else took the screen";
    } else if (gFromGrid ? !isExitGridAt(leader->tile, leader->elevation)
                         : leader->elevation != gFromElevation || tileDistanceBetween(leader->tile, gFromTile) > 3) {
        why = "the player walked away from the exit";
    } else if (gCar != nullptr && !carStillHere(gFromElevation)) {
        why = "the car is gone";
    }
    if (why != nullptr) {
        fprintf(stderr, "f2_server: exit question dropped: %s\n", why);
        reset();
        return;
    }
    if (everyoneAnswered()) {
        go("everyone is ready");
    } else if (Clock::now() > gDeadline) {
        go("no answer in time");
    }
}

} // namespace fallout
