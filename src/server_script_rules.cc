#include "server_script_rules.h"

#include <stdio.h>
#include <stdlib.h>

#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "animation.h"
#include "combat.h"
#include "critter.h"
#include "game.h" // gGameGlobalVars
#include "server_loop.h" // serverDedicatedActive
#include "interpreter.h"
#include "interpreter_extra.h"
#include "inventory.h"
#include "item.h"
#include "map.h"
#include "msg_channel.h"
#include "object.h"
#include "perk.h"
#include "party_member.h"
#include "platform_compat.h"
#include "presenter.h"
#include "proto.h"
#include "queue.h"
#include "scripts.h"
#include "server_players.h"
#include "sfall_global_scripts.h"
#include "sfall_global_vars.h"
#include "stat.h"
#include "tile.h"

namespace fallout {

// The two opcodes a script uses to put an item in someone's inventory.
// (Numbers are the frozen bytecode ABI; names come from their registration
// sites in interpreter_extra.cc.)
#define OPCODE_ADD_OBJ_TO_INVEN 0x80D8 // add_obj_to_inven(owner, item)
#define OPCODE_ADD_MULT_OBJS_TO_INVEN 0x8116 // add_mult_objs_to_inven(owner, item, count)
#define OPCODE_SET_GLOBAL_VAR 0x80C6 // set_global_var(var, value)
#define OPCODE_ATTACK_SETUP 0x8143 // attack_setup(attacker, defender)

// ---------------------------------------------------------------------------
// RULE: mirror ARMOR granted to a player actor onto every other player actor.
//
// Scripts hand gear to `dude_obj`, which resolves to the HOST — so the Temple's
// completion suit, and the premade's starting kit, land on P1 alone and every
// other player stands there in their underwear. Extras only appear to "inherit"
// gear when a grant happens to fire BEFORE they are spawned (they are _obj_copy
// of the host at boot), which is why this looked intermittent.
//
// DELIBERATELY NARROW — armor only, by owner ruling. The general "mirror every
// item grant" rule is wrong in two ways this one cannot be:
//   * caps are ITEMS (pid 41), so mirroring them literally prints currency;
//   * a quest token later removed with rm_obj_from_inven(dude_obj, ...) would be
//     removed from the host only, leaving the extras holding ghosts.
// Armor is gear: no economy, and nothing script-critical counts it. When the
// removal side is taught the same trick, this can widen.
//
// This is the v1 stopgap. The real answer is per-player character sheets (each
// player picks their own premade, so starting kit and rewards are per-player by
// construction) — see AGENTS notes / MP_PROPOSAL Ch 15.
// ---------------------------------------------------------------------------

// Pre-hook: the operand stack is untouched, so the arguments are still readable.
// Stack order is the REVERSE of the source call, so depth 0 is the last argument.
static void serverMirrorArmorGrant(int opcode, Program* program)
{
    if (playerActorCount() < 2) {
        return;
    }

    // add_obj_to_inven(owner, item)          -> depth 0 = item,  depth 1 = owner
    // add_mult_objs_to_inven(owner, item, n) -> depth 0 = count, depth 1 = item, depth 2 = owner
    int itemDepth = opcode == OPCODE_ADD_MULT_OBJS_TO_INVEN ? 1 : 0;

    ProgramValue itemValue;
    ProgramValue ownerValue;
    if (!programStackPeekValue(program, itemDepth, &itemValue)
        || !programStackPeekValue(program, itemDepth + 1, &ownerValue)) {
        return;
    }
    if (itemValue.opcode != VALUE_TYPE_PTR || ownerValue.opcode != VALUE_TYPE_PTR) {
        return;
    }

    Object* item = static_cast<Object*>(itemValue.pointerValue);
    Object* owner = static_cast<Object*>(ownerValue.pointerValue);
    if (item == nullptr || owner == nullptr) {
        return;
    }

    // Only a grant aimed at a PLAYER is ours to mirror; NPCs and containers are
    // ordinary world state.
    if (!playerActorIs(owner)) {
        return;
    }
    if (itemGetType(item) != ITEM_TYPE_ARMOR) {
        return;
    }

    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* other = playerActorAt(slot);
        if (other == nullptr || other == owner) {
            continue;
        }

        // A COPY per player — never the granted object itself, which the handler
        // is about to hand to `owner` (and which itemAdd would refuse anyway once
        // it has an owner).
        Object* copy = nullptr;
        if (objectCreateWithProtoId(&copy, ProtoId(item->pid)) != 0 || copy == nullptr) {
            fprintf(stderr, "f2_server: mirror-grant pid=%d slot=%d create FAILED\n", item->pid, slot);
            continue;
        }

        // Inventory-resident, never in the world (objectCreateWithProtoId places it).
        _obj_disconnect(copy, nullptr);
        if (itemAdd(other, copy, 1) != 0) {
            objectDestroy(copy, nullptr);
            fprintf(stderr, "f2_server: mirror-grant pid=%d slot=%d add FAILED\n", item->pid, slot);
            continue;
        }

        fprintf(stderr, "f2_server: mirror-grant pid=%d -> slot=%d net=%d\n",
            item->pid, slot, other->netId);
    }
}

static std::map<int, int> gCompanionOwners; // pid -> slot
static int gLaddieSlot = -1;
static int gJinxedSlot = -1; // the last player seen with the pariah dog's bad luck

// Is this the program compiled from `name` (lower case, no extension)?
static bool programIsNamed(Program* program, const char* name)
{
    if (program == nullptr || program->name == nullptr) {
        return false;
    }
    const char* base = program->name;
    for (const char* ch = program->name; *ch != '\0'; ch++) {
        if (*ch == '\\' || *ch == '/') {
            base = ch + 1;
        }
    }
    size_t length = strlen(name);
    return strlen(base) >= length && compat_strnicmp(base, name, length) == 0
        && (base[length] == '\0' || base[length] == '.');
}

// ---------------------------------------------------------------------------
// RULE: GECKO SKINNING IS THE PARTY'S (GitHub issue 96).
//
// Smiley teaches whoever is talking to him, and a dead gecko asks whether the player who
// struck the last blow was taught. With several players that made one of them the only
// one whose kills left a pelt, and often not the one who had sat through the lesson.
// So the lesson counts for everybody, also for a player who joins later and in a save
// from before this rule: whoever a script asks about has it if anybody in the party has.
// Only this perk. The others scripts hand out are something done to one body.
// ---------------------------------------------------------------------------

