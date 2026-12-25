#include "server_script_rules.h"

#include <stdio.h>
#include <stdlib.h>

#include <string.h>

#include <vector>

#include "combat.h"
#include "critter.h"
#include "interpreter.h"
#include "interpreter_extra.h"
#include "item.h"
#include "map.h"
#include "msg_channel.h"
#include "object.h"
#include "perk.h"
#include "party_member.h"
#include "platform_compat.h"
#include "presenter.h"
#include "proto.h"
#include "scripts.h"
#include "server_players.h"
#include "tile.h"

namespace fallout {

// The two opcodes a script uses to put an item in someone's inventory.
// (Numbers are the frozen bytecode ABI; names come from their registration
// sites in interpreter_extra.cc.)
#define OPCODE_ADD_OBJ_TO_INVEN 0x80D8 // add_obj_to_inven(owner, item)
#define OPCODE_ADD_MULT_OBJS_TO_INVEN 0x8116 // add_mult_objs_to_inven(owner, item, count)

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

static int gMatchFighterSlot = -1;
static unsigned int gMatchMap = 0;
static bool gMatchInRing = false;

static bool programRunsTheMatch(Program* program)
{
    return programIsNamed(program, "ncstulit") || programIsNamed(program, "ncanounc")
        || programIsNamed(program, "ncprzftr");
}

static void serverMatchForget()
{
    if (gMatchFighterSlot >= 0) {
        fprintf(stderr, "f2_server: the boxing match of slot=%d is over\n", gMatchFighterSlot);
    }
    gMatchFighterSlot = -1;
    gMatchInRing = false;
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
    return gMatchFighterSlot >= 0 && programRunsTheMatch(program) ? serverMatchFighter() : nullptr;
}

bool serverMatchSitsOut(Object* actor)
{
    if (gMatchFighterSlot < 0 || !gMatchInRing) {
        return false;
    }
    Object* fighter = serverMatchFighter();
    return fighter != nullptr && !critterIsDead(fighter) && actor != fighter && playerActorIs(actor);
}

void serverMatchPlayerLeft(Object* player)
{
    if (gMatchFighterSlot >= 0 && player == serverMatchFighter()) {
        gMatchInRing = false;
    }
}

void serverMatchTimerRan(Program* program, int param)
{
    if (gMatchFighterSlot >= 0 && param == MATCH_TIMER_OVER && programIsNamed(program, "ncstulit")) {
        gMatchInRing = false;
    }
}

Object* serverMatchTalk(Object* speaker)
{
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
    if (!critterIsDead(fighter)) {
        return fighter;
    }
    // Dead in the ring: somebody has to hear him out, or everybody waits for an answer.
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* other = playerActorAt(slot);
        if (other != nullptr && playerActorOnline(slot) && !critterIsDead(other)) {
            return other;
        }
    }
    return nullptr;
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

void serverScriptRulesInstall()
{
    interpreterAddOpcodePreHook(OPCODE_ADD_TIMER_EVENT, serverMatchBegins);
    interpreterAddOpcodePreHook(OPCODE_HAS_TRAIT, serverShareGeckoSkinningAsked);
    interpreterAddOpcodePreHook(OPCODE_CRITTER_ADD_TRAIT, serverShareGeckoSkinningLesson);
    interpreterAddOpcodePreHook(OPCODE_MOVE_OBJ_INVEN_TO_OBJ, serverTempleGuardTakesAll);
    interpreterAddOpcodePreHook(OPCODE_ADD_OBJ_TO_INVEN, serverMirrorArmorGrant);
    interpreterAddOpcodePreHook(OPCODE_ADD_MULT_OBJS_TO_INVEN, serverMirrorArmorGrant);
}

} // namespace fallout