#define OPCODE_HAS_TRAIT 0x80F3 // has_trait(type, who, trait)
#define OPCODE_CRITTER_ADD_TRAIT 0x8102 // critter_add_trait(who, type, trait, value)

static void giveGeckoSkinning(Object* player)
{
    if (player == nullptr || perkGetRank(player, PERK_GECKO_SKINNING) > 0) {
        return;
    }
    if (perkAddForce(player, PERK_GECKO_SKINNING) != 0) {
        return;
    }
    fprintf(stderr, "f2_server: gecko skinning shared with slot=%d net=%d\n",
        playerActorSlotOf(player), player->netId);
    presenter()->consoleMessageStyled(player->netId, kMsgChannelReward, "You know how to skin geckos now.");
}

static void serverShareGeckoSkinningLesson(int opcode, Program* program)
{
    ProgramValue value;
    ProgramValue trait;
    ProgramValue type;
    ProgramValue who;
    if (playerActorCount() < 2
        || !programStackPeekValue(program, 0, &value) || value.opcode != VALUE_TYPE_INT || value.integerValue <= 0
        || !programStackPeekValue(program, 1, &trait) || trait.opcode != VALUE_TYPE_INT
        || trait.integerValue != PERK_GECKO_SKINNING
        || !programStackPeekValue(program, 2, &type) || type.opcode != VALUE_TYPE_INT || type.integerValue != 0
        || !programStackPeekValue(program, 3, &who) || who.opcode != VALUE_TYPE_PTR) {
        return;
    }
    Object* student = static_cast<Object*>(who.pointerValue);
    if (student == nullptr || !playerActorIs(student)) {
        return;
    }
    // The student gets it from the command itself.
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* other = playerActorAt(slot);
        if (other != student) {
            giveGeckoSkinning(other);
        }
    }
}

static void serverShareGeckoSkinningAsked(int opcode, Program* program)
{
    ProgramValue trait;
    ProgramValue who;
    ProgramValue type;
    if (playerActorCount() < 2
        || !programStackPeekValue(program, 0, &trait) || trait.opcode != VALUE_TYPE_INT
        || trait.integerValue != PERK_GECKO_SKINNING
        || !programStackPeekValue(program, 1, &who) || who.opcode != VALUE_TYPE_PTR
        || !programStackPeekValue(program, 2, &type) || type.opcode != VALUE_TYPE_INT || type.integerValue != 0) {
        return;
    }
    Object* player = static_cast<Object*>(who.pointerValue);
    if (player == nullptr || !playerActorIs(player) || perkGetRank(player, PERK_GECKO_SKINNING) > 0) {
        return;
    }
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* other = playerActorAt(slot);
        if (other != nullptr && perkGetRank(other, PERK_GECKO_SKINNING) > 0) {
            giveGeckoSkinning(player);
            return;
        }
    }
}

// ---------------------------------------------------------------------------
// RULE: THE TEMPLE'S LAST GUARD TAKES EVERYBODY'S THINGS (GitHub issue 94).
//
// Cameron puts what the player carries in the chest outside, locks the door and fights
// with bare hands. He emptied the pack of the one who talked to him, and the rest of the
// party stood there with their spears. The same chest gives everything back afterwards.
// Only this script: the others that empty a player's pack (a boxing match, a duel in San
// Francisco) mean the one player who goes in.
// ---------------------------------------------------------------------------

#define OPCODE_MOVE_OBJ_INVEN_TO_OBJ 0x8147 // move_obj_inven_to_obj(from, to)

static void serverTempleGuardTakesAll(int opcode, Program* program)
{
    ProgramValue to;
    ProgramValue from;
    if (playerActorCount() < 2 || !programIsNamed(program, "actemvil")
        || !programStackPeekValue(program, 0, &to) || to.opcode != VALUE_TYPE_PTR || to.pointerValue == nullptr
        || !programStackPeekValue(program, 1, &from) || from.opcode != VALUE_TYPE_PTR) {
        return;
    }
    Object* chest = static_cast<Object*>(to.pointerValue);
    Object* talker = static_cast<Object*>(from.pointerValue);
    if (talker == nullptr || !playerActorIs(talker)) {
        return;
    }
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* other = playerActorAt(slot);
        if (other == nullptr || other == talker || !playerActorOnline(slot)) {
            continue;
        }
        ServerActorScope scope(other);
        scriptMoveInventory(other, chest);
        fprintf(stderr, "f2_server: the temple guard took the things of slot=%d net=%d\n", slot, other->netId);
        presenter()->consoleMessageStyled(other->netId, kMsgChannelReward, "Your things are in the chest outside.");
    }
}

// ---------------------------------------------------------------------------
// RULE: THE BOXING RING IS FOR ONE PLAYER (GitHub issues 50 and 51).
//
// Stuart Little sets a timer when somebody signs up, and from there on timers, the announcer
// and the boxer do everything to "the player": take the gear, tie the gloves on, stand them
// in the corner, count their punches, bite the ear off. A timer does not know who set it, so
// every step picked whoever stood closest, and moving one player into the ring brought the
// rest of the party along. Whoever talked to Stuart when he set the timer is the one now.
// ---------------------------------------------------------------------------

#define OPCODE_ADD_TIMER_EVENT 0x80F0 // add_timer_event(who, ticks, param)

#define MATCH_TIMER_START 46 // Stuart's: gear off, gloves on, into the corner
#define MATCH_TIMER_OVER 34 // Stuart's: the purse, and his talk
#define MATCH_TIMER_CLEANUP 211 // the announcer's: gloves off, gear back, out of the ring

#define GVAR_MATCH_STATUS static_cast<GameGlobalVar>(510) // fight_status: 0 undecided, above 0 won, below 0 lost

static int gMatchFighterSlot = -1;
static unsigned int gMatchMap = 0;
static bool gMatchInRing = false;
static bool gMatchLeft = false; // the boxer's game is gone, the match is being closed
static bool gMatchGearTaken = false;
static bool gMatchCleaned = false;
static int gMatchListenerSlot = -1; // hears the closing talk instead of a boxer who left

static bool programRunsTheMatch(Program* program)
{
    return programIsNamed(program, "ncstulit") || programIsNamed(program, "ncanounc")
        || programIsNamed(program, "ncprzftr");
}

// The Dragon's and Lo Pan's duels in San Francisco, and Merk's fight with Lenny in NCR. The
// challenger is remembered from the moment their things are put away (or the fight is set up)
// until the things are back.
static int gDuelSlot = -1;
static unsigned int gDuelMap = 0;
static Object* gDuelBox = nullptr; // holds the things; nullptr once they are given back
static const char* gDuelScript = nullptr;
static int gDuelSid = -1; // the master's script

#define DUEL_TIMER_LOST 4 // fcdragon / fclopan: the challenger is beaten
#define DUEL_BOX_LVAR 16 // fcdragon / fclopan: the box the things are in

static const char* duelScriptName(Program* program)
{
    return programIsNamed(program, "fcdragon") ? "fcdragon"
        : programIsNamed(program, "fclopan")   ? "fclopan"
        : programIsNamed(program, "scmerk")    ? "scmerk"
                                               : nullptr;
}

static bool duelIsLenny()
{
    return gDuelScript != nullptr && strcmp(gDuelScript, "scmerk") == 0;
}

static Object* duelFighter()
{
    if (gDuelSlot < 0 || gDuelMap != mapGetLoadGeneration()) {
        gDuelSlot = -1;
        return nullptr;
    }
    return playerActorAt(gDuelSlot);
}

static void serverDuelThings(int opcode, Program* program)
{
    ProgramValue to;
    ProgramValue from;
    const char* script = playerActorCount() < 2 ? nullptr : duelScriptName(program);
    if (script == nullptr
        || !programStackPeekValue(program, 0, &to) || to.opcode != VALUE_TYPE_PTR || to.pointerValue == nullptr
        || !programStackPeekValue(program, 1, &from) || from.opcode != VALUE_TYPE_PTR || from.pointerValue == nullptr) {
        return;
    }
    Object* source = static_cast<Object*>(from.pointerValue);
    Object* target = static_cast<Object*>(to.pointerValue);
    if (playerActorIs(source)) {
        gDuelSlot = playerActorSlotOf(source);
        gDuelMap = mapGetLoadGeneration();
        gDuelBox = target;
        gDuelScript = script;
        Object* master = scriptGetSelf(program);
        gDuelSid = master != nullptr ? master->sid : -1;
        fprintf(stderr, "f2_server: a duel for slot=%d net=%d\n", gDuelSlot, source->netId);
    } else if (playerActorIs(target) && duelFighter() != nullptr) {
        gDuelBox = nullptr;
        if (duelIsLenny()) {
            fprintf(stderr, "f2_server: the duel of slot=%d gives the things back\n", gDuelSlot);
            gDuelSlot = -1;
        }
    }
}

// Merk moves the weapons into his box one kind at a time, then sets the fight up.
static Object* gLennyBox = nullptr;
static unsigned int gLennyMap = 0;

static void serverLennyThings(int opcode, Program* program)
{
    ProgramValue owner;
    if (playerActorCount() < 2 || !programIsNamed(program, "scmerk")
        || !programStackPeekValue(program, 2, &owner) || owner.opcode != VALUE_TYPE_PTR || owner.pointerValue == nullptr
        || playerActorIs(static_cast<Object*>(owner.pointerValue))) {
        return;
    }
    gLennyBox = static_cast<Object*>(owner.pointerValue);
    gLennyMap = mapGetLoadGeneration();
}

static void serverLennyBegins(int opcode, Program* program)
{
    ProgramValue defender;
    if (playerActorCount() < 2 || !programIsNamed(program, "scmerk")
        || !programStackPeekValue(program, 0, &defender) || defender.opcode != VALUE_TYPE_PTR) {
        return;
    }
    Object* fighter = static_cast<Object*>(defender.pointerValue);
    if (fighter == nullptr || !playerActorIs(fighter)) {
        return;
    }
    gDuelSlot = playerActorSlotOf(fighter);
    gDuelMap = mapGetLoadGeneration();
    gDuelBox = gLennyMap == gDuelMap ? gLennyBox : nullptr;
    gDuelScript = duelScriptName(program);
    gDuelSid = -1;
    fprintf(stderr, "f2_server: a duel for slot=%d net=%d\n", gDuelSlot, fighter->netId);
}

// Merk hides the party's companions for the fight and shows them again in his closing talk.
static void showCompanions()
{
    for (Object* object = objectFindFirst(); object != nullptr; object = objectFindNext()) {
        if ((object->flags & OBJECT_HIDDEN) != OBJECT_NONE && !playerActorIs(object) && objectIsPartyMember(object)) {
            objectShow(object, nullptr);
        }
    }
}

// The challenger dies or leaves: their things go back to them now. The script would only do it
// for somebody who is still standing there, and takes no new things while it has a box.
static void duelGiveBack(Object* player)
{
    Object* fighter = duelFighter();
    if (fighter == nullptr || player != fighter) {
        return;
    }
    bool lenny = duelIsLenny();
    if (lenny) {
        showCompanions();
    }
    if (gDuelBox == nullptr) {
        gDuelSlot = lenny ? -1 : gDuelSlot;
        return;
    }
    scriptMoveInventory(gDuelBox, fighter);
    // Merk's box is part of the map and serves again.
    if (!lenny) {
        objectDestroy(gDuelBox, nullptr);
    }
    gDuelBox = nullptr;
    if (gDuelSid != -1) {
        ProgramValue none(0);
        scriptSetLocalVar(gDuelSid, DUEL_BOX_LVAR, none);
    }
    fprintf(stderr, "f2_server: the duel of slot=%d gives the things back\n", gDuelSlot);
    if (lenny) {
        gDuelSlot = -1;
    }
}

// A dead challenger is still the one the master's script means.
void serverMatchPlayerDied(Object* player)
{
    duelGiveBack(player);
}

static void serverMatchForget()
{
    if (gMatchFighterSlot >= 0) {
        fprintf(stderr, "f2_server: the boxing match of slot=%d is over\n", gMatchFighterSlot);
    }
    gMatchFighterSlot = -1;
    gMatchInRing = false;
    gMatchLeft = false;
}

Object* serverMatchFighter()
{
    if (gMatchFighterSlot < 0) {
        return nullptr;
    }
    Object* fighter = playerActorAt(gMatchFighterSlot);
    if (fighter == nullptr || gMatchMap != mapGetLoadGeneration()) {
        serverMatchForget();
        return nullptr;
    }
    return fighter;
}

Object* serverMatchFighterFor(Program* program)
{
    if (gDuelSlot >= 0 && program != nullptr) {
        const char* script = duelScriptName(program);
        if (script != nullptr && script == gDuelScript) {
            return duelFighter();
        }
    }
    return gMatchFighterSlot >= 0 && programRunsTheMatch(program) ? serverMatchFighter() : nullptr;
}

Object* serverMatchWatched()
{
    // Not Merk's fight: Lenny goes for whoever is in the basement, and they must have their turns.
    Object* fighter = duelFighter();
    if (fighter == nullptr || duelIsLenny() || gDuelBox == nullptr) {
        fighter = gMatchFighterSlot >= 0 && gMatchInRing ? serverMatchFighter() : nullptr;
    }
    return fighter != nullptr && !critterIsDead(fighter) ? fighter : nullptr;
}

bool serverMatchSitsOut(Object* actor)
{
    Object* fighter = serverMatchWatched();
    return fighter != nullptr && actor != fighter && playerActorIs(actor);
}

bool serverMatchMovesAlone(Program* program)
{
    // Merk takes the whole party to the basement and back.
    return !programIsNamed(program, "scmerk") && serverMatchFighterFor(program) != nullptr;
}

bool serverMatchHoldsThings()
{
    Object* fighter = duelFighter();
    if (fighter != nullptr && (gDuelBox != nullptr || duelIsLenny())) {
        return true;
    }
    fighter = serverMatchFighter();
    return fighter != nullptr && !critterIsDead(fighter) && (gMatchInRing || (gMatchGearTaken && !gMatchCleaned));
}

Object* serverLennyTalk(Object* speaker)
{
    Object* fighter = duelFighter();
    Script* script;
    ProgramValue lennyDead;
    if (fighter == nullptr || !duelIsLenny() || speaker == nullptr || critterIsDead(fighter)
        || scriptGetScript(speaker->sid, &script) == -1 || !programIsNamed(script->program, "scmerk")
        || mapGetGlobalVar(2, lennyDead) != 0 || lennyDead.integerValue != 1) {
        return nullptr;
    }
    return fighter;
}

bool serverMatchInRing()
{
    if (!gMatchInRing) {
        return false;
    }
    Object* fighter = serverMatchFighter();
    return fighter != nullptr && !critterIsDead(fighter);
}

void serverMatchPlayerLeft(Object* player)
{
    if (player == duelFighter()) {
        duelGiveBack(player);
        gDuelSlot = -1;
    }
    if (gMatchFighterSlot >= 0 && player == serverMatchFighter()) {
        gMatchInRing = false;
        gMatchLeft = true;
        fprintf(stderr, "f2_server: the boxer of slot=%d left, the match is lost\n", gMatchFighterSlot);
    }
}

bool serverMatchHoldsBody(int slot)
{
    return gMatchLeft && slot == gMatchFighterSlot && serverMatchFighter() != nullptr;
}

// The announcer, whose last step undoes what the start of a match did.
static Object* serverMatchAnnouncer()
{
    Object* announcer = nullptr;
    for (Object* object = objectFindFirst(); object != nullptr; object = objectFindNext()) {
        Script* script;
        if (object->sid != -1 && scriptGetScript(object->sid, &script) != -1
            && script->program != nullptr && programIsNamed(script->program, "ncanounc")) {
            announcer = object;
        }
    }
    return announcer;
}

// Once a beat. A boxer who is gone loses: the round stops, and the script's own cleanup
// runs at once, instead of the next round's bell against an empty corner.
void serverMatchCloseLeft(int listenerSlot)
{
    Object* fighter = gMatchLeft ? serverMatchFighter() : nullptr;
    if (fighter == nullptr) {
        return;
    }
    if (isInCombat()) {
        _game_user_wants_to_quit = GAME_QUIT_REQUEST_END_COMBAT;
        return;
    }
    if (!gMatchGearTaken) {
        return; // Stuart's starting timer is about to run
    }
    Object* announcer = serverMatchAnnouncer();
    Script* script;
    if (!gMatchCleaned && announcer != nullptr && scriptGetScript(announcer->sid, &script) != -1) {
        if (gameGetGlobalVar(GVAR_MATCH_STATUS) == 0) {
            gameSetGlobalVar(GVAR_MATCH_STATUS, -1);
        }
        queueRemoveEventsByType(announcer, EVENT_TYPE_SCRIPT);
        // He is off the screen during a round, and his script does nothing while he is.
        objectShow(announcer, nullptr);
        ServerActorScope scope(fighter);
        script->fixedParam = MATCH_TIMER_CLEANUP;
        scriptExecProc(announcer->sid, SCRIPT_PROC_TIMED);
    }
    gMatchListenerSlot = listenerSlot;
    gMatchLeft = false;
}

void serverMatchTimerRan(Program* program, int param)
{
    // A lost duel ends with no talk.
    if (gDuelSlot >= 0 && gDuelBox == nullptr && param == DUEL_TIMER_LOST && duelScriptName(program) != nullptr) {
        gDuelSlot = -1;
    }
    if (gMatchFighterSlot < 0) {
        return;
    }
    if (param == MATCH_TIMER_START && programIsNamed(program, "ncstulit")) {
        gMatchGearTaken = true;
    }
    if (param == MATCH_TIMER_CLEANUP && programIsNamed(program, "ncanounc")) {
        gMatchCleaned = true;
    }
    if (param == MATCH_TIMER_OVER && programIsNamed(program, "ncstulit")) {
        gMatchInRing = false;
    }
}

Object* serverMatchTalk(Object* speaker)
{
    // The Dragon's words after a won duel are for the one who fought it.
    if (gDuelSlot >= 0 && gDuelBox == nullptr && speaker != nullptr) {
        Script* script;
        if (scriptGetScript(speaker->sid, &script) != -1 && duelScriptName(script->program) == gDuelScript) {
            Object* fighter = duelFighter();
            gDuelSlot = -1;
            return fighter != nullptr && !critterIsDead(fighter) ? fighter : nullptr;
        }
    }
    if (gMatchFighterSlot < 0 || gMatchInRing || speaker == nullptr) {
        return nullptr;
    }
    Script* script;
    if (scriptGetScript(speaker->sid, &script) == -1 || !programIsNamed(script->program, "ncstulit")) {
        return nullptr;
    }
    Object* fighter = serverMatchFighter();
    if (fighter == nullptr) {
        return nullptr;
    }
    serverMatchForget();
    if (gMatchListenerSlot >= 0) {
        Object* listener = playerActorAt(gMatchListenerSlot);
        if (listener != nullptr && !critterIsDead(listener)) {
            return listener;
        }
    } else if (!critterIsDead(fighter)) {
        return fighter;
    }
    // Dead in the ring, or gone: somebody has to hear him out, or everybody waits for an answer.
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* other = playerActorAt(slot);
        if (other != nullptr && playerActorOnline(slot) && !critterIsDead(other)) {
            return other;
        }
    }
    return nullptr;
}

struct DialogOpener {
    Object* speaker;
    int slot;
};
// Two ways to ask for a conversation (talk, dialogue_system_enter) can be pending at once.
static DialogOpener gDialogOpeners[4];
static int gDialogOpenerNext = 0;
static Object* gDialogPlayer = nullptr;

void serverDialogNoteOpener(Program* program, Object* speaker, Object* actor)
{
    if (actor == nullptr) {
        actor = playerInteractionActor();
    }
    if (actor == nullptr) {
        actor = serverActorContext();
    }
    if (actor == nullptr && program != nullptr) {
        Script* script;
        if (scriptGetScript(scriptGetSid(program), &script) != -1) {
            actor = script->source;
        }
    }

    int index = -1;
    for (int i = 0; i < 4; i++) {
        if (gDialogOpeners[i].speaker == speaker) {
            index = i;
        }
    }
    if (index == -1) {
        index = gDialogOpenerNext;
        gDialogOpenerNext = (gDialogOpenerNext + 1) % 4;
    }
    gDialogOpeners[index].speaker = speaker;
    gDialogOpeners[index].slot = actor != nullptr && playerActorIs(actor) ? playerActorSlotOf(actor) : -1;
}

Object* serverDialogTakeOpener(Object* speaker)
{
    for (DialogOpener& opener : gDialogOpeners) {
        if (speaker != nullptr && opener.speaker == speaker) {
            opener.speaker = nullptr;
            return opener.slot >= 0 ? playerActorAt(opener.slot) : nullptr;
        }
    }
    return nullptr;
}

void serverDialogSetPlayer(Object* player)
{
    gDialogPlayer = player;
}

// Scenes run on timers of a few seconds. Anything longer is a heartbeat or a later event,
// and must not stay with one player; the depth bounds a short one that re-arms for ever.
#define SCENE_TIMER_MAX_DELAY 100
#define SCENE_TIMER_MAX_DEPTH 64

struct SceneTimer {
    int sid;
    int param;
    int slot;
    int depth;
};
static std::vector<SceneTimer> gSceneTimers;
static SceneTimer gRunningSceneTimer = { -1, 0, -1, 0 };
// The timers around it. A scene that lets hours go by (Sonora's council) runs every timer that
// comes due meanwhile inside its own, and goes on with its own player afterwards (bugs/145).
static std::vector<SceneTimer> gOuterSceneTimers;
// The extra player whose borrowed script is running (ServerPlayerScript).
static Object* gOwnScriptPlayer = nullptr;

void serverSceneTimerArmed(int sid, int param, int delay)
{
    for (size_t i = 0; i < gSceneTimers.size(); i++) {
        if (gSceneTimers[i].sid == sid && gSceneTimers[i].param == param) {
            gSceneTimers.erase(gSceneTimers.begin() + i);
            break;
        }
    }

    Object* actor = serverActorContext();
    if (actor == nullptr || delay > SCENE_TIMER_MAX_DELAY || playerActorCount() < 2) {
        return;
    }

    if (actor == gDialogPlayer || actor == gOwnScriptPlayer) {
        gSceneTimers.push_back({ sid, param, playerActorSlotOf(actor), 0 });
    } else if (gRunningSceneTimer.sid == sid && actor == playerActorAt(gRunningSceneTimer.slot)
        && gRunningSceneTimer.depth < SCENE_TIMER_MAX_DEPTH) {
        gSceneTimers.push_back({ sid, param, gRunningSceneTimer.slot, gRunningSceneTimer.depth + 1 });
    }
}

Object* serverSceneTimerBegin(int sid, int param)
{
    gOuterSceneTimers.push_back(gRunningSceneTimer);
    gRunningSceneTimer = { -1, 0, -1, 0 };
    for (size_t i = 0; i < gSceneTimers.size(); i++) {
        if (gSceneTimers[i].sid == sid && gSceneTimers[i].param == param) {
            SceneTimer timer = gSceneTimers[i];
            gSceneTimers.erase(gSceneTimers.begin() + i);
            Object* actor = playerActorAt(timer.slot);
            if (actor == nullptr || critterIsDead(actor) || !playerActorOnline(timer.slot)) {
                return nullptr;
            }
            gRunningSceneTimer = timer;
            return actor;
        }
    }
    return nullptr;
}

void serverSceneTimerEnd()
{
    gRunningSceneTimer = { -1, 0, -1, 0 };
    if (!gOuterSceneTimers.empty()) { // empty when the timer that ends loaded another world
        gRunningSceneTimer = gOuterSceneTimers.back();
        gOuterSceneTimers.pop_back();
    }
}

void serverScriptRulesForget()
{
    gCompanionOwners.clear();
    gDuelSlot = -1;
    gDuelScript = nullptr;
    gLennyBox = nullptr;
    gMatchFighterSlot = -1;
    gLaddieSlot = -1;
    gJinxedSlot = -1;
    for (DialogOpener& opener : gDialogOpeners) {
        opener.speaker = nullptr;
    }
    gSceneTimers.clear();
    gOuterSceneTimers.clear();
    serverSceneTimerEnd();
}

ServerPlayerScript::ServerPlayerScript(Object* player)
    : _sid(player != nullptr ? player->sid : -1)
{
    Object* first = playerActorAt(0);
    Script* script;
    if (_sid != -1 || player == nullptr || first == nullptr || player == first || !playerActorIs(player)
        || scriptGetScript(first->sid, &script) == -1) {
        return;
    }
    _sid = first->sid;
    _borrowed = true;
    _owner = script->owner;
    _source = script->source;
    script->owner = player;
    _previous = gOwnScriptPlayer;
    gOwnScriptPlayer = player;
}

ServerPlayerScript::~ServerPlayerScript()
{
    Script* script;
    if (!_borrowed) {
        return;
    }
    gOwnScriptPlayer = _previous;
    if (scriptGetScript(_sid, &script) != -1) {
        script->owner = _owner;
        script->source = _source;
    }
}

Object* serverPartyCarrier(Program* program, Object* object, ProtoId protoId)
{
    constexpr int kGeckPid = 366;
    if (protoId.pid() != kGeckPid || object == nullptr || !playerActorIs(object)
        || !programIsNamed(program, "obj_dude") || objectGetCarriedObjectByProtoId(object, protoId) != nullptr) {
        return object;
    }
    // Players only, in the game or not; what a companion carries does not count, as in vanilla.
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* player = playerActorAt(slot);
        if (player != nullptr && objectGetCarriedObjectByProtoId(player, protoId) != nullptr) {
            return player;
        }
    }
    return object;
}

// Which script asks for the pieces of one thing, and how many it wants to see on one player.
struct SharedPieces {
    const char* name;
    int pid;
    int needed;
};

static const SharedPieces kSharedPieces[] = {
    { "obj_dude", 447, 4 }, // Sonora: the four pieces of the treasure map
    { "afgold", 447, 3 }, // Sonora: the man who has the last piece wants to see the others
};

void serverPartyGatherPieces(Program* program, Object* object, ProtoId protoId)
{
    if (object == nullptr || playerActorCount() < 2 || !playerActorIs(object)) {
        return;
    }
    for (const SharedPieces& pieces : kSharedPieces) {
        if (protoId.pid() != pieces.pid || !programIsNamed(program, pieces.name)) {
            continue;
        }
        int total = 0;
        for (int slot = 0; slot < playerActorCount(); slot++) {
            Object* player = playerActorAt(slot);
            total += player != nullptr ? objectGetCarriedQuantityByProtoId(player, protoId) : 0;
        }
        if (total < pieces.needed || objectGetCarriedQuantityByProtoId(object, protoId) >= pieces.needed) {
            return;
        }
        for (int slot = 0; slot < playerActorCount(); slot++) {
            Object* player = playerActorAt(slot);
            if (player == nullptr || player == object) {
                continue;
            }
            while (Object* item = objectGetCarriedObjectByProtoId(player, protoId)) {
                int quantity = itemGetQuantity(player, item);
                if (quantity <= 0 || itemMoveForce(player, object, item, quantity) != 0) {
                    break; // in a bag: stays where it is
                }
            }
        }
        return;
    }
}

void serverCompanionNoteOwner(Object* companion, Object* player)
{
    int slot = playerActorSlotOf(player);
    if (companion != nullptr && slot >= 0 && playerActorCount() >= 2) {
        gCompanionOwners[companion->pid] = slot;
    }
}

Object* serverCompanionOwner(Program* program, Object* companion)
{
    int slot = -1;
    auto it = gCompanionOwners.find(companion->pid);
    if (it != gCompanionOwners.end()) {
        slot = it->second;
    } else if (programIsNamed(program, "mcladdie")) {
        slot = gLaddieSlot;
    }
    return slot >= 0 && slot < playerActorCount() && playerActorOnline(slot) ? playerActorAt(slot) : nullptr;
}

Object* serverJinxedPlayer(Program* program, Object* object)
{
    if (playerActorCount() < 2 || !programIsNamed(program, "ecpariah") || !playerActorIs(object)) {
        return object;
    }
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* player = playerActorAt(slot);
        if (player != nullptr && perkGetRank(player, PERK_JINXED) > 0) {
            gJinxedSlot = slot;
            return player;
        }
    }
    // The dying dog takes the perk away first and gives the luck back after it.
    Object* player = gJinxedSlot >= 0 ? playerActorAt(gJinxedSlot) : nullptr;
    return player != nullptr ? player : object;
}

#define GVAR_ETTU_NIGHT_PERSON 4988 // 0 no trait, 1 day, 2 night: the points are given

bool serverScriptIsEtTuMechanics(Program* program)
{
    return serverDedicatedActive() && programIsNamed(program, "gl_fo1mechanics");
}

// Saved with the world, as the script's own variable is.
static std::string nightSwitchKey(int slot)
{
    return "cpnight" + std::to_string(slot);
}

static int nightSwitchSlot(Program* program, int var)
{
    if (var != GVAR_ETTU_NIGHT_PERSON || !serverScriptIsEtTuMechanics(program)) {
        return -1;
    }

    // A world from before 2.0.2 has the one variable, about the player its script was tied to.
    int moved = 0;
    if (!sfall_gl_vars_fetch("cpnightM", moved)) {
        sfall_gl_vars_store("cpnightM", 1);
        int old = gameGetGlobalVar(static_cast<GameGlobalVar>(var));
        if (old != 0) {
            int slot = playerActorSlotOf(sfall_gl_scr_player(program));
            sfall_gl_vars_store(nightSwitchKey(slot >= 0 ? slot : 0).c_str(), old);
        }
    }
    return playerActorSlotOf(scriptContextDude(program));
}

bool serverNightSwitchGet(Program* program, int var, int* value)
{
    int slot = nightSwitchSlot(program, var);
    if (slot < 0) {
        return false;
    }
    *value = 0;
    sfall_gl_vars_fetch(nightSwitchKey(slot).c_str(), *value);
    if (*value > 0) {
        // The two skill points a level are not saved, and after a load the script gives them
        // to one player only.
        pcSetSkillPointsPerLevelModifier(playerActorAt(slot), 2);
    }
    return true;
}

bool serverNightSwitchSet(Program* program, int var, int value)
{
    int slot = nightSwitchSlot(program, var);
    if (slot < 0) {
        return false;
    }
    sfall_gl_vars_store(nightSwitchKey(slot).c_str(), value);
    if (value == 0) {
        pcSetSkillPointsPerLevelModifier(playerActorAt(slot), 0); // the trait is gone (Mutate!)
    }
    return true;
}

static void lookAtEtTuTraits(Program* program, Object* player)
{
    ServerActorScope scope(player);
    for (const char* name : { "night_person", "skilled" }) {
        int procedure = programFindProcedure(program, name);
        if (procedure != -1) {
            programExecuteProcedure(program, procedure);
        }
    }
}

void serverScreenChangedForOthers(Program* program, Object* done)
{
    if (playerActorCount() < 2 || !serverScriptIsEtTuMechanics(program)) {
        return;
    }
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* player = playerActorAt(slot);
        if (player != nullptr && player != done && playerActorOnline(slot) && !critterIsDead(player)) {
            lookAtEtTuTraits(program, player);
        }
    }
}

void serverBeforeLevelUp(Object* player)
{
    if (!serverDedicatedActive() || !playerActorIs(player)) {
        return;
    }
    Program* program = sfall_gl_scr_find(serverScriptIsEtTuMechanics);
    if (program != nullptr) {
        lookAtEtTuTraits(program, player);
    }
}

static int slaveBuyersCustomerSlot(Program* program)
{
    if (playerActorCount() < 2
        || !(programIsNamed(program, "dcmetzge") || programIsNamed(program, "ncbigjes") || programIsNamed(program, "vcbarkus"))) {
        return -1;
    }
    return playerActorSlotOf(scriptContextDude(program));
}

static bool belongsToAnother(Object* companion, int customer)
{
    int owner = companion != nullptr && customer >= 0 ? partyMemberOwnerSlot(companion) : -1;
    return owner >= 0 && owner != customer;
}

bool serverCompanionNotForSale(Program* program, Object* companion)
{
    return belongsToAnother(companion, slaveBuyersCustomerSlot(program));
}

int serverCompanionsNotForSale(Program* program)
{
    int customer = slaveBuyersCustomerSlot(program);
    int count = 0;
    for (int index = 1; customer >= 0 && index < partyMemberCount(); index++) {
        // Counted as _getPartyMemberCount does.
        Object* member = partyMemberAt(index);
        if (member != nullptr && ProtoId(member).objectType() == OBJ_TYPE_CRITTER && !critterIsDead(member)
            && (member->flags & OBJECT_HIDDEN) == OBJECT_NONE && belongsToAnother(member, customer)) {
            count++;
        }
    }
    return count;
}

// Balthas promises the dog in his conversation; the dog joins by itself later.
#define GVAR_LADDIE_PROMISED 126

static void serverLaddiePromised(int opcode, Program* program)
{
    ProgramValue value;
    ProgramValue var;
    if (playerActorCount() < 2 || !programIsNamed(program, "mcbaltha")
        || !programStackPeekValue(program, 0, &value) || value.opcode != VALUE_TYPE_INT || value.integerValue != 1
        || !programStackPeekValue(program, 1, &var) || var.opcode != VALUE_TYPE_INT
        || var.integerValue != GVAR_LADDIE_PROMISED) {
        return;
    }
    gLaddieSlot = playerActorSlotOf(scriptContextDude(program));
}

static void serverMatchBegins(int opcode, Program* program)
{
    ProgramValue param;
    if (playerActorCount() < 2 || !programIsNamed(program, "ncstulit")
        || !programStackPeekValue(program, 0, &param) || param.opcode != VALUE_TYPE_INT
        || param.integerValue != MATCH_TIMER_START) {
        return;
    }
    Object* fighter = scriptContextDude(program);
    int slot = playerActorSlotOf(fighter);
    if (slot < 0) {
        return;
    }
    gMatchFighterSlot = slot;
    gMatchMap = mapGetLoadGeneration();
    gMatchInRing = true;
    gMatchLeft = false;
    gMatchGearTaken = false;
    gMatchCleaned = false;
    gMatchListenerSlot = -1;
    fprintf(stderr, "f2_server: a boxing match for slot=%d net=%d\n", slot, fighter->netId);
    for (int index = 0; index < playerActorCount(); index++) {
        Object* other = playerActorAt(index);
        if (other != nullptr && other != fighter && playerActorOnline(index)) {
            char line[160];
            snprintf(line, sizeof(line), "%s is going into the ring. You are watching this one.", critterGetName(fighter));
            presenter()->consoleMessageStyled(other->netId, kMsgChannelSystem, line);
        }
    }
}

// ---------------------------------------------------------------------------
// RULE: WHEN THE OIL RIG BLOWS, THE PARTY DIES.
//
// The rig's maps end the game if the party is still there ten minutes after the reactor. A
// server does not end, so the players die and the party-wipe rules take over.
// ---------------------------------------------------------------------------

#define OPCODE_METARULE 0x810B // metarule(rule, param)
#define RULE_SIGNAL_END_GAME 13
#define GVAR_RIG_COUNTDOWN 498 // game time the reactor went
#define RIG_COUNTDOWN_TICKS (10 * 60 * 10)

static bool gCountdownWiped = false;

// The six maps' own scripts. The variable's number means something else in another game.
static bool programIsOnTheRig(Program* program)
{
    for (const char* name : { "encdet", "encdock", "encfite", "encgd", "encpres", "encretr", "enctrp" }) {
        if (programIsNamed(program, name)) {
            return true;
        }
    }
    return false;
}

static bool killTheParty()
{
    bool killed = false;
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* actor = playerActorAt(slot);
        if (actor != nullptr && playerActorOnline(slot) && !critterIsDead(actor)) {
            killed = true;
            critterKill(actor, ANIM_INVALID, true);
        }
    }
    return killed;
}

static void serverRigBlows(int opcode, Program* program)
{
    ProgramValue rule;
    if (!serverDedicatedActive() || !programIsOnTheRig(program) || !programStackPeekValue(program, 1, &rule) || rule.opcode != VALUE_TYPE_INT
        || rule.integerValue != RULE_SIGNAL_END_GAME || gGameGlobalVarsLength <= GVAR_RIG_COUNTDOWN
        || gGameGlobalVars[GVAR_RIG_COUNTDOWN] == 0
        || gameTimeGetTime() - gGameGlobalVars[GVAR_RIG_COUNTDOWN] < RIG_COUNTDOWN_TICKS) {
        return;
    }
    if (killTheParty()) {
        gCountdownWiped = true;
    }
}

// A save made with the time (almost) gone would blow up again at once, for ever.
void serverCountdownAfterWipe()
{
    const int enough = RIG_COUNTDOWN_TICKS / 2;
    if (gCountdownWiped && gGameGlobalVarsLength > GVAR_RIG_COUNTDOWN && gGameGlobalVars[GVAR_RIG_COUNTDOWN] != 0
        && gameTimeGetTime() - gGameGlobalVars[GVAR_RIG_COUNTDOWN] > enough) {
        gGameGlobalVars[GVAR_RIG_COUNTDOWN] = gameTimeGetTime() - enough;
        fprintf(stderr, "f2_server: the rig countdown is set back to five minutes\n");
        presenter()->consoleMessageStyled(0, kMsgChannelSystem, "You have five minutes to get off the rig.");
    }
    gCountdownWiped = false;
}

// ---------------------------------------------------------------------------
// RULE: WHEN THE STORY IS LOST, THE PARTY DIES.
//
// The same for the big mods' game overs. Only the scripts listed here signal the end for a
// loss. Any other signal is a win or the end of the slides, and the server goes on.
// ---------------------------------------------------------------------------

struct LosingScript {
    const char* name;
    // True where it can come about again by itself after the reload (a date, a countdown,
    // a fuse), false where a player has to choose it or do it again.
    bool onItsOwn;
};

static const LosingScript kLosingScripts[] = {
    { "gl_pipboytimer", true }, // Et Tu: the water runs out, Vault 13 is overrun
    { "obj_dude", true }, // Et Tu: the Military Base and Cathedral countdowns
    { "cavewall", true }, // Et Tu: sealed inside the radscorpion cave
    { "master", false }, // Et Tu: joining the Master
    { "lt", false }, // Et Tu: joining the Lieutenant
    { "ztmap", true }, // Sonora: still there when the place explodes
    { "mttank", false }, // Sonora: beside the tank when it explodes
};

// The newest save at the last loss that can come about by itself.
static long long gLostSave = -1;
static long long (*gNewestSave)() = nullptr;

void serverScriptRulesSetNewestSave(long long (*newestSave)())
{
    gNewestSave = newestSave;
}

static void serverStoryLost(int opcode, Program* program)
{
    ProgramValue rule;
    if (!serverDedicatedActive() || !programStackPeekValue(program, 1, &rule) || rule.opcode != VALUE_TYPE_INT
        || rule.integerValue != RULE_SIGNAL_END_GAME || !playerActorAnyAlive()) {
        return;
    }
    const LosingScript* losing = nullptr;
    for (const LosingScript& candidate : kLosingScripts) {
        if (programIsNamed(program, candidate.name)) {
            losing = &candidate;
        }
    }
    // Sonora's map script also signals, from a timer, after the slides of a won game.
    Script* script;
    if (losing == nullptr
        || (programIsNamed(program, "ztmap") && scriptGetScript(scriptGetSid(program), &script) != -1
            && script->action == SCRIPT_PROC_TIMED)) {
        return;
    }

    // The reload would bring the same end again: once is enough, or it never stops.
    const long long save = gNewestSave != nullptr ? gNewestSave() : -1;
    if (losing->onItsOwn && save != -1 && save == gLostSave) {
        fprintf(stderr, "f2_server: the story is lost again from the same save; the party is spared\n");
        presenter()->consoleMessageStyled(0, kMsgChannelSystem,
            "The last save leads to the same end again, so the party lives. The host can start an older save with start-server.cmd.");
        return;
    }
    if (!killTheParty()) {
        return;
    }
    if (losing->onItsOwn) {
        gLostSave = save;
    }
    fprintf(stderr, "f2_server: the story is lost (%s): the party dies\n", losing->name);
    presenter()->consoleMessageStyled(0, kMsgChannelSystem,
        "The game is lost and the party dies. The host can start an older save with start-server.cmd.");
}

// ---------------------------------------------------------------------------
// RULE: NOBODY IS LOCKED OUT OF THE LAST FIGHT (bugs/132).
// ---------------------------------------------------------------------------
//
// Frank Horrigan shuts and locks the door of his room the moment he sees "the player", then he
// talks and attacks. In the original that is one person, on their way in. With several, whoever
// had not come through yet stood behind a locked door for the whole fight (no lock is picked in
// a fight), and when he saw somebody through the open door everybody did, until the reactor
// went up. So the door closes behind the party: who is still in the hall comes in with them.

#define OPCODE_OBJ_LOCK 0x812E // obj_lock(object)

// The door is the only way between the hall and the room, and it stands in column 80: every hex
// of the hall lies before it, every hex of the room behind it.
static constexpr int kLastFightDoorTile = 19280;
static constexpr int kLastFightInsideTile = 19284;

static bool lastFightTileIsInside(int tile)
{
    return tile >= 0 && tile % HEX_GRID_WIDTH > kLastFightDoorTile % HEX_GRID_WIDTH;
}

// A free hex of the room for `actor`, as close to the door as there is one.
static int lastFightFreeTile(Object* actor)
{
    for (int distance = 0; distance <= 6; distance++) {
        for (int rotation = 0; rotation < ROTATION_COUNT; rotation++) {
            int tile = tileGetTileInDirection(kLastFightInsideTile, static_cast<Rotation>(rotation), distance);
            if (lastFightTileIsInside(tile) && _obj_blocking_at(actor, tile, actor->elevation) == nullptr
                && (distance == 0 || _make_path(actor, kLastFightInsideTile, tile, nullptr, 0) != 0)) {
                return tile;
            }
        }
    }
    return -1;
}

static void serverLastFightDoor(int opcode, Program* program)
{
    ProgramValue value;
    if (playerActorCount() < 2 || !programIsNamed(program, "qcfrank")
        || !programStackPeekValue(program, 0, &value) || value.opcode != VALUE_TYPE_PTR || value.pointerValue == nullptr) {
        return;
    }
    Object* door = static_cast<Object*>(value.pointerValue);
    if (door->tile != kLastFightDoorTile) {
        return;
    }
    bool moved = false;
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* actor = playerActorAt(slot);
        if (actor == nullptr || !playerActorOnline(slot) || actor->elevation != door->elevation
            || lastFightTileIsInside(actor->tile)) {
            continue;
        }
        int tile = lastFightFreeTile(actor);
        if (tile == -1) {
            continue;
        }
        reg_anim_clear(actor);
        objectSetLocation(actor, tile, actor->elevation, nullptr);
        moved = true;
        fprintf(stderr, "f2_server: Horrigan locks his door, slot=%d net=%d comes in with the party (tile %d)\n", slot, actor->netId, tile);
        presenter()->consoleMessageStyled(actor->netId, kMsgChannelReward, "The door locks behind you.");
    }
    if (moved) {
        _partyMemberSyncPosition(); // and their companions with them
    }
}

void serverScriptRulesInstall()
{
    interpreterAddOpcodePreHook(OPCODE_METARULE, serverRigBlows);
    interpreterAddOpcodePreHook(OPCODE_OBJ_LOCK, serverLastFightDoor);
    interpreterAddOpcodePreHook(OPCODE_ADD_MULT_OBJS_TO_INVEN, serverLennyThings);
    interpreterAddOpcodePreHook(OPCODE_ATTACK_SETUP, serverLennyBegins);
    interpreterAddOpcodePreHook(OPCODE_SET_GLOBAL_VAR, serverLaddiePromised);
    interpreterAddOpcodePreHook(OPCODE_METARULE, serverStoryLost);
    interpreterAddOpcodePreHook(OPCODE_MOVE_OBJ_INVEN_TO_OBJ, serverDuelThings);
    interpreterAddOpcodePreHook(OPCODE_ADD_TIMER_EVENT, serverMatchBegins);
    interpreterAddOpcodePreHook(OPCODE_HAS_TRAIT, serverShareGeckoSkinningAsked);
    interpreterAddOpcodePreHook(OPCODE_CRITTER_ADD_TRAIT, serverShareGeckoSkinningLesson);
    interpreterAddOpcodePreHook(OPCODE_MOVE_OBJ_INVEN_TO_OBJ, serverTempleGuardTakesAll);
    interpreterAddOpcodePreHook(OPCODE_ADD_OBJ_TO_INVEN, serverMirrorArmorGrant);
    interpreterAddOpcodePreHook(OPCODE_ADD_MULT_OBJS_TO_INVEN, serverMirrorArmorGrant);
}

} // namespace fallout
