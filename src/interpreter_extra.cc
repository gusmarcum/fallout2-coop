#include "interpreter_extra.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <utility>
#include <vector>

#include "actions.h"
#include "animation.h"
#include "art.h"
#include "art_defs.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "content_config.h"
#include "critter.h"
#include "debug.h"
#include "dialog.h"
#include "display_monitor.h"
#include "endgame.h"
#include "game.h"
#include "game_dialog.h"
#include "game_movie.h"
#include "game_sound.h"
#include "game_vars.h"
#include "geometry.h"
#include "input.h" // getTicks / getTicksBetween — how long a script's anim() is on screen (issue 55)
#include "interface.h"
#include "inventory.h" // invenActiveHandFor — the active hand every hand-reading opcode asks for
#include "item.h"
#include "light.h"
#include "loadsave.h"
#include "map.h"
#include "map_defs.h"
#include "object.h"
#include "palette.h"
#include "party_member.h"
#include "perk.h"
#include "pres_record.h" // a script's gesture, recorded for the viewers (issue 40)
#include "presenter.h"
#include "proto.h"
#include "proto_instance.h"
#include "queue.h"
#include "random.h"
#include "reaction.h"
#include "scripts.h"
#include "client_net.h" // clientViewerActive — a viewer must never self-quit from a script
#include "server_loop.h"
#include "server_players.h"
#include "server_script_rules.h" // serverMatchFighterFor
#include "settings.h"
#include "sfall_config.h"
#include "sfall_global_scripts.h"
#include "sfall_opcodes.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "stat.h"
#include "svga.h"
#include "text_object.h"
#include "tile.h"
#include "trait.h"
#include "trait_defs.h"
#include "worldmap.h"

namespace fallout {

typedef enum ScriptError {
    SCRIPT_ERROR_NOT_IMPLEMENTED,
    SCRIPT_ERROR_OBJECT_IS_NULL,
    SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID,
    SCRIPT_ERROR_FOLLOWS,
    SCRIPT_ERROR_COUNT,
} ScriptError;

typedef enum Metarule {
    METARULE_SIGNAL_END_GAME = 13,
    METARULE_FIRST_RUN = 14,
    METARULE_ELEVATOR = 15,
    METARULE_PARTY_COUNT = 16,
    METARULE_AREA_KNOWN = 17,
    METARULE_WHO_ON_DRUGS = 18,
    METARULE_MAP_KNOWN = 19,
    METARULE_IS_LOADGAME = 22,
    METARULE_CAR_CURRENT_TOWN = 30,
    METARULE_GIVE_CAR_TO_PARTY = 31,
    METARULE_GIVE_CAR_GAS = 32,
    METARULE_SKILL_CHECK_TAG = 40,
    METARULE_DROP_ALL_INVEN = 42,
    METARULE_INVEN_UNWIELD_WHO = 43,
    METARULE_GET_WORLDMAP_XPOS = 44,
    METARULE_GET_WORLDMAP_YPOS = 45,
    METARULE_CURRENT_TOWN = 46,
    METARULE_LANGUAGE_FILTER = 47,
    METARULE_VIOLENCE_FILTER = 48,
    METARULE_WEAPON_DAMAGE_TYPE = 49,
    METARULE_CRITTER_BARTERS = 50,
    METARULE_CRITTER_KILL_TYPE = 51,
    METARULE_SET_CAR_CARRY_AMOUNT = 52,
    METARULE_GET_CAR_CARRY_AMOUNT = 53,
} Metarule;

typedef enum Metarule3 {
    METARULE3_CLR_FIXED_TIMED_EVENTS = 100,
    METARULE3_MARK_SUBTILE = 101,
    METARULE3_SET_WM_MUSIC = 102,
    METARULE3_GET_KILL_COUNT = 103,
    METARULE3_MARK_MAP_ENTRANCE = 104,
    METARULE3_WM_SUBTILE_STATE = 105,
    METARULE3_TILE_GET_NEXT_CRITTER = 106,
    METARULE3_ART_SET_BASE_FID_NUM = 107,
    METARULE3_TILE_SET_CENTER = 108,
    // chem use preference
    METARULE3_CHEM_USE_LEVEL = 109,
    // probably true if car is out of fuel
    METARULE3_CAR_OUT_OF_FUEL = 110,
    // probably returns city index
    METARULE3_MAP_GET_LOAD_AREA = 111,
} Metarule3;

typedef enum CritterTrait {
    CRITTER_TRAIT_PERK = 0,
    CRITTER_TRAIT_OBJECT = 1,
    CRITTER_TRAIT_TRAIT = 2,
} CritterTrait;

typedef enum CritterTraitObject {
    CRITTER_TRAIT_OBJECT_AI_PACKET = 5,
    CRITTER_TRAIT_OBJECT_TEAM = 6,
    CRITTER_TRAIT_OBJECT_ROTATION = 10,
    CRITTER_TRAIT_OBJECT_IS_INVISIBLE = 666,
    CRITTER_TRAIT_OBJECT_GET_INVENTORY_WEIGHT = 669,
} CritterTraitObject;

// See [opGetCritterState].
typedef enum CritterState {
    CRITTER_STATE_NORMAL = 0x00,
    CRITTER_STATE_DEAD = 0x01,
    CRITTER_STATE_PRONE = 0x02,
} CritterState;

typedef enum FloatingMessageType {
    FLOATING_MESSAGE_TYPE_WARNING = -2,
    FLOATING_MESSAGE_TYPE_COLOR_SEQUENCE = -1,
    FLOATING_MESSAGE_TYPE_NORMAL = 0,
    FLOATING_MESSAGE_TYPE_BLACK,
    FLOATING_MESSAGE_TYPE_RED,
    FLOATING_MESSAGE_TYPE_GREEN,
    FLOATING_MESSAGE_TYPE_BLUE,
    FLOATING_MESSAGE_TYPE_PURPLE,
    FLOATING_MESSAGE_TYPE_NEAR_WHITE,
    FLOATING_MESSAGE_TYPE_LIGHT_RED,
    FLOATING_MESSAGE_TYPE_YELLOW,
    FLOATING_MESSAGE_TYPE_WHITE,
    FLOATING_MESSAGE_TYPE_GREY,
    FLOATING_MESSAGE_TYPE_DARK_GREY,
    FLOATING_MESSAGE_TYPE_LIGHT_GREY,
    FLOATING_MESSAGE_TYPE_COUNT,
} FloatingMessageType;

typedef enum OpRegAnimFunc {
    OP_REG_ANIM_FUNC_BEGIN = 1,
    OP_REG_ANIM_FUNC_CLEAR = 2,
    OP_REG_ANIM_FUNC_END = 3,
} OpRegAnimFunc;

static void scriptPredefinedError(Program* program, const char* name, int error);
static void scriptError(const char* format, ...);
static int tileIsVisible(int tile);
int correctFidForRemovedItem(Object* critter, Object* item, ObjectFlags flags);
static void opGiveExpPoints(Program* program);
static void opScrReturn(Program* program);
static void opPlaySfx(Program* program);
static void opSetMapStart(Program* program);
static void opOverrideMapStart(Program* program);
static void opHasSkill(Program* program);
static void opUsingSkill(Program* program);
static void opRollVsSkill(Program* program);
static void opSkillContest(Program* program);
static void opDoCheck(Program* program);
static void opSuccess(Program* program);
static void opCritical(Program* program);
static void opHowMuch(Program* program);
static void opMarkAreaKnown(Program* program);
static void opReactionInfluence(Program* program);
static void opRandom(Program* program);
static void opRollDice(Program* program);
static void opMoveTo(Program* program);
static void opCreateObject(Program* program);
static void opDestroyObject(Program* program);
static void opDisplayMsg(Program* program);
static void opScriptOverrides(Program* program);
static void opObjectIsCarryingObjectWithPid(Program* program);
static void opTileContainsObjectWithPid(Program* program);
static void opGetSelf(Program* program);
static void opGetSource(Program* program);
static void opGetTarget(Program* program);
static void opGetDude(Program* program);
static void opGetObjectBeingUsed(Program* program);
static void opGetLocalVar(Program* program);
static void opSetLocalVar(Program* program);
static void opGetMapVar(Program* program);
static void opSetMapVar(Program* program);
static void opGetGlobalVar(Program* program);
static void opSetGlobalVar(Program* program);
static void opGetScriptAction(Program* program);
static void opGetObjectType(Program* program);
static void opGetItemType(Program* program);
static void opGetCritterStat(Program* program);
static void opSetCritterStat(Program* program);
static void opAnimateStand(Program* program);
static void opAnimateStandReverse(Program* program);
static void opAnimateMoveObjectToTile(Program* program);
static void opTileInTileRect(Program* program);
static void opMakeDayTime(Program* program);
static void opTileDistanceBetween(Program* program);
static void opTileDistanceBetweenObjects(Program* program);
static void opGetObjectTile(Program* program);
static void opGetTileInDirection(Program* program);
static void opPickup(Program* program);
static void opDrop(Program* program);
static void opAddObjectToInventory(Program* program);
static void opRemoveObjectFromInventory(Program* program);
static void opWieldItem(Program* program);
static void opUseObject(Program* program);
static void opObjectCanSeeObject(Program* program);
static void opAttackComplex(Program* program);
static void opStartGameDialog(Program* program);
static void opEndGameDialog(Program* program);
static void opGameDialogReaction(Program* program);
static void opMetarule3(Program* program);
static void opSetMapMusic(Program* program);
static void opSetObjectVisibility(Program* program);
static void opLoadMap(Program* program);
static void opWorldmapCitySetPos(Program* program);
static void opSetExitGrids(Program* program);
static void opAnimBusy(Program* program);
static void opCritterHeal(Program* program);
static void opSetLightLevel(Program* program);
static void opGetGameTime(Program* program);
static void opGetGameTimeInSeconds(Program* program);
static void opGetObjectElevation(Program* program);
static void opKillCritter(Program* program);
static AnimationType _correctDeath(Object* critter, AnimationType anim, bool forceBack);
static void opKillCritterType(Program* program);
static void opCritterDamage(Program* program);
static void opAddTimerEvent(Program* program);
static void opRemoveTimerEvent(Program* program);
static void opGameTicks(Program* program);
static void opHasTrait(Program* program);
static void opObjectCanHearObject(Program* program);
static void opGameTimeHour(Program* program);
static void opGetFixedParam(Program* program);
static void opTileIsVisible(Program* program);
static void opGameDialogSystemEnter(Program* program);
static void opGetActionBeingUsed(Program* program);
static void opGetCritterState(Program* program);
static void opGameTimeAdvance(Program* program);
static void opRadiationIncrease(Program* program);
static void opRadiationDecrease(Program* program);
static void opCritterAttemptPlacement(Program* program);
static void opGetObjectPid(Program* program);
static void opGetCurrentMap(Program* program);
static void opCritterAddTrait(Program* program);
static void opCritterRemoveTrait(Program* program);
static void opGetProtoData(Program* program);
static void opGetMessageString(Program* program);
static void opCritterGetInventoryObject(Program* program);
static void opSetObjectLightLevel(Program* program);
static void opWorldmap(Program* program);
static void _op_inven_cmds(Program* program);
static void opFloatMessage(Program* program);
static void opMetarule(Program* program);
static void opAnim(Program* program);
static void opObjectCarryingObjectByPid(Program* program);
static void opRegAnimFunc(Program* program);
static void opRegAnimAnimate(Program* program);
static void opRegAnimAnimateReverse(Program* program);
static void opRegAnimObjectMoveToObject(Program* program);
static void opRegAnimObjectRunToObject(Program* program);
static void opRegAnimObjectMoveToTile(Program* program);
static void opRegAnimObjectRunToTile(Program* program);
static void opPlayGameMovie(Program* program);
static void opAddMultipleObjectsToInventory(Program* program);
static void opRemoveMultipleObjectsFromInventory(Program* program);
static void opGetMonth(Program* program);
static void opGetDay(Program* program);
static void opExplosion(Program* program);
static void opGetDaysSinceLastVisit(Program* program);
static void _op_gsay_start(Program* program);
static void _op_gsay_end(Program* program);
static void _op_gsay_reply(Program* program);
static void _op_gsay_option(Program* program);
static void _op_gsay_message(Program* program);
static void _op_giq_option(Program* program);
static void opPoison(Program* program);
static void opGetPoison(Program* program);
static void opPartyAdd(Program* program);
static void opPartyRemove(Program* program);
static void opRegAnimAnimateForever(Program* program);
static void opCritterInjure(Program* program);
static void opCombatIsInitialized(Program* program);
static void _op_gdialog_barter(Program* program);
static void opGetGameDifficulty(Program* program);
static void opGetRunningBurningGuy(Program* program);
static void _op_inven_unwield(Program* program);
static void opObjectIsLocked(Program* program);
static void opObjectLock(Program* program);
static void opObjectUnlock(Program* program);
static void opObjectIsOpen(Program* program);
static void opObjectOpen(Program* program);
static void opObjectClose(Program* program);
static void opGameUiDisable(Program* program);
static void opGameUiEnable(Program* program);
static void opGameUiIsDisabled(Program* program);
static void opGameFadeOut(Program* program);
static void opGameFadeIn(Program* program);
static void opItemCapsTotal(Program* program);
static void opItemCapsAdjust(Program* program);
static void _op_anim_action_frame(Program* program);
static void opRegAnimPlaySfx(Program* program);
static void opCritterModifySkill(Program* program);
static void opSfxBuildCharName(Program* program);
static void opSfxBuildAmbientName(Program* program);
static void opSfxBuildInterfaceName(Program* program);
static void opSfxBuildItemName(Program* program);
static void opSfxBuildWeaponName(Program* program);
static void opSfxBuildSceneryName(Program* program);
static void opSfxBuildOpenName(Program* program);
static void opAttackSetup(Program* program);
static void opDestroyMultipleObjects(Program* program);
static void opUseObjectOnObject(Program* program);
static void opEndgameSlideshow(Program* program);
static void opMoveObjectInventoryToObject(Program* program);
static void opEndgameMovie(Program* program);
static void opGetObjectFid(Program* program);
static void opGetFidAnim(Program* program);
static void opGetPartyMember(Program* program);
static void opGetRotationToTile(Program* program);
static void opJamLock(Program* program);
static void opGameDialogSetBarterMod(Program* program);
static void opGetCombatDifficulty(Program* program);
static void opObjectOnScreen(Program* program);
static void opCritterIsFleeing(Program* program);
static void opCritterSetFleeState(Program* program);
static void opTerminateCombat(Program* program);
static void opDebugMessage(Program* program);
static void opCritterStopAttacking(Program* program);
static void opTileGetObjectWithPid(Program* program);
static void opGetObjectName(Program* program);
static void opGetPcStat(Program* program);

// 0x504B0C aCritter
static char _aCritter[] = "<Critter>";

// 0x518EC0 dbg_error_strs
static const char* _dbg_error_strs[SCRIPT_ERROR_COUNT] = {
    "unimped",
    "obj is NULL",
    "can't match program to sid",
    "follows",
};

// Last message type during op_float_msg sequential.
//
// 0x518F00 last_color
static int _last_color = 1;

// 0x518F04 strName
static char* _strName = _aCritter;

// NOTE: This value is a little bit odd. It's used to handle 2 operations:
// [opStartGameDialog] and [opGameDialogReaction]. It's not used outside those
// functions.
//
// When used inside [opStartGameDialog] this value stores [Fidget] constant
// (1 - Good, 4 - Neutral, 7 - Bad).
//
// When used inside [opGameDialogReaction] this value contains specified
// reaction (-1 - Good, 0 - Neutral, 1 - Bad).
//
// 0x5970D0 dialogue_mood
static int gGameDialogReactionOrFidget;

// 0x453FD0 dbg_error
static void scriptPredefinedError(Program* program, const char* name, int error)
{
    debugPrint("Script Error: %s: op_%s: %s", program->name, name, _dbg_error_strs[error]);
}

// 0x45400C int_debug
static void scriptError(const char* format, ...)
{
    char string[260];

    va_list argptr;
    va_start(argptr, format);
    if (vsnprintf(string, sizeof(string), format, argptr) < 0) {
        string[0] = '\0';
    }
    va_end(argptr);

    debugPrint("%s", string);
}

static bool playerWatches(int slot)
{
    return playerActorOnline(slot) && serverSessionForSlot(slot) != 0;
}

// The server's camera is nobody's screen, so there "on screen" is the original game's view around
// a player, whichever way their own camera points. Living players count; the dead only when no
// living one is left. Elevation -1: any floor.
static bool playersSee(const Rect* rect, int elevation)
{
    constexpr int kViewWidth = 640;
    constexpr int kViewHeight = 380;

    bool anyConnected = false;
    bool anyLiving = false;
    for (int slot = 0; slot < playerActorCount(); slot++) {
        if (playerWatches(slot)) {
            anyConnected = true;
            anyLiving = anyLiving || !critterIsDead(playerActorAt(slot));
        }
    }

    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* player = playerActorAt(slot);
        // With nobody connected at all, the first player's body stands for them.
        if (player == nullptr || (anyConnected ? !playerWatches(slot) : player != gDude)
            || (anyLiving && critterIsDead(player))
            || (elevation != -1 && player->elevation != elevation)) {
            continue;
        }

        int x;
        int y;
        if (tileToScreenXY(player->tile, &x, &y) == -1) {
            continue;
        }

        Rect view;
        view.left = x + 16 - kViewWidth / 2;
        view.top = y + 8 - kViewHeight / 2;
        view.right = view.left + kViewWidth - 1;
        view.bottom = view.top + kViewHeight - 1;

        Rect seen = *rect;
        if (rectIntersection(&seen, &view, &seen) == 0) {
            return true;
        }
    }

    return false;
}

// 0x45404C scripts_tile_is_visible
static int tileIsVisible(int tile)
{
    int tileScreenX;
    int tileScreenY;
    if (tileToScreenXY(tile, &tileScreenX, &tileScreenY) == -1) {
        return 0;
    }

    Rect tileRect = { tileScreenX, tileScreenY, tileScreenX + 32 - 1, tileScreenY + 16 - 1 };
    if (serverDedicatedActive()) {
        return playersSee(&tileRect, -1);
    }
    Rect screenRect = { 0, 0, screenGetWidth() - 1, screenGetVisibleHeight() - 1 };

    return rectIntersection(&tileRect, &screenRect, &tileRect) == 0;
}

// 0x45409C correctFidForRemovedItem
int correctFidForRemovedItem(Object* critter, Object* item, ObjectFlags flags)
{
    InvenSlot invenSlot = InvenSlot::Armor;
    if ((flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
        invenSlot = InvenSlot::RightHand;
    } else if ((flags & OBJECT_IN_LEFT_HAND) != OBJECT_NONE) {
        invenSlot = InvenSlot::LeftHand;
    }

    scriptHooks_InvenWield(critter, item, invenSlot, 0, 1);

    if (critter == gDude) {
        bool animated = !gameUiIsDisabled();
        presenter()->hudItems(animated, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
    }

    const FrmId frmId = FrmId(critter);
    WeaponAnimation weaponCode = frmId.weaponAnimation();
    FrmId newFrmId;

    if ((flags & OBJECT_IN_ANY_HAND) != OBJECT_NONE) {
        // Only a weapon in the ACTIVE hand is on the sprite, so only losing THAT one blanks
        // the fid's weapon nibble. Each player actor holds its own hand up.
        const ObjectFlags activeHandFlag = invenActiveHandFor(critter) == HAND_LEFT ? OBJECT_IN_LEFT_HAND : OBJECT_IN_RIGHT_HAND;
        if ((flags & activeHandFlag) != OBJECT_NONE) {
            weaponCode = WeaponAnimation::None;
        }

        if (weaponCode == WeaponAnimation::None) {
            newFrmId = FrmId(critter, WeaponAnimation::None, frmId.rotation());
        }
    } else {
        if (critter == gDude) {
            // _art_vault_guy_num is the host's body. A script that takes the armor off
            // a second player leaves them in their own (issue 28).
            CritterFrameId bareFrameId = playerActorSlotOf(critter) > 0
                ? static_cast<CritterFrameId>(protoPlayerActorBareFrmId(critter))
                : _art_vault_guy_num;
            newFrmId = FrmId(bareFrameId, frmId.animationType(), weaponCode, frmId.rotation());
        }

        adjustCritterStatsOnArmorChange(critter, item, nullptr);
    }

    if (newFrmId.valid()) {
        Rect rect;
        objectSetFrmId(critter, newFrmId, &rect);
        presenter()->worldInvalidateRect(&rect, gElevation);
    }

    return 0;
}

// give_exp_points
// 0x4541C8 op_give_exp_points
static void opGiveExpPoints(Program* program)
{
    int xp = programStackPopInteger(program);

    // The party earns as one (stat.h, party experience): a quest one player
    // closes, a dialogue reward, a map-enter award, every authored award pays
    // everyone who is playing. The script's own "you gain N experience points"
    // line is display_msg, which is already a broadcast, so every player reads it
    // and it is now true for each of them. scriptContextDude still names the
    // earner; it only decides the award when nobody is connected to share it.
    if (pcPartyXpActive()) {
        // Paid once to each of them, here and nowhere else: this returns before
        // the single-subject award below, so the earner is not paid a second time.
        PartyXpShare shares[kMaxPlayerActors];
        if (pcPartyXpAward(xp, scriptContextDude(program), program->name, shares) == 0) {
            scriptError("\nScript Error: %s: op_give_exp_points: stat_pc_set failed");
        }
        return;
    }

    // Sharing switched off (F2_PARTY_XP=0), or not a co-op server at all.
    //
    // A destination map-enter is the completion edge for a group transition: all
    // players captured as making that transition receive the authored story XP.
    // This audience exists only during mapLoad's map-enter procs; dialog, skill,
    // object-use and every other bare opcode retain their single acting subject.
    unsigned int audience = mapTransitionXpAudienceMask();
    if (audience != 0) {
        bool failed = false;
        for (int slot = 0; slot < playerActorCount(); slot++) {
            if ((audience & (1u << slot)) == 0) {
                continue;
            }
            Object* actor = playerActorAt(slot);
            if (actor != nullptr && pcAddExperience(xp, nullptr, actor) != 0) {
                failed = true;
            }
        }
        if (failed) {
            scriptError("\nScript Error: %s: op_give_exp_points: stat_pc_set failed");
        }
        return;
    }

    // THE one legitimate scriptContextDude site for XP (PLAYER_SHEET_DESIGN.md
    // §4). A bare opcode has no object in scope, so "who did this" genuinely has
    // to be the script's notion of the player — unlike the kill / skill-use /
    // steal sites, which all hold the real actor and must not guess by geometry.
    if (pcAddExperience(xp, nullptr, scriptContextDude(program)) != 0) {
        scriptError("\nScript Error: %s: op_give_exp_points: stat_pc_set failed");
    }
}

// Co-op: a map's own script knows one player, so a danger it runs (Sierra's self-destruct,
// the gas in the Broken Hills mine) found only that one. It is asked again with each of the
// others as "the player": their floor, their place, their armor. It reads what it likes,
// harms only them, and whatever else it would do is left out. Its counters count for as long
// as that lasts (Gecko's reactor pulses on every third) and are put back for the real run.
static std::vector<std::pair<int, int>> gHarmGlobalVars;
static std::vector<std::pair<int, ProgramValue>> gHarmMapVars;

static void scriptHarmStoreVar(Program* program, bool isMapVar)
{
    ProgramValue value;
    ProgramValue variable;
    if (!programStackPeekValue(program, 0, &value) || !programStackPeekValue(program, 1, &variable)
        || value.opcode != VALUE_TYPE_INT || variable.opcode != VALUE_TYPE_INT) {
        return;
    }

    const int index = variable.integerValue;
    if (isMapVar) {
        ProgramValue before;
        if (mapGetGlobalVar(index, before) != -1) {
            gHarmMapVars.push_back({ index, before });
            mapSetGlobalVar(index, value);
        }
    } else if (index >= 0 && index < gGameGlobalVarsLength) {
        // Straight into the table: nobody is to be told.
        gHarmGlobalVars.push_back({ index, gGameGlobalVars[index] });
        gGameGlobalVars[index] = value.integerValue;
    }
}

static ProgramSandboxStep scriptHarmStep(Program* program, int opcode, void* context)
{
    int args = 0;
    int target = -1;

    switch (opcode) {
    case 0x80EF: // critter_dmg
        target = 2;
        args = 3;
        break;
    case 0x80FD: // radiation_inc
    case 0x8122: // poison
        target = 1;
        args = 2;
        break;

    // Questions.
    case 0x80A4: // obj_name
    case 0x80AF: // is_success
    case 0x80B0: // is_critical
    case 0x80B4: // random
    case 0x80BA: // obj_is_carrying_obj_pid
    case 0x80BB: // tile_contains_obj_pid
    case 0x80BC: // self_obj
    case 0x80BD: // source_obj
    case 0x80BE: // target_obj
    case 0x80BF: // dude_obj
    case 0x80C1: // local_var
    case 0x80C3: // map_var
    case 0x80C5: // global_var
    case 0x80C8: // obj_type
    case 0x80C9: // obj_item_subtype
    case 0x80CA: // get_critter_stat
    case 0x80CF: // tile_in_tile_rect
    case 0x80D2: // tile_distance
    case 0x80D3: // tile_distance_objs
    case 0x80D4: // tile_num
    case 0x80D5: // tile_num_in_direction
    case 0x80EA: // game_time
    case 0x80EB: // game_time_in_seconds
    case 0x80EC: // elevation
    case 0x80F2: // game_ticks
    case 0x80F3: // has_trait
    case 0x80F6: // game_time_hour
    case 0x80F7: // fixed_param
    case 0x80FB: // critter_state
    case 0x8100: // obj_pid
    case 0x8101: // cur_map_index
    case 0x8105: // message_str
    case 0x8106: // critter_inven_obj
    case 0x8118: // get_month
    case 0x8119: // get_day
    case 0x8123: // get_poison
    case 0x8128: // combat_is_initialized
    case 0x812A: // game_difficulty
    case 0x814B: // party_member_obj
        return ProgramSandboxStep::Run;
    case 0x810B: { // metarule: only "is a game being loaded" is certainly a question
        ProgramValue rule;
        return programStackPeekValue(program, 1, &rule) && rule.integerValue == 22
            ? ProgramSandboxStep::Run
            : ProgramSandboxStep::Stop;
    }

    // Deeds, which the real run does.
    case 0x80B9: // script_overrides
    case 0x8133: // game_ui_disable
    case 0x8134: // game_ui_enable
        break;
    case 0x80A1: // give_exp_points
    case 0x80A3: // play_sfx
    case 0x80B8: // display_msg
    case 0x80E9: // set_light_level
    case 0x80F1: // rm_timer_event
    case 0x8136: // gfade_out
    case 0x8137: // gfade_in
    case 0x8154: // debug_msg
        args = 1;
        break;
    case 0x80C4: // set_map_var
    case 0x80C6: // set_global_var
        scriptHarmStoreVar(program, opcode == 0x80C4);
        args = 2;
        break;
    case 0x80C2: // set_local_var, which a map's script does not have
    case 0x80E3: // set_obj_visibility
        args = 2;
        break;
    case 0x80F0: // add_timer_event
    case 0x810A: // float_msg
    case 0x811A: // explosion
        args = 3;
        break;
    default:
        // Constants, and the stack, jumps and arithmetic.
        if (programOpcodeIsPlain(opcode)) {
            return ProgramSandboxStep::Run;
        }
        debugPrint("\nserver: %s: the danger is not passed on past opcode %x", program->name, opcode);
        return ProgramSandboxStep::Stop;
    }

    if (target >= 0) {
        ProgramValue who;
        if (programStackPeekValue(program, target, &who) && who.opcode == VALUE_TYPE_PTR
            && who.pointerValue == context) {
            return ProgramSandboxStep::Run;
        }
    }

    for (int index = 0; index < args; index++) {
        programStackPopValue(program);
    }
    return ProgramSandboxStep::Skipped;
}

void scriptHarmReplay(Program* program, int procedureIndex, Object* player)
{
    ServerActorScope scope(player);
    gHarmGlobalVars.clear();
    gHarmMapVars.clear();
    programRunSandboxed(program, procedureIndex, scriptHarmStep, player);
    for (auto it = gHarmGlobalVars.rbegin(); it != gHarmGlobalVars.rend(); ++it) {
        gGameGlobalVars[it->first] = it->second;
    }
    for (auto it = gHarmMapVars.rbegin(); it != gHarmMapVars.rend(); ++it) {
        mapSetGlobalVar(it->first, it->second);
    }
}

// scr_return
// 0x454238 op_scr_return
static void opScrReturn(Program* program)
{
    int data = programStackPopInteger(program);

    scriptContextSetReturnValue(program, data);
}

// play_sfx
// 0x4542AC op_play_sfx
static void opPlaySfx(Program* program)
{
    char* name = programStackPopString(program);

    presenter()->sfxPlay(name);
}

// set_map_start
// 0x454314 op_set_map_start
static void opSetMapStart(Program* program)
{
    Rotation rotation = programStackPopEnum<Rotation>(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int y = programStackPopInteger(program);
    int x = programStackPopInteger(program);

    if (mapSetElevation(elevation) != 0) {
        scriptError("\nScript Error: %s: op_set_map_start: map_set_elevation failed", program->name);
        return;
    }

    int tile = 200 * y + x;
    if (tileSetCenter(tile, TILE_SET_CENTER_REFRESH_WINDOW | TILE_SET_CENTER_FLAG_IGNORE_SCROLL_RESTRICTIONS) != 0) {
        scriptError("\nScript Error: %s: op_set_map_start: tile_set_center failed", program->name);
        return;
    }

    mapSetStart(tile, elevation, rotation);
}

// override_map_start
// 0x4543F4 op_override_map_start
static void scriptRelocateOtherPlayerActors(Program* program, Object* mover, int tile, MapElevation elevation, bool changedFloor);

static void opOverrideMapStart(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    Rotation rotation = programStackPopEnum<Rotation>(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int y = programStackPopInteger(program);
    int x = programStackPopInteger(program);

    debugPrint("OVERRIDE_MAP_START: x: %d, y: %d", x, y);

    int tile = 200 * y + x;
    int previousTile = gCenterTile;
    MapElevation previousElevation = gDude->elevation;
    if (tile != -1) {
        if (objectSetRotation(gDude, rotation, nullptr) != 0) {
            scriptError("\nError: %s: obj_set_rotation failed in override_map_start!", program->name);
        }

        if (objectSetLocation(gDude, tile, elevation, nullptr) != 0) {
            scriptError("\nError: %s: obj_move_to_tile failed in override_map_start!", program->name);

            if (objectSetLocation(gDude, previousTile, elevation, nullptr) != 0) {
                scriptError("\nError: %s: obj_move_to_tile RECOVERY Also failed!", program->name);
                exit(1);
            }
        }

        tileSetCenter(tile, TILE_SET_CENTER_REFRESH_WINDOW);
        presenter()->worldInvalidate();

        // A map being opened seats the other players itself, afterwards. Et Tu also uses
        // this in the middle of play (a mutant takes a player who gives up to his
        // Lieutenant), and there nobody would bring the others (bugs/141).
        if (!presenterEmissionsSuppressed()) {
            scriptRelocateOtherPlayerActors(program, gDude, gDude->tile, gDude->elevation, previousElevation != gDude->elevation);
        }
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// has_skill
// 0x454568 op_has_skill
static void opHasSkill(Program* program)
{
    Skill skill = programStackPopEnum<Skill>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    int result = 0;
    if (object != nullptr) {
        if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
            result = skillGetValue(object, skill);
        }
    } else {
        scriptPredefinedError(program, "has_skill", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, result);
}

// using_skill
// 0x454634 op_using_skill
static void opUsingSkill(Program* program)
{
    Skill skill = programStackPopEnum<Skill>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    // NOTE: In the original source code this value is left uninitialized, that
    // explains why garbage is returned when using something else than dude and
    // SKILL_SNEAK as arguments.
    int result = 0;

    // Asks about the OBJECT the script named, so a script checking whether the
    // player creeping past it is sneaking gets that player's answer, not slot 0's.
    if (skill == SKILL_SNEAK && playerActorIs(object)) {
        result = dudeHasState(DUDE_STATE_SNEAKING, object);
    }

    programStackPushInteger(program, result);
}

static int* scriptRollMargin(Program* program)
{
    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        return nullptr;
    }

    return context.script != nullptr ? &context.script->howMuch : &context.detached->howMuch;
}

// roll_vs_skill
// 0x4546E8 op_roll_vs_skill
static void opRollVsSkill(Program* program)
{
    int modifier = programStackPopInteger(program);
    Skill skill = programStackPopEnum<Skill>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    Roll roll = Roll::CriticalFailure;
    if (object != nullptr) {
        if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
            if (int* howMuch = scriptRollMargin(program)) {
                roll = skillRoll(object, skill, modifier, howMuch);
            }
        }
    } else {
        scriptPredefinedError(program, "roll_vs_skill", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, static_cast<int>(roll));
}

// skill_contest
// 0x4547D4 op_skill_contest
static void opSkillContest(Program* program)
{
    int data[3];

    for (int arg = 0; arg < 3; arg++) {
        data[arg] = programStackPopInteger(program);
    }

    scriptPredefinedError(program, "skill_contest", SCRIPT_ERROR_NOT_IMPLEMENTED);
    programStackPushInteger(program, 0);
}

// do_check
// 0x454890 op_do_check
static void opDoCheck(Program* program)
{
    int mod = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    Roll roll = Roll::CriticalFailure;
    if (object != nullptr) {
        if (int* howMuch = scriptRollMargin(program)) {
            switch (stat) {
            case STAT_STRENGTH:
            case STAT_PERCEPTION:
            case STAT_ENDURANCE:
            case STAT_CHARISMA:
            case STAT_INTELLIGENCE:
            case STAT_AGILITY:
            case STAT_LUCK:
                roll = statRoll(object, stat, mod, howMuch);
                break;
            default:
                scriptError("\nScript Error: %s: op_do_check: Stat out of range", program->name);
                break;
            }
        }
    } else {
        scriptPredefinedError(program, "do_check", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, static_cast<int>(roll));
}

// is_success
// 0x4549A8 op_is_success
static void opSuccess(Program* program)
{
    Roll roll = programStackPopEnum<Roll>(program);

    int result = -1;

    switch (roll) {
    case Roll::CriticalFailure:
    case Roll::Failure:
        result = 0;
        break;
    case Roll::Success:
    case Roll::CriticalSuccess:
        result = 1;
        break;
    }

    programStackPushInteger(program, result);
}

// is_critical
// 0x454A44 op_is_critical
static void opCritical(Program* program)
{
    Roll roll = programStackPopEnum<Roll>(program);

    int result = -1;

    switch (roll) {
    case Roll::CriticalFailure:
    case Roll::CriticalSuccess:
        result = 1;
        break;
    case Roll::Failure:
    case Roll::Success:
        result = 0;
        break;
    }

    programStackPushInteger(program, result);
}

// how_much
// 0x454AD0 op_how_much
static void opHowMuch(Program* program)
{
    int data = programStackPopInteger(program);

    int result = 0;

    if (int* howMuch = scriptRollMargin(program)) {
        result = *howMuch;
    } else {
        scriptPredefinedError(program, "how_much", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
    }

    programStackPushInteger(program, result);
}

// mark_area_known
// 0x454B6C op_mark_area_known
static void opMarkAreaKnown(Program* program)
{
    VisitedState visitedState = programStackPopEnum<VisitedState>(program);
    int id = programStackPopInteger(program);
    int isMap = programStackPopInteger(program);

    if (isMap == 0) {
        if (visitedState == VisitedState::Invisible) {
            wmAreaSetVisibleState(static_cast<City>(id), CITY_STATE_UNKNOWN, true);
        } else {
            wmAreaSetVisibleState(static_cast<City>(id), CITY_STATE_KNOWN, true);
            wmAreaMarkVisitedState(static_cast<City>(id), visitedState);
        }
    } else if (isMap == 1) {
        wmMapMarkVisited(static_cast<Map>(id));
    }
}

// reaction_influence
// 0x454C34 op_reaction_influence
static void opReactionInfluence(Program* program)
{
    int data[3];

    for (int arg = 0; arg < 3; arg++) {
        data[arg] = programStackPopInteger(program);
    }

    int result = _reaction_influence_();
    programStackPushInteger(program, result);
}

// random
// 0x454CD4 op_random
static void opRandom(Program* program)
{
    int data[2];

    for (int arg = 0; arg < 2; arg++) {
        data[arg] = programStackPopInteger(program);
    }

    int result = randomBetween(data[1], data[0]);

    programStackPushInteger(program, result);
}

// roll_dice
// 0x454D88 op_roll_dice
static void opRollDice(Program* program)
{
    int data[2];

    for (int arg = 0; arg < 2; arg++) {
        data[arg] = programStackPopInteger(program);
    }

    scriptPredefinedError(program, "roll_dice", SCRIPT_ERROR_NOT_IMPLEMENTED);

    programStackPushInteger(program, 0);
}

// ►► CO-OP: a script that relocates a player relocates EVERY player.
//
// In single-player the ENGINE, not the script, kept the group together — a map change
// ran _partyMemberSyncPosition and on-map followers walked after the dude. Co-op player
// actors are deliberately NOT in gPartyMembers (they are first-class actors, not
// companions), so nothing drags them: a scripted teleport used to strand everyone but
// the initiator, which for a plot relocation means missing the sequence entirely.
//
// Unconditional ON PURPOSE — no per-script override table, with one exception. The risk is asymmetric:
// fanning out when we should not leaves an extra body standing somewhere odd, while
// failing to fan out puts a player outside the game. When one direction is cosmetic and
// the other is crippling, the default absorbs the ambiguity. Verified against all 123
// `move_to(dude_obj` call sites in the shipped scripts; the only sites where the fan-out
// looks silly are the New Reno boxing ring (NCPRZFTR/NCSTULIT/NCANOUNC) and the Bishop
// party-hide scenes (NCLABISH/NCANGBIS). The Bishop scenes are cosmetic and stay as they
// are. The ring was not: everybody boxed (GitHub issue 50), so a match moves its own player
// alone (server_script_rules.h).
//
// SP is byte-identical — playerActorCount() == 1, so the loop body never runs.
static void scriptRelocateOtherPlayerActors(Program* program, Object* mover, int tile, MapElevation elevation, bool changedFloor)
{
    if (mover == nullptr || !playerActorIs(mover)
        // The boxing ring is the one place meant for a single player (issue 50).
        || serverMatchMovesAlone(program)) {
        return;
    }

    bool moved = false;
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* actor = playerActorAt(slot);
        if (actor == nullptr || actor == mover || !playerActorOnline(slot)) {
            continue;
        }
        // Placement, NOT a teleport onto the same hex: objectAttemptPlacementPartyMember is what
        // _partyMemberSyncPosition already uses — it finds a free tile near the target
        // and leaves the actor where it was if it cannot, so a cramped destination
        // degrades to "did not move" instead of stacking bodies.
        objectAttemptPlacementPartyMember(actor, tile, elevation);
        moved = true;
    }

    // The whole group went to another floor, so every companion goes with its player
    // (bugs/067). The mover's own came along when the mover's floor changed; the ones
    // that follow the players moved just above would be left on the old floor, where
    // nobody is any more and nothing would ever bring them up.
    if (moved && changedFloor) {
        _partyMemberSyncPosition();
    }
}

// move_to
// 0x454E28 op_move_to
static void opMoveTo(Program* program)
{
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int tile = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    int newTile;

    if (object != nullptr) {
        int oldElevation = object->elevation;
        if (object == gDude) {
            bool tileLimitingEnabled = tileScrollLimitingIsEnabled();
            bool tileBlockingEnabled = tileScrollBlockingIsEnabled();

            if (tileLimitingEnabled) {
                tileScrollLimitingDisable();
            }

            if (tileBlockingEnabled) {
                tileScrollBlockingDisable();
            }

            Rect rect;
            newTile = objectSetLocation(object, tile, elevation, &rect);
            if (newTile != -1) {
                tileSetCenter(object->tile, TILE_SET_CENTER_REFRESH_WINDOW);
            }

            if (tileLimitingEnabled) {
                tileScrollLimitingEnable();
            }

            if (tileBlockingEnabled) {
                tileScrollBlockingEnable();
            }
        } else {
            Rect before;
            objectGetRect(object, &before);

            if (object->elevation != elevation && ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
                _combat_delete_critter(object);
            }

            Rect after;
            newTile = objectSetLocation(object, tile, elevation, &after);
            if (newTile != -1) {
                rectUnion(&before, &after, &before);
                presenter()->worldInvalidateRect(&before, gElevation);
            }
        }
        if (newTile != -1) {
            scriptRelocateOtherPlayerActors(program, object, tile, elevation, oldElevation != elevation);
        }
    } else {
        scriptPredefinedError(program, "move_to", SCRIPT_ERROR_OBJECT_IS_NULL);
        newTile = -1;
    }

    programStackPushInteger(program, newTile);
}

// create_object_sid
// 0x454FA8 op_create_object_sid
static void opCreateObject(Program* program)
{
    int sid = programStackPopInteger(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int tile = programStackPopInteger(program);
    const ProtoId protoId = programStackPopProtoId(program);

    Object* object = nullptr;

    if (_isLoadingGame() != 0) {
        debugPrint("\nError: attempt to Create critter in load/save-game: %s!", program->name);
        goto out;
    }

    if (protoId.pid() == 0) {
        debugPrint("\nError: attempt to Create critter With PID of 0: %s!", program->name);
        goto out;
    }

    Proto* proto;
    if (protoGetProto(protoId, &proto) != -1) {
        if (objectCreateWithFrmIdProtoId(&object, proto, protoId) != -1) {
            if (tile == -1) {
                tile = 0;
            }

            Rect rect;
            if (objectSetLocation(object, tile, elevation, &rect) != -1) {
                presenter()->worldInvalidateRect(&rect, object->elevation);
            }
        }
    } else {
        // SFALL: Prevent a crash when the proto is missing.
        goto out;
    }

    // A companion made by what a player did is theirs (the repaired K-9).
    if (object != nullptr && ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
        Object* maker = serverActorContext();
        Script* script;
        if (maker == nullptr && scriptGetScript(scriptGetSid(program), &script) != -1
            && script->source != nullptr && playerActorIs(script->source)) {
            maker = script->source;
        }
        serverCompanionNoteOwner(object, maker);
    }

    if (sid != -1) {
        ScriptType scriptType = SCRIPT_TYPE_SYSTEM;
        switch (ProtoId(object).objectType()) {
        case OBJ_TYPE_CRITTER:
            scriptType = SCRIPT_TYPE_CRITTER;
            break;
        case OBJ_TYPE_ITEM:
        case OBJ_TYPE_SCENERY:
            scriptType = SCRIPT_TYPE_ITEM;
            break;
        default:
            break;
        }

        if (object->sid != -1) {
            scriptRemove(object->sid);
            object->sid = -1;
        }

        if (scriptAdd(&(object->sid), scriptType) == -1) {
            goto out;
        }

        Script* script;
        if (scriptGetScript(object->sid, &script) == -1) {
            goto out;
        }

        script->index = sid - 1;

        if (scriptType == SCRIPT_TYPE_SPATIAL) {
            script->sp.built_tile = builtTileCreate(object->tile, object->elevation);
            script->sp.radius = 3;
        }

        object->id = scriptsNewObjectId();
        script->ownerId = object->id;
        script->owner = object;
        _scr_find_str_run_info(sid - 1, &(script->field_50), object->sid);
    };

out:

    programStackPushPointer(program, object);
}

// destroy_object
// 0x4551E4 op_destroy_object
static void opDestroyObject(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptPredefinedError(program, "destroy_object", SCRIPT_ERROR_OBJECT_IS_NULL);
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        return;
    }

    if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
        if (_isLoadingGame()) {
            debugPrint("\nError: attempt to destroy critter in load/save-game: %s!", program->name);
            program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
            return;
        }
    }

    bool isSelf = object == scriptGetSelf(program);

    if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
        _combat_delete_critter(object);
    }

    Object* owner = objectGetOwner(object);
    if (owner != nullptr) {
        // CE: Read before itemRemoveWithReason() clears the hand flags.
        bool heldLitFlare = ProtoId(object) == ItemProtoTypeId::LitFlare
            && (object->flags & OBJECT_IN_ANY_HAND) != OBJECT_NONE;

        int quantity = itemGetQuantity(owner, object);
        itemRemoveWithReason(owner, object, quantity, RemoveInventoryObjectHookReason::ItemDestroyed);

        if (heldLitFlare) {
            critterRestoreLightWithoutFlare(owner);
        }

        if (owner == gDude) {
            bool animated = !gameUiIsDisabled();
            presenter()->hudItems(animated, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
        }

        _obj_connect(object, 1, ELEVATION_FIRST, nullptr);

        if (isSelf) {
            object->sid = -1;
            object->flags |= (OBJECT_HIDDEN | OBJECT_NO_SAVE);
        } else {
            reg_anim_clear(object);
            objectDestroy(object, nullptr);
        }
    } else {
        reg_anim_clear(object);

        Rect rect;
        objectDestroy(object, &rect);
        presenter()->worldInvalidateRect(&rect, gElevation);
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;

    if (isSelf) {
        program->flags |= PROGRAM_FLAG_CHILD_SPAWN;
    }
}

// display_msg
// 0x455388 op_display_msg
static void opDisplayMsg(Program* program)
{
    char* string = programStackPopString(program);
    presenter()->consoleMessage(string);

    if (settings.debug.show_script_messages) {
        debugPrint("\n%s", string);
    }
}

// script_overrides
// 0x455430 op_script_overrides
static void opScriptOverrides(Program* program)
{
    int sid = scriptGetSid(program);

    Script* script;
    if (scriptGetScript(sid, &script) != -1) {
        script->scriptOverrides = 1;
    } else {
        scriptPredefinedError(program, "script_overrides", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
    }
}

// obj_is_carrying_obj_pid
// 0x455470 op_obj_is_carrying_obj_pid
static void opObjectIsCarryingObjectWithPid(Program* program)
{
    const ProtoId protoId = programStackPopProtoId(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    int result = 0;
    if (obj != nullptr) {
        serverPartyGatherPieces(program, obj, protoId);
        result = objectGetCarriedQuantityByProtoId(obj, protoId);
    } else {
        scriptPredefinedError(program, "obj_is_carrying_obj_pid", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, result);
}

// tile_contains_obj_pid
// 0x455534 op_tile_contains_obj_pid
static void opTileContainsObjectWithPid(Program* program)
{
    const ProtoId protoId = programStackPopProtoId(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int tile = programStackPopInteger(program);

    int result = 0;

    Object* object = objectFindFirstAtLocation(elevation, tile);
    while (object) {
        if (ProtoId(object) == protoId) {
            result = 1;
            break;
        }
        object = objectFindNextAtLocation();
    }

    programStackPushInteger(program, result);
}

// self_obj
// 0x455600 op_self_obj
static void opGetSelf(Program* program)
{
    Object* object = nullptr;
    if (!scriptContextConsumeOverrideSelf(program, &object)) {
        object = scriptGetSelf(program);
    }

    programStackPushPointer(program, object);
}

// source_obj
// 0x455624 op_source_obj
static void opGetSource(Program* program)
{
    Object* object = nullptr;

    int sid = scriptGetSid(program);

    Script* script;
    if (scriptGetScript(sid, &script) != -1) {
        object = script->source;
    } else {
        scriptPredefinedError(program, "source_obj", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
    }

    programStackPushPointer(program, object);
}

// target_obj
// 0x455678 op_target_obj
static void opGetTarget(Program* program)
{
    Object* object = nullptr;

    int sid = scriptGetSid(program);

    Script* script;
    if (scriptGetScript(sid, &script) != -1) {
        object = script->target;
    } else {
        scriptPredefinedError(program, "target_obj", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
    }

    programStackPushPointer(program, object);
}

// dude_obj
// 0x4556CC op_dude_obj
static void opGetDude(Program* program)
{
    // dude_obj. NOT plain gDude any more: on a dedicated server with several
    // player actors this is the single mint point every script keys both its
    // query AND its effect off, so hijacking it here is what makes passive NPC
    // notice see extras at all (MP_PROPOSAL Ch 10.4 / Ch 19 OPEN-Q #1).
    // Resolves to gDude everywhere else, byte-identically.
    programStackPushPointer(program, scriptContextDude(program));
}

// NOTE: The implementation is the same as in [opGetTarget].
//
// obj_being_used_with
// 0x4556EC op_obj_being_used_with
static void opGetObjectBeingUsed(Program* program)
{
    Object* object = nullptr;

    int sid = scriptGetSid(program);

    Script* script;
    if (scriptGetScript(sid, &script) != -1) {
        object = script->target;
    } else {
        scriptPredefinedError(program, "obj_being_used_with", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
    }

    programStackPushPointer(program, object);
}

// local_var
// 0x455740 op_local_var
static void opGetLocalVar(Program* program)
{
    int data = programStackPopInteger(program);

    ProgramValue value;
    value.opcode = VALUE_TYPE_INT;
    value.integerValue = -1;

    scriptContextGetLocalVar(program, data, value);

    programStackPushValue(program, value);
}

// set_local_var
// 0x4557C8 op_set_local_var
static void opSetLocalVar(Program* program)
{
    ProgramValue value = programStackPopValue(program);
    int variable = programStackPopInteger(program);

    scriptContextSetLocalVar(program, variable, value);
}

// map_var
// 0x455858 op_map_var
static void opGetMapVar(Program* program)
{
    int data = programStackPopInteger(program);

    ProgramValue value;
    if (mapGetGlobalVar(data, value) == -1) {
        value.opcode = VALUE_TYPE_INT;
        value.integerValue = -1;
    }

    programStackPushValue(program, value);
}

// set_map_var
// 0x4558C8 op_set_map_var
static void opSetMapVar(Program* program)
{
    ProgramValue value = programStackPopValue(program);
    int variable = programStackPopInteger(program);

    mapSetGlobalVar(variable, value);
}

// global_var
// 0x455950 op_global_var
static void opGetGlobalVar(Program* program)
{
    GameGlobalVar variable = programStackPopEnum<GameGlobalVar>(program);

    if (gGameGlobalVarsLength != 0) {
        void* ptr = gameGetGlobalPointer(variable);
        int addiction;
        if (ptr != nullptr) {
            programStackPushPointer(program, ptr);
        } else if (itemScriptGetAddiction(variable, &addiction)) {
            // Co-op: the addiction of the player this script is dealing with.
            programStackPushInteger(program, addiction);
        } else if (serverNightSwitchGet(program, variable, &addiction)) {
            programStackPushInteger(program, addiction);
        } else {
            programStackPushInteger(program, gameGetGlobalVar(variable));
        }
    } else {
        scriptError("\nScript Error: %s: op_global_var: no global vars found!", program->name);
        programStackPushInteger(program, -1);
    }
}

// set_global_var
// 0x4559EC op_set_global_var
// 0x80C6
static void opSetGlobalVar(Program* program)
{
    ProgramValue value = programStackPopValue(program);
    GameGlobalVar variable = programStackPopEnum<GameGlobalVar>(program);

    // F2_TRACE_GVAR=<index>: name the script that writes this global, and what it
    // wrote. Investigation aid for "who moves gvar N on load" -- fprintf, not
    // debugPrint, because neither f2_server nor the probe registers a debug proc.
    if (const char* traceVar = getenv("F2_TRACE_GVAR")) {
        if (atoi(traceVar) == variable) {
            fprintf(stderr, "f2-trace: set_global_var %d = %d  by '%s'\n",
                variable,
                value.opcode == VALUE_TYPE_PTR ? 0 : value.integerValue,
                program->name != nullptr ? program->name : "(unnamed)");
        }
    }

    if (gGameGlobalVarsLength != 0) {
        if (value.opcode == VALUE_TYPE_PTR) {
            gameSetGlobalPointer(variable, value.pointerValue);
            gameSetGlobalVar(variable, 0);
        } else {
            int newValue = scriptHooks_SetGlobalVar(variable, value.integerValue);
            gameSetGlobalPointer(variable, nullptr);
            // Co-op: a doctor who cures an addiction cures the player in front of them.
            if (!itemScriptSetAddiction(variable, newValue) && !serverNightSwitchSet(program, variable, newValue)) {
                gameSetGlobalVar(variable, newValue);
            }
        }
    } else {
        scriptError("\nScript Error: %s: op_set_global_var: no global vars found!", program->name);
    }
}

// script_action
// 0x455A90 op_script_action
static void opGetScriptAction(Program* program)
{
    int action = 0;

    int sid = scriptGetSid(program);

    Script* script;
    if (scriptGetScript(sid, &script) != -1) {
        action = script->action;
    } else {
        scriptPredefinedError(program, "script_action", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
    }

    programStackPushInteger(program, action);
}

// obj_type
// 0x455AE4 op_obj_type
static void opGetObjectType(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    ObjectType objectType = OBJ_TYPE_INVALID;
    if (object != nullptr) {
        objectType = FrmId(object).objectType();
    }

    programStackPushInteger(program, objectType);
}

// obj_item_subtype
// 0x455B6C op_obj_item_subtype
static void opGetItemType(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    ItemType itemType = ITEM_TYPE_INVALID;
    const ProtoId protoId = obj;
    if (protoId.objectType() == OBJ_TYPE_ITEM) {
        Proto* proto;
        if (protoGetProto(protoId, &proto) != -1) {
            itemType = itemGetType(obj);
        }
    }

    programStackPushInteger(program, itemType);
}

// get_critter_stat
// 0x455C10 op_get_critter_stat
static void opGetCritterStat(Program* program)
{
    Stat stat = programStackPopEnum<Stat>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (stat == STAT_LUCK) {
        object = serverJinxedPlayer(program, object);
    }

    int value = -1;
    if (object != nullptr) {
        value = critterGetStat(object, stat);
    } else {
        scriptPredefinedError(program, "get_critter_stat", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, value);
}

// NOTE: Despite it's name it does not actually "set" stat, but "adjust". So
// it's last argument is amount of adjustment, not it's final value.
//
// set_critter_stat
// 0x455CCC op_set_critter_stat
static void opSetCritterStat(Program* program)
{
    int value = programStackPopInteger(program);
    Stat stat = programStackPopEnum<Stat>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (stat == STAT_LUCK) {
        object = serverJinxedPlayer(program, object);
    }

    int result = 0;
    if (object != nullptr) {
        // Vanilla restricts this to the player; the N-actor reading of that
        // restriction is ANY player actor, not the host alone.
        if (playerActorIs(object) || (stat == STAT_UNARMED_DAMAGE && ProtoId(object).objectType() == OBJ_TYPE_CRITTER)) {
            critterAdjustBaseStat(object, stat, value);
            if (playerActorIs(object)) {
                sfall_gl_scr_set_player(program, object);
            }
        } else {
            scriptPredefinedError(program, "set_critter_stat", SCRIPT_ERROR_FOLLOWS);
            debugPrint(" Can't modify anyone except obj_dude!");
            result = -1;
        }
    } else {
        scriptPredefinedError(program, "set_critter_stat", SCRIPT_ERROR_OBJECT_IS_NULL);
        result = -1;
    }

    programStackPushInteger(program, result);
}

// ►► A SCRIPT'S GESTURE IS SHOWN TO THE PLAYERS (GitHub issue 40, bugs/074).
//
// A script animates a critter with animate_stand_obj (the Den's orphans picking a
// pocket), anim(), or its own reg_anim sequence. On the dedicated server an animation is
// nothing unless a record section is open to catch it, and no script opcode opened one:
// the players saw the float text or the missing caps and no movement. These two open an
// ambient section around what a script registers and ship it as a sequence, which every
// viewer plays through its own engine.
//
// Critters only. An animation on scenery leaves it on its last frame in the real engine
// (a trap sprung, a lid open), which is state the server would have to hold too; that
// is not attempted here, so nothing is shown that the server does not also believe.
// Out of combat only, as the opcodes themselves are.
//
// And only a critter that has its network id. A map's scripts run while the map loads
// (Bess is laid down by her map_enter procedure), before the ids are handed out; the
// recorder takes an object it cannot name for one the sequence creates, and a viewer
// would be told to make a second Bess. Nothing is sent during a load, and the pose is
// settled on the server either way, so nothing is lost by not recording it.
static bool scriptGestureRecordBegin(Object* object)
{
    if (object == nullptr || objectTypeFromPid(object->pid) != OBJ_TYPE_CRITTER || object->netId <= 0
        || !serverDedicatedActive() || !presRecordEnabled() || presRecordActive() || isInCombat()) {
        return false;
    }
    presRecordAmbientBegin();
    return true;
}

static void scriptGestureRecordShip(bool recording, Object* actor)
{
    if (!recording) {
        return;
    }
    presRecordAmbientEnd();
    if (presRecordOpCount() > 2) {
        if (getenv("F2_TRACE_EVENTS") != nullptr) {
            fprintf(stderr, "[gesture] net=%d pid=0x%X: a script's animation shipped (%d ops)\n",
                actor->netId, actor->pid, presRecordOpCount());
        }
        presenter()->presSeq(presRecordData(), presRecordSize(), presRecordOpCount(), actor->netId);
    }
}

// ►► ONE anim() AT A TIME ON A CRITTER (GitHub issue 55, bugs/079).
//
// The real engine refuses to register an animation on a critter that is still inside
// another sequence (_check_registry), and scripts lean on that. The Temple's spear traps
// call anim(source_obj, dodge) once for every hex the spear flies, seven to ten times in
// one run of the script, and in the real engine the player flinches once. On the server
// an animation is nothing, so a critter is never "still inside" one, and since bugs/074
// every one of those calls was recorded and sent: a viewer queued them all behind each
// other and its player stood through ten dodges in a row.
//
// So the server remembers, per critter, until when the last anim() it sent is on the
// players' screens (the recorder's own figure for it), and sends no other anim() for that
// critter before then. What the opcode does to the critter's state is applied every time,
// as it always was: only the showing is refused, which is all the real engine refuses.
struct ScriptAnimShown {
    int netId;
    unsigned int at;
    unsigned int durationMs;
};
static std::vector<ScriptAnimShown> gScriptAnimShown;

static bool scriptAnimStillShown(Object* object)
{
    if (gScriptAnimShown.empty()) {
        return false;
    }
    unsigned int now = getTicks();
    bool shown = false;
    for (size_t index = 0; index < gScriptAnimShown.size();) {
        const ScriptAnimShown& entry = gScriptAnimShown[index];
        if (getTicksBetween(now, entry.at) >= entry.durationMs) {
            gScriptAnimShown.erase(gScriptAnimShown.begin() + index);
            continue;
        }
        if (entry.netId == object->netId) {
            shown = true;
        }
        index++;
    }
    return shown;
}

static void scriptAnimNoteShown(Object* object, int durationMs)
{
    if (durationMs > 0) {
        gScriptAnimShown.push_back(ScriptAnimShown { object->netId, getTicks(), (unsigned int)durationMs });
    }
}

static bool scriptPoseIsLying(int anim)
{
    return (anim >= FIRST_KNOCKDOWN_AND_DEATH_ANIM && anim <= LAST_KNOCKDOWN_AND_DEATH_ANIM)
        || (anim >= FIRST_SF_DEATH_ANIM && anim <= LAST_SF_DEATH_ANIM);
}

// ►► THE ART A SCRIPT'S ANIMATION LEAVES A CRITTER IN (GitHub issues 42 and 40, bugs/072,
// bugs/074). In the real engine a critter is left in the art of the last animation that
// played, and the end of a sequence stands it up unless that art is a lying one
// (_anim_set_end, critterIsProne). On the dedicated server an animation is nothing,
// so after a script's sequence the critter's art was whatever it had been before, or
// whatever a set-fid in the same script had left: Bess stood on her broken leg, and a
// Den orphan that had tried a pocket kept its hands-raised art for good (anim() sets
// that art, and the animate_stand_obj that follows it and stands the critter again in
// the real engine did nothing here).
//
// So the server settles it, with the last animation the script played on the critter:
// a fall or a lying single frame leaves it lying (in the single frame, which is how a
// viewer and a save want it), anything else leaves it standing. Dedicated server only: a
// client's real engine does this itself, and the goldens are unchanged.
static void scriptSettleCritterArt(Object* critter, int lastAnim)
{
    if (!serverDedicatedActive() || critter == nullptr || FrmId(critter).objectType() != OBJ_TYPE_CRITTER
        || ProtoId(critter).objectType() != OBJ_TYPE_CRITTER || critterIsDead(critter)) {
        return;
    }
    int pose = ANIM_STAND;
    if (scriptPoseIsLying(lastAnim)) {
        // The single frame of the same fall: 20..35 and 48..63 run in step.
        pose = lastAnim <= LAST_KNOCKDOWN_AND_DEATH_ANIM
            ? lastAnim + (FIRST_SF_DEATH_ANIM - FIRST_KNOCKDOWN_AND_DEATH_ANIM)
            : lastAnim;
    }
    if (FrmId(critter).animationType() == pose) {
        return;
    }
    const FrmId frmId = FrmId(critter, static_cast<AnimationType>(pose), critter->rotation + 1);
    if (!frmId.exist()) {
        return;
    }
    if (getenv("F2_TRACE_EVENTS") != nullptr) {
        fprintf(stderr, "[pose] net=%d pid=0x%X script animation ended on anim %d: art anim %d -> %d\n",
            critter->netId, critter->pid, lastAnim, static_cast<int>(FrmId(critter).animationType()), pose);
    }
    objectSetFrmId(critter, frmId, nullptr);
    objectSetFrame(critter, 0, nullptr);
}

// animate_stand_obj
// 0x455DC8 op_animate_stand_obj
static void opAnimateStand(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    if (object == nullptr) {
        ScriptContextRef context;
        if (!scriptContextResolve(program, &context)) {
            scriptPredefinedError(program, "animate_stand_obj", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
            return;
        }

        if (!scriptContextConsumeOverrideSelf(program, &object)) {
            object = scriptGetSelf(program);
        }

        if (object == nullptr) {
            scriptPredefinedError(program, "animate_stand_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
            return;
        }
    }

    if (!animationCheckCombatMode()) {
        bool recording = scriptGestureRecordBegin(object);
        reg_anim_begin(ANIMATION_REQUEST_UNRESERVED);
        animationRegisterAnimate(object, ANIM_STAND, 0);
        reg_anim_end();
        scriptGestureRecordShip(recording, object);
        scriptSettleCritterArt(object, ANIM_STAND);
    }
}

// animate_stand_reverse_obj
// 0x455E7C op_animate_stand_reverse_obj
static void opAnimateStandReverse(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    if (object == nullptr) {
        ScriptContextRef context;
        if (!scriptContextResolve(program, &context)) {
            scriptPredefinedError(program, "animate_stand_reverse_obj", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
            return;
        }

        if (!scriptContextConsumeOverrideSelf(program, &object)) {
            object = scriptGetSelf(program);
        }

        if (object == nullptr) {
            scriptPredefinedError(program, "animate_stand_reverse_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
            return;
        }
    }

    if (!animationCheckCombatMode()) {
        bool recording = scriptGestureRecordBegin(object);
        reg_anim_begin(ANIMATION_REQUEST_UNRESERVED);
        animationRegisterAnimateReversed(object, ANIM_STAND, 0);
        reg_anim_end();
        scriptGestureRecordShip(recording, object);
        scriptSettleCritterArt(object, ANIM_STAND);
    }
}

// animate_move_obj_to_tile
// 0x455F30 op_animate_move_obj_to_tile
static void opAnimateMoveObjectToTile(Program* program)
{
    int flags = programStackPopInteger(program);
    int tile = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptPredefinedError(program, "animate_move_obj_to_tile", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (tile <= -1) {
        return;
    }

    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        scriptPredefinedError(program, "animate_move_obj_to_tile", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
        return;
    }

    if (!critterIsActive(object)) {
        return;
    }

    if (isInCombat()) {
        return;
    }

    if ((flags & 0x10) != 0) {
        reg_anim_clear(object);
        flags &= ~0x10;
    }

    reg_anim_begin(ANIMATION_REQUEST_UNRESERVED);

    if (flags == 0) {
        animationRegisterMoveToTile(object, tile, object->elevation, -1, 0);
    } else {
        animationRegisterRunToTile(object, tile, object->elevation, -1, 0);
    }

    reg_anim_end();
}

// tile_in_tile_rect
// 0x45607C op_tile_in_tile_rect
static void opTileInTileRect(Program* program)
{
    Point points[5];

    for (int arg = 0; arg < 5; arg++) {
        int value = programStackPopInteger(program);

        points[arg].x = value % 200;
        points[arg].y = value / 200;
    }

    int x = points[0].x;
    int y = points[0].y;

    int minX = points[1].x;
    int maxX = points[4].x;

    int minY = points[4].y;
    int maxY = points[1].y;

    int result = 0;
    if (x >= minX && x <= maxX && y >= minY && y <= maxY) {
        result = 1;
    }

    programStackPushInteger(program, result);
}

// make_daytime
// 0x456170
static void opMakeDayTime(Program* program)
{
}

// tile_distance
// 0x456174 op_tile_distance
static void opTileDistanceBetween(Program* program)
{
    int tile2 = programStackPopInteger(program);
    int tile1 = programStackPopInteger(program);

    int distance = tileDistanceBetween(tile1, tile2);

    programStackPushInteger(program, distance);
}

// tile_distance_objs
// 0x456228 op_tile_distance_objs
static void opTileDistanceBetweenObjects(Program* program)
{
    Object* object2 = static_cast<Object*>(programStackPopPointer(program));
    Object* object1 = static_cast<Object*>(programStackPopPointer(program));

    // used as no path value within scripts
    int distance = TILE_MAX_DISTANCE;
    if (object1 != nullptr && object2 != nullptr) {
        if ((uintptr_t)object2 >= HEX_GRID_SIZE && (uintptr_t)object1 >= HEX_GRID_SIZE) {
            if (object1->elevation == object2->elevation) {
                distance = tileDistanceBetween(object1->tile, object2->tile);
            }
        } else {
            scriptPredefinedError(program, "tile_distance_objs", SCRIPT_ERROR_FOLLOWS);
            debugPrint(" Passed a tile # instead of an object!!!BADBADBAD!");
        }
    }

    programStackPushInteger(program, distance);
}

// tile_num
// 0x456324 op_tile_num
static void opGetObjectTile(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    int tile = -1;
    if (obj != nullptr) {
        tile = obj->tile;
    } else {
        scriptPredefinedError(program, "tile_num", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, tile);
}

// tile_num_in_direction
// 0x4563B4 op_tile_num_in_direction
static void opGetTileInDirection(Program* program)
{
    int distance = programStackPopInteger(program);
    Rotation rotation = programStackPopEnum<Rotation>(program);
    // The pariah dog and the dogs of the wastes hand over the player instead of a tile. There is
    // no such hex, so they stay where they are; an error here would end their script for good.
    ProgramValue originValue = programStackPopValue(program);
    int origin = originValue.isInt() ? originValue.integerValue : -1;

    int tile = -1;

    if (origin != -1) {
        if (rotationIsValid(rotation)) {
            if (distance != 0) {
                tile = tileGetTileInDirection(origin, rotation, distance);
                if (tile < -1) {
                    debugPrint("\nError: %s: op_tile_num_in_direction got #: %d", program->name, tile);
                    tile = -1;
                }
            }
        } else {
            scriptPredefinedError(program, "tile_num_in_direction", SCRIPT_ERROR_FOLLOWS);
            debugPrint(" rotation out of Range!");
        }
    } else {
        scriptPredefinedError(program, "tile_num_in_direction", SCRIPT_ERROR_FOLLOWS);
        debugPrint(" tileNum is -1!");
    }

    programStackPushInteger(program, tile);
}

// pickup_obj
// 0x4564D4 op_pickup_obj
static void opPickup(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        return;
    }

    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        scriptPredefinedError(program, "pickup_obj", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
        return;
    }

    Object* self = nullptr;
    if (!scriptContextConsumeOverrideSelf(program, &self)) {
        if (context.kind == ScriptContextKind::NormalScript) {
            self = context.script->target;
        } else {
            self = scriptGetSelf(program);
        }
    }

    if (self == nullptr) {
        scriptPredefinedError(program, "pickup_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    actionPickUp(self, object);
}

// drop_obj
// 0x456580 op_drop_obj
static void opDrop(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        return;
    }

    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        scriptPredefinedError(program, "drop_obj", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
        return;
    }

    Object* self = nullptr;
    if (!scriptContextConsumeOverrideSelf(program, &self)) {
        if (context.kind == ScriptContextKind::NormalScript) {
            self = context.script->target;
        } else {
            self = scriptGetSelf(program);
        }
    }

    if (self == nullptr) {
        scriptPredefinedError(program, "drop_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    objectDrop(self, object);
}

// add_obj_to_inven
// 0x45662C op_add_obj_to_inven
static void opAddObjectToInventory(Program* program)
{
    Object* item = static_cast<Object*>(programStackPopPointer(program));
    Object* owner = static_cast<Object*>(programStackPopPointer(program));

    if (owner == nullptr || item == nullptr) {
        return;
    }

    if (item->owner == nullptr) {
        if (itemAdd(owner, item, 1) == 0) {
            Rect rect;
            _obj_disconnect(item, &rect);
            presenter()->worldInvalidateRect(&rect, item->elevation);
        }
    } else {
        scriptPredefinedError(program, "add_obj_to_inven", SCRIPT_ERROR_FOLLOWS);
        debugPrint(" Item was already attached to something else!");
    }
}

// rm_obj_from_inven
// 0x456708 op_rm_obj_from_inven
static void opRemoveObjectFromInventory(Program* program)
{
    Object* item = static_cast<Object*>(programStackPopPointer(program));
    Object* owner = static_cast<Object*>(programStackPopPointer(program));

    if (owner == nullptr || item == nullptr) {
        return;
    }

    bool updateFlags = false;
    ObjectFlags flags = OBJECT_NONE;

    if ((item->flags & OBJECT_EQUIPPED) != OBJECT_NONE) {
        if ((item->flags & OBJECT_IN_LEFT_HAND) != OBJECT_NONE) {
            flags |= OBJECT_IN_LEFT_HAND;
        }

        if ((item->flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
            flags |= OBJECT_IN_RIGHT_HAND;
        }

        if ((item->flags & OBJECT_WORN) != OBJECT_NONE) {
            flags |= OBJECT_WORN;
        }

        updateFlags = true;
    }

    if (itemRemoveWithReason(owner, item, 1, RemoveInventoryObjectHookReason::ItemRemoved) == 0) {
        Rect rect;
        _obj_connect(item, 1, ELEVATION_FIRST, &rect);
        presenter()->worldInvalidateRect(&rect, item->elevation);

        if (updateFlags) {
            correctFidForRemovedItem(owner, item, flags);
        }
    }
}

// wield_obj_critter
// 0x45681C op_wield_obj_critter
static void opWieldItem(Program* program)
{
    Object* item = static_cast<Object*>(programStackPopPointer(program));
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    if (critter == nullptr) {
        scriptPredefinedError(program, "wield_obj_critter", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (item == nullptr) {
        scriptPredefinedError(program, "wield_obj_critter", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (ProtoId(critter).objectType() != OBJ_TYPE_CRITTER) {
        scriptPredefinedError(program, "wield_obj_critter", SCRIPT_ERROR_FOLLOWS);
        debugPrint(" Only works for critters!  ERROR ERROR ERROR!");
        return;
    }

    Hand hand = HAND_RIGHT;

    bool shouldAdjustArmorClass = false;
    Object* oldArmor = nullptr;
    Object* newArmor = nullptr;

    // Worn armour grants AC / damage-resistance / damage-threshold as BONUS STATS
    // on the wearer, so equipping it must re-run adjustCritterStatsOnArmorChange for EVERY player actor
    // (mirror of the fixed move_obj_inven_to_obj give-back). Gating this on gDude
    // left an EXTRA visibly wearing armour with zero protection until re-equipped
    // through the inventory screen — a combat-math error, not a cosmetic one.
    if (playerActorIs(critter) && itemGetType(item) == ITEM_TYPE_ARMOR) {
        oldArmor = critterGetArmor(critter);

        // SFALL
        shouldAdjustArmorClass = true;
        newArmor = item;
    }

    // Wield into the hand this critter is actually holding up.
    hand = static_cast<Hand>(invenActiveHandFor(critter));

    if (inventoryEquip(critter, item, hand) == -1) {
        scriptPredefinedError(program, "wield_obj_critter", SCRIPT_ERROR_FOLLOWS);
        debugPrint(" inven_wield failed!  ERROR ERROR ERROR!");
        return;
    }

    // Stat give-back is every player actor's; the HUD repaint below is the host's
    // screen only.
    if (shouldAdjustArmorClass) {
        adjustCritterStatsOnArmorChange(critter, oldArmor, newArmor);
    }

    if (critter == gDude) {
        if (shouldAdjustArmorClass) {
            // SFALL
            presenter()->hudArmorClass(false);
        }

        bool animated = !gameUiIsDisabled();
        presenter()->hudItems(animated, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
    }
}

// use_obj
// 0x4569D0 op_use_obj
static void opUseObject(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptPredefinedError(program, "use_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        scriptPredefinedError(program, "use_obj", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
        return;
    }

    Object* self = nullptr;
    Object* actor = nullptr;
    if (scriptContextConsumeOverrideSelf(program, &self)) {
        actor = self;
    } else {
        self = scriptGetSelf(program);
        if (context.kind == ScriptContextKind::NormalScript) {
            actor = context.script->target;
        } else {
            actor = self;
        }
    }

    if (self == nullptr) {
        scriptPredefinedError(program, "use_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (ProtoId(self).objectType() == OBJ_TYPE_CRITTER) {
        if (actor == nullptr) {
            scriptPredefinedError(program, "use_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
            return;
        }

        // A script using a ladder for a player is not that player's own climb.
        Object* interaction = playerInteractionActor();
        playerInteractionActorSet(nullptr);
        _action_use_an_object(actor, object);
        playerInteractionActorSet(interaction);
    } else {
        objectUse(self, object);
    }
}

// obj_can_see_obj
// 0x456AC4 op_obj_can_see_obj
static void opObjectCanSeeObject(Program* program)
{
    Object* object2 = static_cast<Object*>(programStackPopPointer(program));
    Object* object1 = static_cast<Object*>(programStackPopPointer(program));

    bool canSee = false;

    if (object2 != nullptr && object1 != nullptr) {
        // SFALL: Check objects are on the same elevation.
        // CE: These checks are on par with |opObjectCanHearObject|.
        if (object2->elevation == object1->elevation) {
            if (object2->tile != -1 && object1->tile != -1) {
                PerceptionResult perceptionResult = isWithinPerceptionDetailed(object1, object2, PERCEPTION_SEE);
                if (perceptionResult == PERCEPTION_FORCE) {
                    canSee = true;
                } else if (perceptionResult == PERCEPTION_IN_RANGE) {
                    Object* obstacle = nullptr;
                    _make_straight_path(object1, object1->tile, object2->tile, nullptr, &obstacle, 16);
                    if (obstacle == object2) {
                        canSee = true;
                    }
                }
            }
        }
    } else {
        scriptPredefinedError(program, "obj_can_see_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    // F2_TRACE_AGGRO: the perception DECISION POINT for out-of-combat aggro.
    // A wild critter's critter_p_proc calls obj_can_see_obj(self_obj, dude_obj)
    // before attack_complex; this line breaks the "did it see me?" answer into
    // its three gates (same-elevation / in-perception-range / LOS) so a co-op
    // no-aggro repro tells us WHICH one failed, and what dude_obj resolved to
    // (nearest online player vs host). Cheap: off unless the env var is set.
    if (getenv("F2_TRACE_AGGRO") != nullptr && object1 != nullptr && object2 != nullptr) {
        bool sameElev = object2->elevation == object1->elevation;
        bool ranged = sameElev && object2->tile != -1 && object1->tile != -1
            && isWithinPerception(object1, object2);
        fprintf(stderr, "[aggro] can_see self=%p pid=%d -> target=%p pid=%d player=%d | sameElev=%d inPerc=%d dist=%d => %d\n",
            (void*)object1, object1->pid, (void*)object2, object2->pid, playerActorIs(object2) ? 1 : 0,
            sameElev ? 1 : 0, ranged ? 1 : 0, tileDistanceBetween(object1->tile, object2->tile), canSee ? 1 : 0);
    }

    programStackPushInteger(program, canSee);
}

// attack_complex
// 0x456C00 op_attack
static void opAttackComplex(Program* program)
{
    int data[8];

    for (int arg = 0; arg < 7; arg++) {
        data[arg] = programStackPopInteger(program);
    }

    Object* target = static_cast<Object*>(programStackPopPointer(program));
    if (target == nullptr) {
        scriptPredefinedError(program, "attack", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    Object* self = scriptGetSelf(program);
    if (self == nullptr) {
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        return;
    }

    if (!critterIsActive(self) || (self->flags & OBJECT_HIDDEN) != OBJECT_NONE) {
        debugPrint("\n   But is already Inactive (Dead/Stunned/Invisible)");
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        return;
    }

    if (!critterIsActive(target) || (target->flags & OBJECT_HIDDEN) != OBJECT_NONE) {
        debugPrint("\n   But target is already dead or invisible");
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        return;
    }

    if ((target->data.critter.combat.maneuver & CRITTER_MANUEVER_FLEEING) != CRITTER_MANEUVER_NONE) {
        debugPrint("\n   But target is AFRAID");
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        return;
    }

    // Nobody on this floor to name: "the dude" is then the absent first player.
    if (_gdialogActive() || playerActorAway(target)) {
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        return;
    }

    if (serverMatchFighterFor(program) == nullptr) { // a boxer is after one player, not the party
        aiNoteHostilePack(self, target);
    }

    if (isInCombat()) {
        CritterCombatData* combatData = &(self->data.critter.combat);
        if ((combatData->maneuver & CRITTER_MANEUVER_ENGAGING) == CRITTER_MANEUVER_NONE) {
            combatData->maneuver |= CRITTER_MANEUVER_ENGAGING;
            combatData->whoHitMe = target;
        }
    } else {
        CombatStartData combat;
        combat.attacker = self;
        combat.defender = target;
        combat.actionPointsBonus = 0;
        combat.accuracyBonus = data[4];
        combat.damageBonus = 0;
        combat.minDamage = data[3];
        combat.maxDamage = data[2];

        // Match sfall's default attack_complex behavior. Zero leaves the
        // target's computed results intact, including the death flag.
        combat.overrideAttackResults = data[0] != 0;
        combat.targetResults = static_cast<Dam>(data[0]);

        scriptsRequestCombat(&combat);
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// start_gdialog
// 0x456DF0 op_start_gdialog
static void opStartGameDialog(Program* program)
{
    BackgroundFrameId background = static_cast<BackgroundFrameId>(programStackPopInteger(program)); // no validation here as called often with -1
    HeadFrameId head = static_cast<HeadFrameId>(programStackPopInteger(program)); // no validation here as called often with -1
    int reactionLevel = programStackPopInteger(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));
    programStackPopInteger(program);

    if (isInCombat()) {
        return;
    }

    if (obj == nullptr) {
        scriptPredefinedError(program, "start_gdialog", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    gGameDialogHeadFrmId = HeadFrameId::Invalid;
    const ProtoId protoId = obj;
    if (protoId.objectType() == OBJ_TYPE_CRITTER) {
        Proto* proto;
        if (protoGetProto(protoId, &proto) == -1) {
            return;
        }
    }

    const HeadFrmId headFrmId = head;
    if (headFrmId.valid()) {
        gGameDialogHeadFrmId = headFrmId;
    }

    gameDialogSetBackground(background);
    gGameDialogReactionOrFidget = reactionLevel;

    // SFALL: Use the start_gdialog target instead of the current dialog target,
    // which can be null outside talk_p_proc.
    bool startGameDialogFix = false;
    configGetBool(&gContentConfig, CONTENT_CONFIG_DIALOG_SECTION, "start_gdialog_fix", &startGameDialogFix);
    if (gGameDialogHeadFrmId.valid() && (!startGameDialogFix || reactionLevel == -1)) {
        int npcReactionValue = reactionGetValue(obj);
        NpcReaction npcReactionType = reactionTranslateValue(npcReactionValue);
        switch (npcReactionType) {
        case NPC_REACTION_BAD:
            gGameDialogReactionOrFidget = static_cast<int>(HeadFidget::Bad);
            break;
        case NPC_REACTION_NEUTRAL:
            gGameDialogReactionOrFidget = static_cast<int>(HeadFidget::Neutral);
            break;
        case NPC_REACTION_GOOD:
            gGameDialogReactionOrFidget = static_cast<int>(HeadFidget::Good);
            break;
        }
    }

    gGameDialogSid = scriptGetSid(program);
    gGameDialogSpeaker = scriptGetSelf(program);
    serverDialogNoteOpener(program, gGameDialogSpeaker);
    _gdialogInitFromScript(gGameDialogHeadFrmId, static_cast<HeadFidget>(gGameDialogReactionOrFidget));
}

// end_dialogue
// 0x456F80 op_end_dialogue
static void opEndGameDialog(Program* program)
{
    if (_gdialogExitFromScript() != -1) {
        gGameDialogSpeaker = nullptr;
        gGameDialogSid = -1;
    }
}

// dialogue_reaction
// 0x456FA4 op_dialogue_reaction
static void opGameDialogReaction(Program* program)
{
    int value = programStackPopInteger(program);

    gGameDialogReactionOrFidget = value;
    _talk_to_critter_reacts(value);
}

// metarule3
// 0x457110 op_metarule3
static void opMetarule3(Program* program)
{
    ProgramValue param3 = programStackPopValue(program);
    ProgramValue param2 = programStackPopValue(program);
    ProgramValue param1 = programStackPopValue(program);
    int rule = programStackPopInteger(program);

    ProgramValue result;
    result.opcode = VALUE_TYPE_INT;
    result.integerValue = 0;

    switch (rule) {
    case METARULE3_CLR_FIXED_TIMED_EVENTS:
        if (1) {
            _scrSetQueueTestVals(static_cast<Object*>(param1.pointerValue), param2.integerValue);
            queueClearByEventType(EVENT_TYPE_SCRIPT, _scrQueueRemoveFixed);
        }
        break;
    case METARULE3_MARK_SUBTILE:
        result.integerValue = wmSubTileMarkRadiusVisited(param1.integerValue, param2.integerValue, param3.integerValue);
        break;
    case METARULE3_GET_KILL_COUNT:
        if (!killTypeOverrideIsValid(param1.integerValue)) {
            debugPrint("\n%s: metarule3: GET_KILL_COUNT invalid kill type %d", program->name, param1.integerValue);
        }
        result.integerValue = killsGetByType(static_cast<KillType>(param1.integerValue));
        break;
    case METARULE3_MARK_MAP_ENTRANCE:
        result.integerValue = wmMapMarkMapEntranceState(static_cast<Map>(param1.integerValue), static_cast<MapElevation>(param2.integerValue), param3.integerValue);
        break;
    case METARULE3_WM_SUBTILE_STATE:
        if (1) {
            int state;
            if (wmSubTileGetVisitedState(param1.integerValue, param2.integerValue, &state) == 0) {
                result.integerValue = state;
            }
        }
        break;
    case METARULE3_TILE_GET_NEXT_CRITTER:
        if (1) {
            int tile = param1.integerValue;
            MapElevation elevation = static_cast<MapElevation>(param2.integerValue);
            Object* previousCritter = static_cast<Object*>(param3.pointerValue);

            bool critterFound = previousCritter == nullptr;

            Object* object = objectFindFirstAtLocation(elevation, tile);
            while (object != nullptr) {
                if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
                    if (critterFound) {
                        result.opcode = VALUE_TYPE_PTR;
                        result.pointerValue = object;
                        break;
                    }
                }

                if (object == previousCritter) {
                    critterFound = true;
                }

                object = objectFindNextAtLocation();
            }
        }
        break;
    case METARULE3_ART_SET_BASE_FID_NUM:
        if (1) {
            Object* obj = static_cast<Object*>(param1.pointerValue);
            if (obj == nullptr) {
                break;
            }

            int frameId = param2.integerValue;
            if (frameId > FrmId::kMaxFrameId) {
                frameId = FrmId(frameId).frameId();
            }

            const FrmId frmId = FrmId(obj);
            const FrmId newFrmId = FrmId(frmId.objectType(),
                frameId,
                frmId.animationType(),
                frmId.weaponAnimation(),
                frmId.rotation());

            Rect updatedRect;
            objectSetFrmId(obj, newFrmId, &updatedRect);
            presenter()->worldInvalidateRect(&updatedRect, gElevation);
        }
        break;
    case METARULE3_TILE_SET_CENTER:
        result.integerValue = tileSetCenter(param1.integerValue, TILE_SET_CENTER_REFRESH_WINDOW);
        break;
    case METARULE3_CHEM_USE_LEVEL:
        result.integerValue = aiGetChemUse(static_cast<Object*>(param1.pointerValue));
        break;
    case METARULE3_CAR_OUT_OF_FUEL:
        result.integerValue = wmCarIsOutOfGas() ? 1 : 0;
        break;
    case METARULE3_MAP_GET_LOAD_AREA:
        result.integerValue = mapGetLoadedAreaId();
        break;
    }

    programStackPushValue(program, result);
}

// set_map_music
// 0x45734C op_set_map_music
static void opSetMapMusic(Program* program)
{
    char* string = programStackPopString(program);
    Map mapIndex = programStackPopEnum<Map>(program);

    debugPrint("\nset_map_music: %d, %s", mapIndex, string);
    wmSetMapMusic(mapIndex, string);
}

// NOTE: Function name is a bit misleading. Last parameter is a boolean value
// where 1 or true makes object invisible, and value 0 (false) makes it visible
// again. So a better name for this function is opSetObjectInvisible.
//
//
// set_obj_visibility
// 0x45741C op_set_obj_visibility
static void opSetObjectVisibility(Program* program)
{
    int invisible = programStackPopInteger(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    if (obj == nullptr) {
        scriptPredefinedError(program, "set_obj_visibility", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (_isLoadingGame()) {
        debugPrint("Error: attempt to set_obj_visibility in load/save-game: %s!", program->name);
        return;
    }

    if (invisible != 0) {
        if ((obj->flags & OBJECT_HIDDEN) == OBJECT_NONE) {
            if (isInCombat()) {
                objectDisableOutline(obj, nullptr);
                objectClearOutline(obj, nullptr);
            }

            Rect rect;
            if (objectHide(obj, &rect) != -1) {
                if (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER) {
                    obj->flags |= OBJECT_NO_BLOCK;
                }

                presenter()->worldInvalidateRect(&rect, obj->elevation);
            }
        }
    } else {
        if ((obj->flags & OBJECT_HIDDEN) != OBJECT_NONE) {
            if (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER) {
                obj->flags &= ~OBJECT_NO_BLOCK;
            }

            Rect rect;
            if (objectShow(obj, &rect) != -1) {
                presenter()->worldInvalidateRect(&rect, obj->elevation);
            }
        }
    }
}

// load_map
// 0x45755C op_load_map
static void opLoadMap(Program* program)
{
    int param = programStackPopInteger(program);
    ProgramValue mapIndexOrName = programStackPopValue(program);

    char* mapName = nullptr;

    if ((mapIndexOrName.opcode & VALUE_TYPE_MASK) != VALUE_TYPE_INT) {
        if ((mapIndexOrName.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
            mapName = programGetString(program, mapIndexOrName.opcode, mapIndexOrName.integerValue);
        } else {
            programFatalError("script error: %s: invalid arg 1 to load_map", program->name);
        }
    }

    Map mapIndex = MAP_INVALID;

    if (mapName != nullptr) {
        gGameGlobalVars[GVAR_LOAD_MAP_INDEX] = param;
        mapIndex = wmMapMatchNameToIdx(mapName);
    } else {
        if (mapIsValid(mapIndexOrName.integerValue)) {
            gGameGlobalVars[GVAR_LOAD_MAP_INDEX] = param;
            mapIndex = static_cast<Map>(mapIndexOrName.integerValue);
        }
    }

    if (mapIndex != -1) {
        MapTransition transition;
        transition.map = mapIndex;
        transition.elevation = ELEVATION_INVALID;
        transition.tile = -1;
        transition.rotation = ROTATION_INVALID;
        mapSetTransition(&transition);
    }
}

// wm_area_set_pos
// 0x457680 op_wm_area_set_pos
static void opWorldmapCitySetPos(Program* program)
{
    int y = programStackPopInteger(program);
    int x = programStackPopInteger(program);
    City city = programStackPopEnum<City>(program);

    if (wmAreaSetWorldPos(city, x, y) == -1) {
        scriptPredefinedError(program, "wm_area_set_pos", SCRIPT_ERROR_FOLLOWS);
        debugPrint("Invalid Parameter!");
    }
}

// set_exit_grids
// 0x457730 op_set_exit_grids
static void opSetExitGrids(Program* program)
{
    int destinationRotation = programStackPopInteger(program);
    int destinationTile = programStackPopInteger(program);
    MapElevation destinationElevation = programStackPopEnum<MapElevation>(program);
    Map destinationMap = programStackPopEnum<Map>(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);

    Object* object = objectFindFirstAtElevation(elevation);
    while (object != nullptr) {
        if (isExitGridProtoId(object)) {
            object->data.misc.map = destinationMap;
            object->data.misc.tile = destinationTile;
            object->data.misc.elevation = destinationElevation;
        }
        object = objectFindNextAtElevation();
    }
}

// anim_busy
// 0x4577EC op_anim_busy
static void opAnimBusy(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    int rc = 0;
    if (object != nullptr) {
        rc = animationIsBusyForScript(object);
    } else {
        scriptPredefinedError(program, "anim_busy", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, rc);
}

// critter_heal
// 0x457880 op_critter_heal
static void opCritterHeal(Program* program)
{
    int amount = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    int rc = critterAdjustHitPoints(critter, amount);

    if (critter == gDude) {
        presenter()->hudHitPoints(true);
    }

    programStackPushInteger(program, rc);
}

// set_light_level
// 0x457934 op_set_light_level
static void opSetLightLevel(Program* program)
{
    // Maps light level to light intensity.
    //
    // Middle value is mapped one-to-one which corresponds to 50% light level
    // (cavern lighting). Light levels above (51-100%) and below (0-49%) is
    // calculated as percentage from two adjacent light values.
    //
    // 0x453F90
    static const int intensities[3] = {
        LIGHT_INTENSITY_MIN,
        (LIGHT_INTENSITY_MIN + LIGHT_INTENSITY_MAX) / 2,
        LIGHT_INTENSITY_MAX,
    };

    int data = programStackPopInteger(program);

    // The map's script sets the light for the floor "the player" is on. With a player on
    // each floor that floor is the only one it spoke of; the others are asked about in
    // turn (scripts.cc, scriptsLightOtherFloors). Any other script means the whole map.
    Object* viewer = serverDedicatedActive() && scriptGetSid(program) == gMapSid ? scriptContextDude(program) : nullptr;
    auto setLevel = [viewer](int intensity) {
        if (viewer != nullptr && playerActorIs(viewer) && playerActorCount() > 1) {
            lightSetAmbientIntensityForFloor(viewer->elevation, intensity, true);
        } else {
            lightSetAmbientIntensity(intensity, true);
        }
    };

    if (data == 50) {
        setLevel(intensities[1]);
        return;
    }

    int lightIntensity;
    if (data > 50) {
        lightIntensity = intensities[1] + data * (intensities[2] - intensities[1]) / 100;
    } else {
        lightIntensity = intensities[0] + data * (intensities[1] - intensities[0]) / 100;
    }

    setLevel(lightIntensity);
}

// game_time
// 0x4579F4 op_game_time
static void opGetGameTime(Program* program)
{
    int time = gameTimeGetTime();
    programStackPushInteger(program, time);
}

// game_time_in_seconds
// 0x457A18 op_game_time_in_seconds
static void opGetGameTimeInSeconds(Program* program)
{
    int time = gameTimeGetTime();
    programStackPushInteger(program, time / 10);
}

// elevation
// 0x457A44 op_elevation
static void opGetObjectElevation(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    MapElevation elevation = ELEVATION_FIRST;
    if (object != nullptr) {
        elevation = object->elevation;
    } else {
        scriptPredefinedError(program, "elevation", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, elevation);
}

// kill_critter
// 0x457AD4 op_kill_critter
static void opKillCritter(Program* program)
{
    AnimationType deathFrame = programStackPopEnum<AnimationType>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptPredefinedError(program, "kill_critter", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (_isLoadingGame()) {
        debugPrint("\nError: attempt to destroy critter in load/save-game: %s!", program->name);
        return;
    }

    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    Object* self = scriptGetSelf(program);
    bool isSelf = self == object;

    reg_anim_clear(object);
    _combat_delete_critter(object);
    critterKill(object, deathFrame, 1);

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;

    if (isSelf) {
        program->flags |= PROGRAM_FLAG_CHILD_SPAWN;
    }
}

// [forceBack] is to force fall back animation, otherwise it's fall front if it's present
static AnimationType _correctDeath(Object* critter, AnimationType anim, bool forceBack)
{
    if (anim >= ANIM_BIG_HOLE_SF && anim <= ANIM_FALL_FRONT_BLOOD_SF) {
        bool useStandardDeath = false;
        if (settings.preferences.violence_level < VIOLENCE_LEVEL_MAXIMUM_BLOOD) {
            useStandardDeath = true;
        } else {
            const FrmId frmId = FrmId(critter, anim, critter->rotation + 1);
            if (!frmId.exist()) {
                useStandardDeath = true;
            }
        }

        if (useStandardDeath) {
            if (forceBack) {
                anim = ANIM_FALL_BACK;
            } else {
                const FrmId frmId = FrmId(critter, ANIM_FALL_FRONT, critter->rotation + 1);
                if (frmId.exist()) {
                    anim = ANIM_FALL_FRONT;
                } else {
                    anim = ANIM_FALL_BACK;
                }
            }
        }
    }

    return anim;
}

// kill_critter_type
// 0x457CB4 op_kill_critter_type
static void opKillCritterType(Program* program)
{
    // 0x518ED0
    static const AnimationType ftList[] = {
        ANIM_FALL_BACK_BLOOD_SF,
        ANIM_BIG_HOLE_SF,
        ANIM_CHARRED_BODY_SF,
        ANIM_CHUNKS_OF_FLESH_SF,
        ANIM_FALL_FRONT_BLOOD_SF,
        ANIM_FALL_BACK_BLOOD_SF,
        ANIM_DANCING_AUTOFIRE_SF,
        ANIM_SLICED_IN_HALF_SF,
        ANIM_EXPLODED_TO_NOTHING_SF,
        ANIM_FALL_BACK_BLOOD_SF,
        ANIM_FALL_FRONT_BLOOD_SF,
    };

    AnimationType deathFrame = programStackPopEnum<AnimationType>(program);
    const ProtoId protoId = programStackPopProtoId(program);

    if (_isLoadingGame()) {
        debugPrint("\nError: attempt to destroy critter in load/save-game: %s!", program->name);
        return;
    }

    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    Object* previousObj = nullptr;
    int count = 0;
    int ftIndex = 0;

    Object* obj = objectFindFirst();
    while (obj != nullptr) {
        if (FrmId(obj).animationType() < ANIM_FALL_BACK_SF) {
            if ((obj->flags & OBJECT_HIDDEN) == OBJECT_NONE && ProtoId(obj) == protoId && !critterIsDead(obj)) {
                if (obj == previousObj || count > 200) {
                    scriptPredefinedError(program, "kill_critter_type", SCRIPT_ERROR_FOLLOWS);
                    debugPrint(" Infinite loop destroying critters!");
                    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
                    return;
                }

                reg_anim_clear(obj);

                if (deathFrame != 0) {
                    _combat_delete_critter(obj);
                    if (deathFrame == 1) {
                        // Pick next animation from the |ftList|.
                        AnimationType anim = _correctDeath(obj, ftList[ftIndex], true);

                        // SFALL: Fix for incorrect death animation.
                        // CE: The fix is slightly different. Sfall passes
                        // |false| to |correctDeath| to disambiguate usage
                        // between this function and |opAnim|. On |false| it
                        // simply returns |ANIM_FALL_BACK_SF|. Instead of doing
                        // the same, check for standard death animations
                        // returned from |correctDeath| and convert them to
                        // appropariate single frame cousins.
                        switch (anim) {
                        case ANIM_FALL_BACK:
                            anim = ANIM_FALL_BACK_SF;
                            break;
                        case ANIM_FALL_FRONT:
                            anim = ANIM_FALL_FRONT_SF;
                            break;
                        default:
                            break;
                        }

                        critterKill(obj, anim, true);

                        ftIndex += 1;
                        if (ftIndex >= (sizeof(ftList) / sizeof(ftList[0]))) {
                            ftIndex = 0;
                        }
                    } else if (deathFrame >= FIRST_SF_DEATH_ANIM && deathFrame <= LAST_SF_DEATH_ANIM) {
                        // CE: In some cases user-space scripts randomize death
                        // frame between front/back animations but technically
                        // speaking a scripter can provide any single frame
                        // death animation which original code simply ignores.
                        critterKill(obj, deathFrame, true);
                    } else {
                        critterKill(obj, ANIM_FALL_BACK_SF, true);
                    }
                } else {
                    reg_anim_clear(obj);

                    Rect rect;
                    objectDestroy(obj, &rect);
                    presenter()->worldInvalidateRect(&rect, gElevation);
                }

                previousObj = obj;
                count += 1;

                objectFindFirst();

                gMapHeader.lastVisitTime = gameTimeGetTime();
            }
        }

        obj = objectFindNext();
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// critter_dmg
// 0x457EB4 op_critter_damage
static void opCritterDamage(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    int damageTypeWithFlags = programStackPopInteger(program);
    int amount = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptPredefinedError(program, "critter_damage", SCRIPT_ERROR_OBJECT_IS_NULL);
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        return;
    }

    if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
        scriptPredefinedError(program, "critter_damage", SCRIPT_ERROR_FOLLOWS);
        debugPrint(" Can't call on non-critters!");
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        return;
    }

    Object* self = scriptGetSelf(program);
    if (object->data.critter.combat.whoHitMeCid == -1) {
        object->data.critter.combat.whoHitMe = nullptr;
    }

    bool animate = (damageTypeWithFlags & 0x200) == 0;
    bool bypassArmor = (damageTypeWithFlags & 0x100) != 0;
    DamageType damageType = static_cast<DamageType>(damageTypeWithFlags & ~(0x100 | 0x200));
    actionDamage(object->tile, object->elevation, amount, amount, damageType, animate, bypassArmor);

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;

    if (self == object) {
        program->flags |= PROGRAM_FLAG_CHILD_SPAWN;
    }
}

// add_timer_event
// 0x457FF0 op_add_timer_event
static void opAddTimerEvent(Program* program)
{
    int param = programStackPopInteger(program);
    int delay = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptError("\nScript Error: %s: op_add_timer_event: pobj is NULL!", program->name);
        return;
    }

    // Only the first player has a script of their own (obj_dude). A timer "on the player" goes
    // there, or it would be lost (Vault 13 after Gruthar).
    if (object->sid == -1 && playerActorIs(object)) {
        object = playerActorAt(0);
    }

    serverSceneTimerArmed(object->sid, param, delay);
    scriptAddTimerEvent(object->sid, delay, param);
}

// rm_timer_event
// 0x458094 op_rm_timer_event
static void opRemoveTimerEvent(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptError("\nScript Error: %s: op_rm_timer_event: pobj is NULL!", program->name);
        return;
    }

    queueRemoveEvents(object);
    // The first player's script timers stand in for everybody's (opAddTimerEvent).
    if (playerActorIs(object) && object != playerActorAt(0)) {
        queueRemoveEventsByType(playerActorAt(0), EVENT_TYPE_SCRIPT);
    }
}

// Converts seconds into game ticks.
//
// game_ticks
// 0x458108 op_game_ticks
static void opGameTicks(Program* program)
{
    int ticks = programStackPopInteger(program);

    if (ticks < 0) {
        ticks = 0;
    }

    programStackPushInteger(program, ticks * 10);
}

// NOTE: The name of this function is misleading. It has (almost) nothing to do
// with player's "Traits" as a feature. Instead it's used to query many
// information of the critters using passed parameters. It's like "metarule" but
// for critters.
//
// 0x458180 op_has_trait
// has_trait
static void opHasTrait(Program* program)
{
    int param = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    int type = programStackPopInteger(program);

    int result = 0;

    if (object != nullptr) {
        switch (type) {
        case CRITTER_TRAIT_PERK:
            if (param < PERK_COUNT) {
                result = perkGetRank(object, static_cast<Perk>(param));
            } else {
                scriptError("\nScript Error: %s: op_has_trait: Perk out of range", program->name);
            }
            break;
        case CRITTER_TRAIT_OBJECT:
            switch (param) {
            case CRITTER_TRAIT_OBJECT_AI_PACKET:
                if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
                    result = object->data.critter.combat.aiPacket;
                }
                break;
            case CRITTER_TRAIT_OBJECT_TEAM:
                if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
                    result = object->data.critter.combat.team;
                }
                break;
            case CRITTER_TRAIT_OBJECT_ROTATION:
                result = object->rotation;
                break;
            case CRITTER_TRAIT_OBJECT_IS_INVISIBLE:
                result = (object->flags & OBJECT_HIDDEN) == OBJECT_NONE;
                break;
            case CRITTER_TRAIT_OBJECT_GET_INVENTORY_WEIGHT:
                result = objectGetInventoryWeight(object);
                break;
            }
            break;
        case CRITTER_TRAIT_TRAIT:
            if (param < TRAIT_COUNT) {
                // The popped `object` is the subject — every other case above
                // uses it. Without it this asked whether the HOST has the trait
                // no matter which critter the script named, which silently
                // undoes per-actor traits for all script content.
                // Vanilla has the traits of its one player only, and the pariah dog asks for
                // them with itself as the object.
                if (!playerActorIs(object)) {
                    object = scriptContextDude(program);
                }
                result = traitIsSelected(static_cast<Trait>(param), serverJinxedPlayer(program, object));
            } else {
                scriptError("\nScript Error: %s: op_has_trait: Trait out of range", program->name);
            }
            break;
        default:
            scriptError("\nScript Error: %s: op_has_trait: Trait out of range", program->name);
            break;
        }
    } else {
        scriptPredefinedError(program, "has_trait", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, result);
}

// obj_can_hear_obj
// 0x45835C op_obj_can_hear_obj
static void opObjectCanHearObject(Program* program)
{
    Object* object2 = static_cast<Object*>(programStackPopPointer(program));
    Object* object1 = static_cast<Object*>(programStackPopPointer(program));

    bool canHear = false;

    // SFALL: Fix broken implementation.
    // CE: In Sfall this fix is available under "ObjCanHearObjFix" switch and
    // it's not enabled by default. Probably needs testing.
    if (object2 != nullptr && object1 != nullptr) {
        if (object2->elevation == object1->elevation) {
            if (object2->tile != -1 && object1->tile != -1) {
                if (isWithinPerceptionDetailed(object1, object2, PERCEPTION_HEAR) != PERCEPTION_OUT_OF_RANGE) {
                    canHear = true;
                }
            }
        }
    }

    programStackPushInteger(program, canHear);
}

// game_time_hour
// 0x458438 op_game_time_hour
static void opGameTimeHour(Program* program)
{
    int value = gameTimeGetHour();
    programStackPushInteger(program, value);
}

// fixed_param
// 0x45845C op_fixed_param
static void opGetFixedParam(Program* program)
{
    int fixedParam = 0;

    ScriptContextRef context;
    if (scriptContextResolve(program, &context)) {
        if (context.kind == ScriptContextKind::NormalScript) {
            fixedParam = context.script->fixedParam;
        } else {
            fixedParam = context.detached->fixedParam;
        }
    } else {
        scriptPredefinedError(program, "fixed_param", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
    }

    programStackPushInteger(program, fixedParam);
}

// tile_is_visible
// 0x4584B0 op_tile_is_visible
static void opTileIsVisible(Program* program)
{
    int data = programStackPopInteger(program);

    int isVisible = 0;
    if (tileIsVisible(data)) {
        isVisible = 1;
    }

    programStackPushInteger(program, isVisible);
}

// dialogue_system_enter
// 0x458534 op_dialogue_system_enter
static void opGameDialogSystemEnter(Program* program)
{
    Object* self = scriptGetSelf(program);
    if (self == nullptr) {
        return;
    }

    // A viewer's conversations come from the server and nothing on a viewer would
    // ever pick this request up: the pending-dialog state it leaves closes every
    // inventory screen on its first frame (bugs/029).
    if (clientViewerActive()) {
        debugPrint("client-viewer: ignored dialogue_system_enter from %s\n", objectGetName(self));
        return;
    }
    if (ProtoId(self).objectType() == OBJ_TYPE_CRITTER) {
        if (!critterIsActive(self)) {
            return;
        }
    }

    if (isInCombat()) {
        return;
    }

    if (gameRequestState(GameState::DialogActive) == -1) {
        return;
    }

    gGameDialogSpeaker = scriptGetSelf(program);
    serverDialogNoteOpener(program, gGameDialogSpeaker);
}

// action_being_used
// 0x458594 op_action_being_used
static void opGetActionBeingUsed(Program* program)
{
    int action = -1;

    int sid = scriptGetSid(program);

    Script* script;
    if (scriptGetScript(sid, &script) != -1) {
        action = script->actionBeingUsed;
    } else {
        scriptPredefinedError(program, "action_being_used", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
    }

    programStackPushInteger(program, action);
}

// critter_state
// 0x4585E8 op_critter_state
static void opGetCritterState(Program* program)
{
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    int state = CRITTER_STATE_DEAD;
    if (ProtoId(critter).objectType() == OBJ_TYPE_CRITTER) {
        if (critterIsActive(critter)) {
            state = CRITTER_STATE_NORMAL;

            AnimationType anim = FrmId(critter).animationType();
            if (anim >= ANIM_FALL_BACK_SF && anim <= ANIM_FALL_FRONT_SF) {
                state = CRITTER_STATE_PRONE;
            }

            // SFALL: Fix for critter_state function when a critter in combat
            // recovers from the knockout state outside its turn: it's prone
            // until its turn.
            if ((critter->data.critter.combat.results & DAM_KNOCKOUT_WOKEN) != DAM_NONE) {
                state = CRITTER_STATE_PRONE;
            }

            state |= (critter->data.critter.combat.results & DAM_CRIP);
        } else {
            // The boxer's script looks for somebody lying down to call the match. Alone, being
            // killed in the ring ends the game; with others left it has to end the match.
            if (!critterIsDead(critter) || critter == serverMatchFighterFor(program)) {
                state = CRITTER_STATE_PRONE;
            }
        }
    } else {
        scriptPredefinedError(program, "critter_state", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, state);
}

// game_time_advance
// 0x4586C8 op_game_time_advance
static void opGameTimeAdvance(Program* program)
{
    int data = programStackPopInteger(program);

    int days = data / GAME_TIME_TICKS_PER_DAY;
    int remainder = data % GAME_TIME_TICKS_PER_DAY;

    // The world is about to advance UNWATCHED: every queued event and every NPC
    // AI catches up synchronously inside this one call, and each tile step would
    // otherwise be shipped as its own paced glide (measured: 320 MOVEs in one
    // beat on denbus2). Coalesce to final positions — presenter.h TIME-SKIP MOVE
    // COALESCING. Held across the whole op, including the day loop, so an NPC
    // that wanders for three in-game days still costs exactly one snap.
    presenterTimeSkipBegin();

    for (int day = 0; day < days; day++) {
        gameTimeAddTicks(GAME_TIME_TICKS_PER_DAY);
        queueProcessEvents();
    }

    gameTimeAddTicks(remainder);
    queueProcessEvents();

    presenterTimeSkipEnd();
}

// radiation_inc
// 0x458760 op_radiation_inc
static void opRadiationIncrease(Program* program)
{
    int amount = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptPredefinedError(program, "radiation_inc", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    critterAdjustRadiation(object, amount);
}

// radiation_dec
// 0x458800 op_radiation_dec
static void opRadiationDecrease(Program* program)
{
    int amount = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptPredefinedError(program, "radiation_dec", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    int radiation = critterGetRadiation(object);
    int adjustment = radiation >= 0 ? -amount : 0;

    critterAdjustRadiation(object, adjustment);
}

// critter_attempt_placement
// 0x4588B4 op_critter_attempt_placement
static void opCritterAttemptPlacement(Program* program)
{
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int tile = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    if (critter == nullptr) {
        scriptPredefinedError(program, "critter_attempt_placement", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    bool changedFloor = elevation != critter->elevation;
    if (changedFloor && ProtoId(critter).objectType() == OBJ_TYPE_CRITTER) {
        _combat_delete_critter(critter);
    }

    objectSetLocation(critter, 0, elevation, nullptr);

    int rc = objectAttemptPlacement(critter, tile, elevation, 1);

    // Same reasoning as move_to above. Not gated on rc: the placement return convention
    // here is the script's business, and if the initiator only half-landed, the others
    // standing near the target is still closer to the script's intent than being left
    // on the far side of the map.
    scriptRelocateOtherPlayerActors(program, critter, tile, elevation, changedFloor);

    programStackPushInteger(program, rc);
}

// obj_pid
// 0x4589A0 op_obj_pid
static void opGetObjectPid(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    if (obj == nullptr) {
        scriptPredefinedError(program, "obj_pid", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, ProtoId(obj).pid());
}

// cur_map_index
// 0x458A30 op_cur_map_index
static void opGetCurrentMap(Program* program)
{
    Map mapIndex = mapGetCurrentMap();
    programStackPushInteger(program, mapIndex);
}

// critter_add_trait
// 0x458A54 op_critter_add_trait
static void opCritterAddTrait(Program* program)
{
    int value = programStackPopInteger(program);
    int param = programStackPopInteger(program);
    int kind = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    if (kind == CRITTER_TRAIT_PERK && value <= 0) {
        object = serverJinxedPlayer(program, object);
    }

    if (object != nullptr) {
        if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
            switch (kind) {
            case CRITTER_TRAIT_PERK:
                if (1) {
                    char* critterName = critterGetName(object);
                    Perk perk = static_cast<Perk>(param);
                    char* perkName = perkGetName(perk);
                    debugPrint("\nintextra::critter_add_trait: Adding Perk %s to %s", perkName, critterName);

                    if (value > 0) {
                        if (perkAddForce(object, perk) != 0) {
                            scriptError("\nScript Error: %s: op_critter_add_trait: perk_add_force failed", program->name);
                            debugPrint("Perk: %d", param);
                        }
                    } else {
                        if (perkRemove(object, perk) != 0) {
                            // FIXME: typo in debug message, should be perk_sub
                            scriptError("\nScript Error: %s: op_critter_add_trait: per_sub failed", program->name);
                            debugPrint("Perk: %d", param);
                        }
                    }

                    if (object == gDude) {
                        presenter()->hudHitPoints(true);
                    }
                }
                break;
            case CRITTER_TRAIT_OBJECT:
                switch (param) {
                case CRITTER_TRAIT_OBJECT_AI_PACKET:
                    critterSetAiPacket(object, value);
                    break;
                case CRITTER_TRAIT_OBJECT_TEAM:
                    if (objectIsPartyMember(object)) {
                        break;
                    }

                    if (object->data.critter.combat.team == value) {
                        break;
                    }

                    if (_isLoadingGame()) {
                        break;
                    }

                    critterSetTeam(object, value);
                    break;
                }
                break;
            default:
                scriptError("\nScript Error: %s: op_critter_add_trait: Trait out of range", program->name);
                break;
            }
        }
    } else {
        scriptPredefinedError(program, "critter_add_trait", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, -1);
}

// critter_rm_trait
// 0x458C2C op_critter_rm_trait
static void opCritterRemoveTrait(Program* program)
{
    int value = programStackPopInteger(program);
    int param = programStackPopInteger(program);
    int kind = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptPredefinedError(program, "critter_rm_trait", SCRIPT_ERROR_OBJECT_IS_NULL);
        programStackPushInteger(program, -1);
        return;
    }

    if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
        switch (kind) {
        case CRITTER_TRAIT_PERK: {
            Perk perk = static_cast<Perk>(param);
            while (perkGetRank(object, perk) > 0) {
                if (perkRemove(object, perk) != 0) {
                    scriptError("\nScript Error: op_critter_rm_trait: perk_sub failed");
                }
            }
        } break;
        default:
            scriptError("\nScript Error: %s: op_critter_rm_trait: Trait out of range", program->name);
            break;
        }
    }

    programStackPushInteger(program, -1);
}

// proto_data
// 0x458D38 op_proto_data
static void opGetProtoData(Program* program)
{
    int member = programStackPopInteger(program);
    const ProtoId protoId = programStackPopProtoId(program);

    Proto* proto;
    if (protoGetProto(protoId, &proto) == -1) {
        scriptError("\nScript Error: op_proto_data: Could not get proto by pid %d!", protoId.pid());
        programStackPushInteger(program, 0);
        return;
    }

    ProtoDataMemberValue value;
    value.integerValue = 0;
    ProtoDataMemberType valueType;

    ObjectType objType = protoId.objectType();
    switch (objType) {
    case OBJ_TYPE_ITEM:
        valueType = protoGetItemDataMember(proto, static_cast<ItemDataMember>(member), &value);
        break;
    case OBJ_TYPE_CRITTER:
        valueType = protoGetCritterDataMember(proto, static_cast<CritterDataMember>(member), &value);
        break;
    case OBJ_TYPE_SCENERY:
        valueType = protoGetSceneryDataMember(proto, static_cast<SceneryDataMember>(member), &value);
        break;
    case OBJ_TYPE_WALL:
        valueType = protoGetWallDataMember(proto, static_cast<WallDataMember>(member), &value);
        break;
    case OBJ_TYPE_MISC:
        valueType = protoGetMiscDataMember(proto, static_cast<MiscDataMember>(member), &value);
        break;
    default:
        scriptError("\nScript Error: op_proto_data: unsupported object type %d!", objType);
        valueType = PROTO_DATA_MEMBER_TYPE_INT;
        break;
    }

    switch (valueType) {
    case PROTO_DATA_MEMBER_TYPE_INT:
        programStackPushInteger(program, value.integerValue);
        break;
    case PROTO_DATA_MEMBER_TYPE_STRING:
        programStackPushString(program, value.stringValue);
        break;
    case PROTO_DATA_MEMBER_TYPE_INVALID:
        scriptError("\nScript Error: op_proto_data: invalid data member %d for object type %d!", member, objType);
        programStackPushInteger(program, 0);
        break;
    }
}

// message_str
// 0x458E10 op_message_str
static void opGetMessageString(Program* program)
{
    // 0x518EFC
    static char errStr[] = "Error";

    int messageIndex = programStackPopInteger(program);
    int messageListIndex = programStackPopInteger(program);

    // The script's owner is taken as the speaker, so a voiced bark from the
    // same object replaces its previous one instead of stacking on it.
    Object* speaker = nullptr;
    Script* script;
    if (scriptGetScript(scriptGetSid(program), &script) != -1) {
        speaker = script->owner;
    }

    char* string;
    if (messageIndex >= 0) {
        string = _scr_get_msg_str_speech(messageListIndex, messageIndex, 1, speaker);
        if (string == nullptr) {
            debugPrint("\nError: No message file EXISTS!: index %d, line %d", messageListIndex, messageIndex);
            string = errStr;
        }
    } else {
        string = errStr;
    }

    programStackPushString(program, string);
}

// critter_inven_obj
// 0x458F00 op_critter_inven_obj
static void opCritterGetInventoryObject(Program* program)
{
    int type = programStackPopInteger(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    // ►► THE ACTIVE-HAND FILTER IS HOW "PUT YOUR WEAPON AWAY" WORKS AT ALL. Vanilla reports
    // the hand the player is NOT holding up as EMPTY, so switching to the empty hand (the
    // interface bar's swap, our `hand` verb / B key) is what satisfies an NCR guard, a New
    // Reno bouncer or a Vault City gate. The weapon never leaves the slot.
    //
    // Vanilla applies that filter to gDude alone, and both halves of that break on a
    // dedicated server:
    //
    //   * WHICH HAND. interfaceGetCurrentHand() is a stub pinned to HAND_LEFT there
    //     (server_stubs.cc), so RIGHT_HAND always read empty and LEFT_HAND always read the
    //     slot regardless of the swap. A gun parked in the left slot stayed visible to every
    //     guard script forever, and no amount of holstering cleared it.
    //
    //   * WHOSE HAND. gDude is the ANCHORED actor (ServerActorScope), so every other player
    //     fell to the else-branch and got no filter at all: both slots reported unconditionally,
    //     so a client could not comply by switching hands, only by emptying the slot or
    //     overwriting it with a non-weapon. Owner-reported: the NCR guards nagged the client
    //     and opened fire on a holstered gun, while the host walked past armed; equipping two
    //     non-weapons was the only thing that shut them up.
    //
    // A player actor is a dude, so it gets the dude's rule and the registry's answer.
    bool activeHandFiltered = critter == gDude
        || (serverDedicatedActive() && playerActorIs(critter));
    int activeHand = activeHandFiltered ? invenActiveHandFor(critter) : HAND_RIGHT;

    if (ProtoId(critter).objectType() == OBJ_TYPE_CRITTER) {
        if (type == kInvenSlotInvCount) {
            programStackPushInteger(program, critter->data.inventory.length);
            return;
        }

        switch (static_cast<InvenSlot>(type)) {
        case InvenSlot::Armor:
            programStackPushPointer(program, critterGetArmor(critter));
            break;
        case InvenSlot::RightHand:
            if (activeHandFiltered && activeHand == HAND_LEFT) {
                programStackPushPointer(program, nullptr);
            } else {
                programStackPushPointer(program, critterGetItem2(critter));
            }
            break;
        case InvenSlot::LeftHand:
            if (activeHandFiltered && activeHand != HAND_LEFT) {
                programStackPushPointer(program, nullptr);
            } else {
                programStackPushPointer(program, critterGetItem1(critter));
            }
            break;
        default:
            scriptError("script error: %s: Error in critter_inven_obj -- wrong type!", program->name);
            programStackPushInteger(program, 0);
            break;
        }

        // "The guard still thinks I am armed" is otherwise invisible: the script asks, gets
        // an answer, and draws. Print what a PLAYER's hands actually reported, and to whom.
        static const bool traceHands = getenv("F2_TRACE_HANDS") != nullptr; // read once, hot path
        if (traceHands
            && (type == static_cast<int>(InvenSlot::LeftHand) || type == static_cast<int>(InvenSlot::RightHand))
            && playerActorIs(critter)) {
            ProgramValue answer;
            Object* got = programStackPeekValue(program, 0, &answer) && answer.opcode == VALUE_TYPE_PTR
                ? static_cast<Object*>(answer.pointerValue)
                : nullptr;
            Object* raw = type == static_cast<int>(InvenSlot::LeftHand) ? critterGetItem1(critter) : critterGetItem2(critter);
            fprintf(stderr, "[hands] %s asked %s of net=%d slot=%d: active=%s filtered=%d slotHolds=%d answered=%d\n",
                program->name != nullptr ? program->name : "?",
                type == static_cast<int>(InvenSlot::LeftHand) ? "LEFT" : "RIGHT",
                critter->netId, playerActorSlotOf(critter),
                activeHand == HAND_LEFT ? "LEFT" : "RIGHT", activeHandFiltered ? 1 : 0,
                raw != nullptr ? raw->pid : -1, got != nullptr ? got->pid : -1);
        }
    } else {
        scriptPredefinedError(program, "critter_inven_obj", SCRIPT_ERROR_FOLLOWS);
        debugPrint("  Not a critter!");
        programStackPushInteger(program, 0);
    }
}

// obj_set_light_level
// 0x459088 op_obj_set_light_level
static void opSetObjectLightLevel(Program* program)
{
    int lightDistance = programStackPopInteger(program);
    int lightIntensity = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr) {
        scriptPredefinedError(program, "obj_set_light_level", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    Rect rect;
    if (lightIntensity != 0) {
        if (objectSetLight(object, lightDistance, (lightIntensity * 65536) / 100, &rect) == -1) {
            return;
        }
    } else {
        if (objectSetLight(object, lightDistance, 0, &rect) == -1) {
            return;
        }
    }
    presenter()->worldInvalidateRect(&rect, object->elevation);
}

// world_map
// 0x459170 op_world_map
static void opWorldmap(Program* program)
{
    scriptsRequestWorldMap();
}

// inven_cmds
// 0x459178 op_inven_cmds
static void _op_inven_cmds(Program* program)
{
    int index = programStackPopInteger(program);
    int cmd = programStackPopInteger(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    Object* item = nullptr;

    if (obj != nullptr) {
        switch (cmd) {
        case 13:
            item = inventoryItemByIndex(obj, index);
            break;
        }
    } else {
        scriptPredefinedError(program, "inven_cmds", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushPointer(program, item);
}

// float_msg
// 0x459280 op_float_msg
static void opFloatMessage(Program* program)
{
    int floatingMessageType = programStackPopInteger(program);
    ProgramValue stringValue = programStackPopValue(program);
    char* string = nullptr;
    if ((stringValue.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
        string = programGetString(program, stringValue.opcode, stringValue.integerValue);
    }
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    Color color = COLOR_LIGHT_YELLOW;
    Color backgroundColor = COLOR_BLACK;
    int font = 101;

    if (obj == nullptr) {
        scriptPredefinedError(program, "float_msg", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (string == nullptr || *string == '\0') {
        textObjectsRemoveByOwner(obj);
        presenter()->worldInvalidate();
        return;
    }

    // Nobody reads what is said on a floor nobody is on. With a party that is any player's
    // floor, not only that of the one who changed floors last; a client leaves out what is
    // said on another floor than its own.
    if (obj->elevation != gElevation && !(combatSpansFloors() && playerActorOnFloor(obj->elevation))) {
        return;
    }

    if (floatingMessageType == FLOATING_MESSAGE_TYPE_COLOR_SEQUENCE) {
        floatingMessageType = _last_color + 1;
        if (floatingMessageType >= FLOATING_MESSAGE_TYPE_COUNT) {
            floatingMessageType = FLOATING_MESSAGE_TYPE_BLACK;
        }
        _last_color = floatingMessageType;
    }

    switch (floatingMessageType) {
    case FLOATING_MESSAGE_TYPE_WARNING:
        color = COLOR_RED;
        backgroundColor = COLOR_BLACK;
        font = 103;
        tileSetCenter(gDude->tile, TILE_SET_CENTER_REFRESH_WINDOW);
        break;
    case FLOATING_MESSAGE_TYPE_NORMAL:
    case FLOATING_MESSAGE_TYPE_YELLOW:
        color = COLOR_LIGHT_YELLOW;
        break;
    case FLOATING_MESSAGE_TYPE_BLACK:
        color = COLOR_DARK_GREY_3;
        break;
    case FLOATING_MESSAGE_TYPE_PURPLE:
        color = COLOR_MAGENTA;
        break;
    case FLOATING_MESSAGE_TYPE_GREY:
        color = COLOR_DARK_GREY_2;
        break;
    case FLOATING_MESSAGE_TYPE_RED:
        color = COLOR_RED;
        break;
    case FLOATING_MESSAGE_TYPE_GREEN:
        color = COLOR_GREEN;
        break;
    case FLOATING_MESSAGE_TYPE_BLUE:
        color = COLOR_BLUE;
        break;
    case FLOATING_MESSAGE_TYPE_NEAR_WHITE:
        color = COLOR_LIGHT_GREY;
        break;
    case FLOATING_MESSAGE_TYPE_LIGHT_RED:
        color = COLOR_LIGHT_RED;
        break;
    case FLOATING_MESSAGE_TYPE_WHITE:
        color = COLOR_WHITE;
        break;
    case FLOATING_MESSAGE_TYPE_DARK_GREY:
        color = COLOR_DARK_GREY;
        break;
    case FLOATING_MESSAGE_TYPE_LIGHT_GREY:
        color = COLOR_GREY_2;
        break;
    }

    presenter()->floatText(obj, string, font, color, backgroundColor);
}

// metarule
// 0x4594A0 op_metarule
static void opMetarule(Program* program)
{
    ProgramValue param = programStackPopValue(program);
    int rule = programStackPopInteger(program);

    int result = 0;

    switch (rule) {
    case METARULE_SIGNAL_END_GAME:
        result = 0;
        if (serverDedicatedActive() || clientViewerActive()) {
            // Server survival (MP_PROPOSAL.md Ch 9.2-S3): any script can signal
            // the endgame, and quit=2 stops the serve loop for everyone. A
            // dedicated server outlives the story it is hosting — suppress+log.
            //
            // ►► AND THE SAME FOR A VIEWER, which was missed and is worse. A viewer
            // runs map scripts locally while loading the map for rendering, so a
            // script that signals the endgame on map entry quit the CLIENT: the
            // player saw the map for a fraction of a second and the window closed,
            // every single time they loaded, with no crash dump because it is a
            // clean exit. Reported on the Enclave oil rig after Horrigan was killed,
            // where the post-fight state makes the map's entry script signal it.
            //
            // A viewer is not the authority on whether the game is over. The server
            // decides, and says so with EVENT_ENDGAME; until then the viewer keeps
            // rendering whatever world it is given.
            debugPrint("%s: METARULE_SIGNAL_END_GAME from a script — endgame suppressed\n",
                serverDedicatedActive() ? "server" : "client-viewer");
        } else {
            _game_user_wants_to_quit = GAME_QUIT_REQUEST_MAIN_MENU;
        }
        break;
    case METARULE_FIRST_RUN:
        result = (gMapHeader.flags & MAP_HEADER_SAVED) == MAP_HEADER_NONE;
        break;
    case METARULE_ELEVATOR:
        scriptsRequestElevator(scriptGetSelf(program), param.integerValue);
        result = 0;
        break;
    case METARULE_PARTY_COUNT:
        result = _getPartyMemberCount() - serverCompanionsNotForSale(program);
        break;
    case METARULE_AREA_KNOWN:
        result = static_cast<int>(wmAreaVisitedState(static_cast<City>(param.integerValue)));
        break;
    case METARULE_WHO_ON_DRUGS:
        result = queueHasEvent(static_cast<Object*>(param.pointerValue), EVENT_TYPE_DRUG);
        break;
    case METARULE_MAP_KNOWN:
        result = wmMapIsKnown(static_cast<Map>(param.integerValue));
        break;
    case METARULE_IS_LOADGAME:
        result = _isLoadingGame();
        break;
    case METARULE_CAR_CURRENT_TOWN:
        result = wmCarCurrentArea();
        break;
    case METARULE_GIVE_CAR_TO_PARTY:
        result = wmCarGiveToParty();
        break;
    case METARULE_GIVE_CAR_GAS:
        result = wmCarFillGas(param.integerValue);
        break;
    case METARULE_SKILL_CHECK_TAG:
        if (!skillIsValid(param.integerValue)) {
            debugPrint("\n%s: metarule: SKILL_CHECK_TAG invalid skill %d", program->name, param.integerValue);
        }
        result = skillIsTagged(static_cast<Skill>(param.integerValue), scriptContextDude(program));
        break;
    case METARULE_DROP_ALL_INVEN:
        if (1) {
            Object* object = static_cast<Object*>(param.pointerValue);
            result = itemDropAll(object, object->tile);
            if (gDude == object) {
                presenter()->hudItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
                presenter()->hudArmorClass(false);
            }
        }
        break;
    case METARULE_INVEN_UNWIELD_WHO:
        if (1) {
            Object* object = static_cast<Object*>(param.pointerValue);

            Hand hand = static_cast<Hand>(invenActiveHandFor(object));

            result = inventoryUnequipFunc(object, hand, 0);

            if (object == gDude) {
                bool animated = !gameUiIsDisabled();
                presenter()->hudItems(animated, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
            } else {
                Object* item = critterGetItem1(object);
                if (itemGetType(item) == ITEM_TYPE_WEAPON) {
                    item->flags &= ~OBJECT_IN_LEFT_HAND;
                }
            }
        }
        break;
    case METARULE_GET_WORLDMAP_XPOS:
        wmGetPartyWorldPos(&result, nullptr);
        break;
    case METARULE_GET_WORLDMAP_YPOS:
        wmGetPartyWorldPos(nullptr, &result);
        break;
    case METARULE_CURRENT_TOWN:
        City city;
        if (wmGetPartyCurArea(&city) == -1) {
            debugPrint("\nIntextra: Error: metarule: current_town");
        } else {
            result = city;
        }
        break;
    case METARULE_LANGUAGE_FILTER:
        result = static_cast<int>(settings.preferences.language_filter);
        break;
    case METARULE_VIOLENCE_FILTER:
        result = settings.preferences.violence_level;
        break;
    case METARULE_WEAPON_DAMAGE_TYPE:
        if (1) {
            Object* object = static_cast<Object*>(param.pointerValue);
            if (ProtoId(object).objectType() == OBJ_TYPE_ITEM) {
                if (itemGetType(object) == ITEM_TYPE_WEAPON) {
                    result = weaponGetDamageType(nullptr, object);
                    break;
                }
            } else {
                if (FrmId(object) == MiscFrameId::RocketExplosion) {
                    result = DAMAGE_TYPE_EXPLOSION;
                    break;
                }
            }

            scriptPredefinedError(program, "metarule:w_damage_type", SCRIPT_ERROR_FOLLOWS);
            debugPrint("Not a weapon!");
        }
        break;
    case METARULE_CRITTER_BARTERS:
        if (1) {
            Object* object = static_cast<Object*>(param.pointerValue);
            const ProtoId protoId = object;
            if (protoId.objectType() == OBJ_TYPE_CRITTER) {
                Proto* proto;
                protoGetProto(protoId, &proto);
                if ((proto->critter.data.flags & CRITTER_BARTER) != CRITTER_NONE) {
                    result = 1;
                }
            }
        }
        break;
    case METARULE_CRITTER_KILL_TYPE:
        result = critterGetKillType(static_cast<Object*>(param.pointerValue));
        break;
    case METARULE_SET_CAR_CARRY_AMOUNT:
        if (1) {
            Proto* proto;
            if (protoGetProto(ItemProtoTypeId::CarTrunk, &proto) != -1) {
                proto->item.data.container.maxSize = param.integerValue;
                result = 1;
            }
        }
        break;
    case METARULE_GET_CAR_CARRY_AMOUNT:
        if (1) {
            Proto* proto;
            if (protoGetProto(ItemProtoTypeId::CarTrunk, &proto) != -1) {
                result = proto->item.data.container.maxSize;
            }
        }
        break;
    }

    programStackPushInteger(program, result);
}

// anim
// 0x4598BC op_anim
static void opAnim(Program* program)
{
    ProgramValue frameValue = programStackPopValue(program);
    // Cannot use programStackPopEnum<AnimmationType> here as it would not handle the script anim values 1000 and 1010
    int animOrInt = programStackPopInteger(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    // CE: There is a bug in the `animate_rotation` macro in the user-space
    // scripts - instead of passing direction, it passes object. The direction
    // argument is thrown away by preprocessor. Original code ignores this bug
    // since there is no distinction between integers and pointers. In addition
    // there is a guard in the code path below which simply ignores any value
    // greater than 6 (so rotation does not change when pointer is passed).
    int frame;
    if (frameValue.opcode == VALUE_TYPE_INT) {
        frame = frameValue.integerValue;
    } else if (animOrInt == 1000 && frameValue.opcode == VALUE_TYPE_PTR) {
        // Force code path below to skip setting rotation.
        frame = ROTATION_COUNT;
    } else {
        programFatalError("script error: %s: invalid arg 2 to anim", program->name);
    }

    if (obj == nullptr) {
        scriptPredefinedError(program, "anim", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (animationTypeIsValid(animOrInt)) {
        AnimationType anim = static_cast<AnimationType>(animOrInt);
        CritterCombatData* combatData = nullptr;
        if (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER) {
            combatData = &(obj->data.critter.combat);
        }

        anim = _correctDeath(obj, anim, true);

        reg_anim_begin(ANIMATION_REQUEST_UNRESERVED);

        // TODO: Not sure about the purpose, why it handles knock down flag?
        if (frame == 0) { // ANIMATE_FORWARD
            animationRegisterAnimate(obj, anim, 0);
            if (anim >= ANIM_FALL_BACK && anim <= ANIM_FALL_FRONT_BLOOD) {
                const FrmId frmId = FrmId(obj, static_cast<AnimationType>(anim + 28));
                animationRegisterSetFrmId(obj, frmId, -1);
            } else if (anim >= ANIM_FALL_BACK_SF && anim <= ANIM_FALL_FRONT_BLOOD_SF) {
                // Lying still is a pose: played out, it leaves its art on the critter. The
                // server plays nothing, so it is set as well (the shut down robots of the
                // Glow in Fallout Et Tu stood up for whoever joined later).
                animationRegisterSetFrmId(obj, FrmId(obj, anim), -1);
            }

            if (combatData != nullptr) {
                combatData->results &= ~DAM_KNOCKED_DOWN;
            }
        } else { // ANIMATE_REVERSE == 1
            FrmId frmId = FrmId(obj, anim);
            animationRegisterAnimateReversed(obj, anim, 0);

            if (anim == ANIM_PRONE_TO_STANDING) {
                frmId = FrmId(obj, ANIM_FALL_FRONT_SF);
            } else if (anim == ANIM_BACK_TO_STANDING) {
                frmId = FrmId(obj, ANIM_FALL_BACK_SF);
            }

            if (combatData != nullptr) {
                combatData->results |= DAM_KNOCKED_DOWN;
            }

            animationRegisterSetFrmId(obj, frmId, -1);
        }

        reg_anim_end();

        // ►► AND IT IS SHOWN (GitHub issue 40, bugs/074). The bracket above is the state:
        // on the server the animation in it is nothing and the art it sets is applied at
        // once. The same ops, registered once more into a record section, are what a
        // viewer plays through its own engine, ending in the art the server now holds
        // (obj->fid). A Den orphan raising its hands at a pocket is this opcode.
        //
        // One at a time: a second anim() on a critter whose last one is still being
        // shown is not sent (scriptAnimStillShown, GitHub issue 55).
        if (scriptAnimStillShown(obj)) {
            if (getenv("F2_TRACE_EVENTS") != nullptr) {
                fprintf(stderr, "[gesture] net=%d pid=0x%X: anim %d not sent, its last one is still being shown\n",
                    obj->netId, obj->pid, anim);
            }
        } else if (scriptGestureRecordBegin(obj)) {
            reg_anim_begin(ANIMATION_REQUEST_UNRESERVED);
            if (frame == 0) {
                animationRegisterAnimate(obj, anim, 0);
                if (anim >= ANIM_FALL_BACK && anim <= ANIM_FALL_FRONT_BLOOD) {
                    animationRegisterSetFrmId(obj, FrmId(obj), -1);
                }
            } else {
                animationRegisterAnimateReversed(obj, anim, 0);
                animationRegisterSetFrmId(obj, FrmId(obj), -1);
            }
            reg_anim_end();
            scriptGestureRecordShip(true, obj);
            scriptAnimNoteShown(obj, presRecordCostMs());
        }
    } else if (animOrInt == 1000) {
        if (frame < ROTATION_COUNT) {
            Rect rect;
            objectSetRotation(obj, static_cast<Rotation>(frame), &rect);
            presenter()->worldInvalidateRect(&rect, gElevation);
        }
    } else if (animOrInt == 1010) {
        Rect rect;
        objectSetFrame(obj, frame, &rect);
        presenter()->worldInvalidateRect(&rect, gElevation);
    } else {
        scriptError("\nScript Error: %s: op_anim: anim out of range %d", program->name, animOrInt);
    }
}

// obj_carrying_pid_obj
// 0x459B5C op_obj_carrying_pid_obj
static void opObjectCarryingObjectByPid(Program* program)
{
    const ProtoId protoId = programStackPopProtoId(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    Object* result = nullptr;
    if (object != nullptr) {
        result = objectGetCarriedObjectByProtoId(serverPartyCarrier(program, object, protoId), protoId);
    } else {
        scriptPredefinedError(program, "obj_carrying_pid_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushPointer(program, result);
}

// ►► THE POSE A SCRIPT'S OWN SEQUENCE ENDS ON (GitHub issue 42, bugs/072).
//
// A script lays a critter down with reg_anim_func(begin), reg_anim_animate(hit),
// reg_anim_animate(fall_back), reg_anim_animate(fall_back_sf), reg_anim_func(end): Bess
// the brahmin with her broken leg, in Modoc, on every map entry. In the real engine the
// critter is left in the art of the last animation that played, and the end of a
// sequence stands a critter back up only if that art is not a lying one
// (_anim_set_end, critterIsProne). On the dedicated server an animation is nothing
// (server_anim.cc applies no art for one), so the sequence left no trace: Bess stood
// on her broken leg for everyone, and stayed up after being pushed over.
//
// So the server settles the pose itself when the script closes its sequence, with the
// LAST animation it played on each critter (scriptSettleCritterArt): lying after a fall
// or a lying single frame, standing after anything else (back_to_standing). Scripts
// only (the engine's own sequences keep the server's rules), out of combat only (scripts
// cannot register animations in a fight).
static std::vector<std::pair<Object*, int>> gScriptSequenceLastAnim;

// The same sequence, kept whole, for showing it (GitHub issue 40): every animation the
// script registered, in order. `mixed` is set by anything else it registers (a walk, an
// endless animation), and such a sequence is not shown: the walk is the server's own
// stepped one, and a gesture replayed beside it would run at the wrong moment.
struct ScriptSequenceAnim {
    Object* object;
    int anim;
    int delay;
    bool reversed;
};
static std::vector<ScriptSequenceAnim> gScriptSequenceAnims;
static bool gScriptSequenceMixed = false;
static int gScriptSequenceOptions = 0;

static void scriptSequenceShow()
{
    if (gScriptSequenceMixed || gScriptSequenceAnims.empty()) {
        return;
    }
    for (const ScriptSequenceAnim& entry : gScriptSequenceAnims) {
        if (objectTypeFromPid(entry.object->pid) != OBJ_TYPE_CRITTER || entry.object->netId <= 0) {
            return;
        }
    }
    Object* actor = gScriptSequenceAnims.front().object;
    if (!scriptGestureRecordBegin(actor)) {
        return;
    }
    // Registered a second time, into the open section: on the server that records each
    // one and does nothing else.
    reg_anim_begin(static_cast<AnimationRequestOptions>(gScriptSequenceOptions));
    for (const ScriptSequenceAnim& entry : gScriptSequenceAnims) {
        if (entry.reversed) {
            animationRegisterAnimateReversed(entry.object, static_cast<AnimationType>(entry.anim), entry.delay);
        } else {
            animationRegisterAnimate(entry.object, static_cast<AnimationType>(entry.anim), entry.delay);
        }
    }
    reg_anim_end();
    scriptGestureRecordShip(true, actor);
}

static void scriptSequenceNoteAnim(Object* object, int anim, int delay = 0, bool reversed = false)
{
    if (!serverDedicatedActive() || object == nullptr) {
        return;
    }
    gScriptSequenceAnims.push_back(ScriptSequenceAnim { object, anim, delay, reversed });
    if (reversed) {
        // Played backwards a fall is a getting up: for the pose it counts as standing.
        anim = ANIM_STAND;
    }
    for (auto& entry : gScriptSequenceLastAnim) {
        if (entry.first == object) {
            entry.second = anim;
            return;
        }
    }
    gScriptSequenceLastAnim.push_back({ object, anim });
}

static void scriptSequenceSettlePoses()
{
    for (const auto& entry : gScriptSequenceLastAnim) {
        scriptSettleCritterArt(entry.first, entry.second);
    }
    gScriptSequenceLastAnim.clear();
    // Shown after the pose is settled: a viewer's own replay of the sequence ends in the
    // same art, by the engine's own rule, whichever of the two reaches it first.
    scriptSequenceShow();
    gScriptSequenceAnims.clear();
    gScriptSequenceMixed = false;
}

// reg_anim_func
// 0x459C20 op_reg_anim_func
static void opRegAnimFunc(Program* program)
{
    ProgramValue param = programStackPopValue(program);
    int cmd = programStackPopInteger(program);

    if (!animationCheckCombatMode()) {
        switch (cmd) {
        case OP_REG_ANIM_FUNC_BEGIN:
            gScriptSequenceLastAnim.clear();
            gScriptSequenceAnims.clear();
            gScriptSequenceMixed = false;
            gScriptSequenceOptions = param.integerValue;
            reg_anim_begin(static_cast<AnimationRequestOptions>(param.integerValue));
            break;
        case OP_REG_ANIM_FUNC_CLEAR:
            reg_anim_clear(static_cast<Object*>(param.pointerValue));
            break;
        case OP_REG_ANIM_FUNC_END:
            reg_anim_end();
            scriptSequenceSettlePoses();
            break;
        }
    }
}

// reg_anim_animate
// 0x459CD4 op_reg_anim_animate
static void opRegAnimAnimate(Program* program)
{
    int delay = programStackPopInteger(program);
    AnimationType anim = programStackPopEnum<AnimationType>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (!animationCheckCombatMode()) {
        if (anim != ANIM_FALL_BACK || ProtoId(object) != CritterProtoTypeId::GunGuardFemale || (settings.preferences.violence_level >= 2)) {
            if (object != nullptr) {
                animationRegisterAnimate(object, anim, delay);
                scriptSequenceNoteAnim(object, anim, delay);
            } else {
                scriptPredefinedError(program, "reg_anim_animate", SCRIPT_ERROR_OBJECT_IS_NULL);
            }
        }
    }
}

// reg_anim_animate_reverse
// 0x459DC4 op_reg_anim_animate_reverse
static void opRegAnimAnimateReverse(Program* program)
{
    int delay = programStackPopInteger(program);
    AnimationType anim = programStackPopEnum<AnimationType>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (!animationCheckCombatMode()) {
        if (object != nullptr) {
            animationRegisterAnimateReversed(object, anim, delay);
            scriptSequenceNoteAnim(object, anim, delay, true);
        } else {
            scriptPredefinedError(program, "reg_anim_animate_reverse", SCRIPT_ERROR_OBJECT_IS_NULL);
        }
    }
}

// reg_anim_obj_move_to_obj
// 0x459E74 op_reg_anim_obj_move_to_obj
static void opRegAnimObjectMoveToObject(Program* program)
{
    int delay = programStackPopInteger(program);
    Object* dest = static_cast<Object*>(programStackPopPointer(program));
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (!animationCheckCombatMode()) {
        if (object != nullptr) {
            animationRegisterMoveToObject(object, dest, -1, delay);
            gScriptSequenceMixed = true;
        } else {
            scriptPredefinedError(program, "reg_anim_obj_move_to_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        }
    }
}

// reg_anim_obj_run_to_obj
// 0x459F28 op_reg_anim_obj_run_to_obj
static void opRegAnimObjectRunToObject(Program* program)
{
    int delay = programStackPopInteger(program);
    Object* dest = static_cast<Object*>(programStackPopPointer(program));
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (!animationCheckCombatMode()) {
        if (object != nullptr) {
            animationRegisterRunToObject(object, dest, -1, delay);
            gScriptSequenceMixed = true;
        } else {
            scriptPredefinedError(program, "reg_anim_obj_run_to_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        }
    }
}

// reg_anim_obj_move_to_tile
// 0x459FDC op_reg_anim_obj_move_to_tile
static void opRegAnimObjectMoveToTile(Program* program)
{
    int delay = programStackPopInteger(program);
    int tile = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (!animationCheckCombatMode()) {
        if (object != nullptr) {
            animationRegisterMoveToTile(object, tile, object->elevation, -1, delay);
            gScriptSequenceMixed = true;
        } else {
            scriptPredefinedError(program, "reg_anim_obj_move_to_tile", SCRIPT_ERROR_OBJECT_IS_NULL);
        }
    }
}

// reg_anim_obj_run_to_tile
// 0x45A094 op_reg_anim_obj_run_to_tile
static void opRegAnimObjectRunToTile(Program* program)
{
    int delay = programStackPopInteger(program);
    int tile = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (!animationCheckCombatMode()) {
        if (object != nullptr) {
            animationRegisterRunToTile(object, tile, object->elevation, -1, delay);
            gScriptSequenceMixed = true;
        } else {
            scriptPredefinedError(program, "reg_anim_obj_run_to_tile", SCRIPT_ERROR_OBJECT_IS_NULL);
        }
    }
}

// play_gmovie
// 0x45A14C op_play_gmovie
static void opPlayGameMovie(Program* program)
{
    // 0x453F9C
    static const GameMovieFlags flags[MOVIE_COUNT] = {
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
        GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic,
    };

    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    GameMovie movie = programStackPopEnum<GameMovie>(program);

    // The rig has blown and the party is dead: the map's script asks again until the reload.
    if (movie == MOVIE_DERRICK && serverDedicatedActive() && !playerActorAnyAlive()) {
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        return;
    }

    GameMovieFlags movieFlags = GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic;
    if (gameMovieIsValid(movie)) {
        movieFlags = flags[movie];
    }

    // CE: Disable map updates. Needed to stop animation of objects (dude in
    // particular) when playing movies (the problem can be seen as visual
    // artifacts when playing endgame oilrig explosion).
    bool isoWasDisabled = isoDisable();

    gameDialogDisable();

    if (gameMoviePlay(movie, movieFlags) == -1) {
        debugPrint("\nError playing movie %d!", movie);
    }

    gameDialogEnable();

    if (isoWasDisabled) {
        isoEnable();
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// add_mult_objs_to_inven
// 0x45A200 op_add_mult_objs_to_inven
static void opAddMultipleObjectsToInventory(Program* program)
{
    int quantity = programStackPopInteger(program);
    Object* item = static_cast<Object*>(programStackPopPointer(program));
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object == nullptr || item == nullptr) {
        return;
    }

    if (quantity < 0) {
        quantity = 1;
    }

    if (itemAdd(object, item, quantity) == 0) {
        Rect rect;
        _obj_disconnect(item, &rect);
        presenter()->worldInvalidateRect(&rect, item->elevation);
    }
}

// rm_mult_objs_from_inven
// 0x45A2D4 op_rm_mult_objs_from_inven
static void opRemoveMultipleObjectsFromInventory(Program* program)
{
    int quantityToRemove = programStackPopInteger(program);
    Object* item = static_cast<Object*>(programStackPopPointer(program));
    Object* owner = static_cast<Object*>(programStackPopPointer(program));

    if (owner == nullptr || item == nullptr) {
        scriptPredefinedError(program, "rm_mult_objs_from_inven", SCRIPT_ERROR_OBJECT_IS_NULL);
        programStackPushInteger(program, 0);
        return;
    }

    bool itemWasEquipped = (item->flags & OBJECT_EQUIPPED) != OBJECT_NONE;

    int quantity = itemGetQuantity(owner, item);
    if (quantity > quantityToRemove) {
        quantity = quantityToRemove;
    }

    if (quantity != 0) {
        if (itemRemoveWithReason(owner, item, quantity, RemoveInventoryObjectHookReason::ItemRemovedMulti) == 0) {
            Rect updatedRect;
            _obj_connect(item, 1, ELEVATION_FIRST, &updatedRect);
            if (itemWasEquipped) {
                if (owner == gDude) {
                    bool animated = !gameUiIsDisabled();
                    presenter()->hudItems(animated, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
                }
            }
        }
    }

    programStackPushInteger(program, quantity);
}

// get_month
// 0x45A40C op_get_month
static void opGetMonth(Program* program)
{
    int month;
    gameTimeGetDate(&month, nullptr, nullptr);

    programStackPushInteger(program, month);
}

// get_day
// 0x45A43C op_get_day
static void opGetDay(Program* program)
{
    int day;
    gameTimeGetDate(nullptr, &day, nullptr);

    programStackPushInteger(program, day);
}

// explosion
// 0x45A46C op_explosion
static void opExplosion(Program* program)
{
    int maxDamage = programStackPopInteger(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int tile = programStackPopInteger(program);

    if (tile == -1) {
        debugPrint("\nError: explosion: bad tile_num!");
        return;
    }

    int minDamage = 1;
    if (maxDamage == 0) {
        minDamage = 0;
    }

    scriptsRequestExplosion(tile, elevation, minDamage, maxDamage);
}

// days_since_visited
// 0x45A528 op_days_since_visited
static void opGetDaysSinceLastVisit(Program* program)
{
    int days;

    if (gMapHeader.lastVisitTime != 0) {
        days = (gameTimeGetTime() - gMapHeader.lastVisitTime) / GAME_TIME_TICKS_PER_DAY;
    } else {
        days = -1;
    }

    programStackPushInteger(program, days);
}

// gsay_start
// 0x45A56C op_gsay_start
static void _op_gsay_start(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    if (_gdialogStart() != 0) {
        program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
        programFatalError("Error starting dialog.");
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// gsay_end
// 0x45A5B0 op_gsay_end
static void _op_gsay_end(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;
    _gdialogGo();
    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// gsay_reply
// 0x45A5D4 op_gsay_reply
static void _op_gsay_reply(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    ProgramValue msg = programStackPopValue(program);
    int messageListId = programStackPopInteger(program);

    if ((msg.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
        char* string = programGetString(program, msg.opcode, msg.integerValue);
        gameDialogSetTextReply(program, messageListId, string);
    } else if (msg.opcode == VALUE_TYPE_INT) {
        gameDialogSetMessageReply(program, messageListId, msg.integerValue);
    } else {
        programFatalError("script error: %s: invalid arg %d to gsay_reply", program->name, 0);
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// gsay_option
// 0x45A6C4 op_gsay_option
static void _op_gsay_option(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    int reaction = programStackPopInteger(program);
    ProgramValue proc = programStackPopValue(program);
    ProgramValue msg = programStackPopValue(program);
    int messageListId = programStackPopInteger(program);

    if ((proc.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
        char* procName = programGetString(program, proc.opcode, proc.integerValue);
        if ((msg.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
            const char* string = programGetString(program, msg.opcode, msg.integerValue);
            gameDialogAddTextOptionWithProcIdentifier(messageListId, string, procName, reaction);
        } else if (msg.opcode == VALUE_TYPE_INT) {
            gameDialogAddMessageOptionWithProcIdentifier(messageListId, msg.integerValue, procName, reaction);
        } else {
            programFatalError("script error: %s: invalid arg %d to gsay_option", program->name, 1);
        }
    } else if ((proc.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_INT) {
        if ((msg.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
            const char* string = programGetString(program, msg.opcode, msg.integerValue);
            gameDialogAddTextOptionWithProc(messageListId, string, proc.integerValue, reaction);
        } else if (msg.opcode == VALUE_TYPE_INT) {
            gameDialogAddMessageOptionWithProc(messageListId, msg.integerValue, proc.integerValue, reaction);
        } else {
            programFatalError("script error: %s: invalid arg %d to gsay_option", program->name, 1);
        }
    } else {
        programFatalError("Invalid arg 3 to sayOption");
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// gsay_message
// 0x45A8AC op_gsay_message
static void _op_gsay_message(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    int reaction = programStackPopInteger(program);
    ProgramValue msg = programStackPopValue(program);
    int messageListId = programStackPopInteger(program);

    if ((msg.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
        char* string = programGetString(program, msg.opcode, msg.integerValue);
        gameDialogSetTextReply(program, messageListId, string);
    } else if (msg.opcode == VALUE_TYPE_INT) {
        gameDialogSetMessageReply(program, messageListId, msg.integerValue);
    } else {
        programFatalError("script error: %s: invalid arg %d to gsay_message", program->name, 1);
    }

    gameDialogAddMessageOptionWithProcIdentifier(-2, -2, nullptr, 50);
    _gdialogSayMessage();

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// giq_option
// 0x45A9B4 op_giq_option
static void _op_giq_option(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    int reaction = programStackPopInteger(program);
    ProgramValue proc = programStackPopValue(program);
    ProgramValue msg = programStackPopValue(program);
    int messageListId = programStackPopInteger(program);
    int iq = programStackPopInteger(program);

    int intelligence = critterGetStat(gDude, STAT_INTELLIGENCE);
    intelligence += perkGetRank(gDude, PERK_SMOOTH_TALKER);

    if (iq < 0) {
        if (-intelligence < iq) {
            program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
            return;
        }
    } else {
        if (intelligence < iq) {
            program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
            return;
        }
    }

    if ((proc.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
        char* procName = programGetString(program, proc.opcode, proc.integerValue);
        if ((msg.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
            char* string = programGetString(program, msg.opcode, msg.integerValue);
            gameDialogAddTextOptionWithProcIdentifier(messageListId, string, procName, reaction);
        } else if (msg.opcode == VALUE_TYPE_INT) {
            gameDialogAddMessageOptionWithProcIdentifier(messageListId, msg.integerValue, procName, reaction);
        } else {
            programFatalError("script error: %s: invalid arg %d to giq_option", program->name, 1);
        }
    } else if (proc.opcode == VALUE_TYPE_INT) {
        if ((msg.opcode & VALUE_TYPE_MASK) == VALUE_TYPE_STRING) {
            char* string = programGetString(program, msg.opcode, msg.integerValue);
            gameDialogAddTextOptionWithProc(messageListId, string, proc.integerValue, reaction);
        } else if (msg.opcode == VALUE_TYPE_INT) {
            gameDialogAddMessageOptionWithProc(messageListId, msg.integerValue, proc.integerValue, reaction);
        } else {
            programFatalError("script error: %s: invalid arg %d to giq_option", program->name, 1);
        }
    } else {
        programFatalError("script error: %s: invalid arg %d to giq_option", program->name, 3);
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// poison
// 0x45AB90 op_poison
static void opPoison(Program* program)
{
    int amount = programStackPopInteger(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    if (obj == nullptr) {
        scriptPredefinedError(program, "poison", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (critterAdjustPoison(obj, amount) != 0) {
        debugPrint("\nScript Error: poison: adjust failed!");
    }
}

// get_poison
// 0x45AC44 op_get_poison
static void opGetPoison(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    int poison = 0;
    if (obj != nullptr) {
        if (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER) {
            poison = critterGetPoison(obj);
        } else {
            debugPrint("\nScript Error: get_poison: who is not a critter!");
        }
    } else {
        scriptPredefinedError(program, "get_poison", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, poison);
}

// party_add
// 0x45ACF4 op_party_add
static void opPartyAdd(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    if (object == nullptr) {
        scriptPredefinedError(program, "party_add", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    // The companion's owner is the player the script means. partyMemberAdd reads gDude, which
    // in a critter's own proc is the first player (player 2 married Miria, she joined player 1).
    Object* owner = serverActorContext() == nullptr ? serverCompanionOwner(program, object) : nullptr;
    ServerActorScope scope(owner != nullptr ? owner : scriptContextDude(program));
    partyMemberAdd(object);
}

// party_remove
// 0x45AD68 op_party_remove
static void opPartyRemove(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));
    if (object == nullptr) {
        scriptPredefinedError(program, "party_remove", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    // Whose it was, in case it puts itself back.
    int owner = partyMemberOwnerSlot(object);
    if (owner >= 0) {
        serverCompanionNoteOwner(object, playerActorAt(owner));
    }

    partyMemberRemove(object);
}

// reg_anim_animate_forever
// 0x45ADDC op_reg_anim_animate_forever
static void opRegAnimAnimateForever(Program* program)
{
    AnimationType anim = programStackPopEnum<AnimationType>(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    if (!animationCheckCombatMode()) {
        if (obj != nullptr) {
            animationRegisterAnimateForever(obj, anim, -1);
            gScriptSequenceMixed = true;
        } else {
            scriptPredefinedError(program, "reg_anim_animate_forever", SCRIPT_ERROR_OBJECT_IS_NULL);
        }
    }
}

// critter_injure
// 0x45AE8C op_critter_injure
static void opCritterInjure(Program* program)
{
    Dam flags = static_cast<Dam>(programStackPopInteger(program));
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    if (critter == nullptr) {
        scriptPredefinedError(program, "critter_injure", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    bool reverse = (flags & DAM_PERFORM_REVERSE) != DAM_NONE;

    flags &= DAM_CRIP;

    if (reverse) {
        critter->data.critter.combat.results &= ~flags;
    } else {
        critter->data.critter.combat.results |= flags;
    }

    if (critter == gDude) {
        if ((flags & DAM_CRIP_ARM_ANY) != DAM_NONE) {
            InterfaceItemAction leftItemAction;
            InterfaceItemAction rightItemAction;
            interfaceGetItemActions(&leftItemAction, &rightItemAction);
            presenter()->hudItems(true, leftItemAction, rightItemAction);
        }
    }
}

// combat_is_initialized
// 0x45AF7C op_combat_is_initialized
static void opCombatIsInitialized(Program* program)
{
    programStackPushInteger(program, isInCombat() ? 1 : 0);
}

// gdialog_barter
// 0x45AFA0 op_gdialog_barter
static void _op_gdialog_barter(Program* program)
{
    int modifier = programStackPopInteger(program);

    if (gameDialogBarter(modifier) == -1) {
        debugPrint("\nScript Error: gdialog_barter: failed");
    }
}

// difficulty_level
// 0x45B010 op_difficulty_level
static void opGetGameDifficulty(Program* program)
{
    programStackPushInteger(program, settings.preferences.game_difficulty);
}

// running_burning_guy
// 0x45B05C op_running_burning_guy
static void opGetRunningBurningGuy(Program* program)
{
    programStackPushInteger(program, static_cast<int>(settings.preferences.running_burning_guy));
}

// inven_unwield
static void _op_inven_unwield(Program* program)
{
    Object* obj;
    Hand hand;

    obj = scriptGetSelf(program);

    // The hand a script puts away is the one the critter is HOLDING UP. Same answer
    // as everywhere else (invenActiveHandFor).
    hand = static_cast<Hand>(invenActiveHandFor(obj));

    inventoryUnequip(obj, hand);
}

// obj_is_locked
// 0x45B0D8 op_obj_is_locked
static void opObjectIsLocked(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    bool locked = false;
    if (object != nullptr) {
        locked = objectIsLocked(object);
    } else {
        scriptPredefinedError(program, "obj_is_locked", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, locked ? 1 : 0);
}

// obj_lock
// 0x45B16C op_obj_lock
static void opObjectLock(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object != nullptr) {
        objectLock(object);
    } else {
        scriptPredefinedError(program, "obj_lock", SCRIPT_ERROR_OBJECT_IS_NULL);
    }
}

// obj_unlock
// 0x45B1E0 op_obj_unlock
static void opObjectUnlock(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object != nullptr) {
        objectUnlock(object);
    } else {
        scriptPredefinedError(program, "obj_unlock", SCRIPT_ERROR_OBJECT_IS_NULL);
    }
}

// obj_is_open
// 0x45B254 op_obj_is_open
static void opObjectIsOpen(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    bool isOpen = false;
    if (object != nullptr) {
        isOpen = objectIsOpen(object);
    } else {
        scriptPredefinedError(program, "obj_is_open", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, isOpen ? 1 : 0);
}

// obj_open
// 0x45B2E8 op_obj_open
static void opObjectOpen(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object != nullptr) {
        objectOpen(object);
    } else {
        scriptPredefinedError(program, "obj_open", SCRIPT_ERROR_OBJECT_IS_NULL);
    }
}

// obj_close
// 0x45B35C op_obj_close
static void opObjectClose(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object != nullptr) {
        objectClose(object);
    } else {
        scriptPredefinedError(program, "obj_close", SCRIPT_ERROR_OBJECT_IS_NULL);
    }
}

// game_ui_disable
// 0x45B3D0 op_game_ui_disable
static void opGameUiDisable(Program* program)
{
    // The cutscene lock belongs to the player the script is acting on, matching the
    // gfade_out/gfade_in pair right below — a script issues them together and they
    // must aim at the same person.
    //
    // Through serverUiLockSet, NOT straight to the presenter: the engine takes and
    // releases this same lock (actionExplode's tail is what frees the player after a
    // mine, since CIMine never calls game_ui_enable itself), so both halves have to
    // share one flag or the release never reaches the viewer (bugs/016).
    Object* actor = scriptContextDude(program);
    if (serverLoopActive()) {
        serverUiLockSet(true, actor != nullptr ? actor->netId : 0);
    } else {
        gameUiDisable(0); // vanilla: one local flag, exactly as before
    }
}

// game_ui_enable
// 0x45B3D8 op_game_ui_enable
static void opGameUiEnable(Program* program)
{
    // The release frees whoever the lock was TAKEN for, which is not always the player
    // this script resolves to now — see server_loop.h. Passing an actor here would
    // re-derive it and get the deferred cases wrong.
    (void)program;
    if (serverLoopActive()) {
        serverUiLockSet(false, 0);
    } else {
        gameUiEnable(); // vanilla
    }
}

// game_ui_is_disabled
// 0x45B3E0 op_game_ui_is_disabled
static void opGameUiIsDisabled(Program* program)
{
    programStackPushInteger(program, gameUiIsDisabled() ? 1 : 0);
}

// Player slots a script has faded out and not yet back in. A pair often runs in two different
// procs or scripts (a wedding), which do not agree on who "the player" is.
static unsigned int gScriptFadedSlots = 0;

// gfade_out
// 0x45B404 op_gfade_out
static void opGameFadeOut(Program* program)
{
    int data = programStackPopInteger(program);

    if (data != 0) {
        // The fade belongs to the player the script is acting on — grave digging is the
        // canonical case. Broadcasting it would black out the whole party for one
        // person's shovel work.
        Object* actor = scriptContextDude(program);
        if (actor != nullptr && playerActorIs(actor)) {
            gScriptFadedSlots |= 1u << playerActorSlotOf(actor);
        }
        presenter()->screenFadeOut(actor != nullptr ? actor->netId : 0);
    } else {
        scriptPredefinedError(program, "gfade_out", SCRIPT_ERROR_OBJECT_IS_NULL);
    }
}

// gfade_in
// 0x45B47C op_gfade_in
static void opGameFadeIn(Program* program)
{
    int data = programStackPopInteger(program);

    if (data != 0) {
        Object* actor = scriptContextDude(program);
        int slot = actor != nullptr && playerActorIs(actor) ? playerActorSlotOf(actor) : -1;
        unsigned int faded = gScriptFadedSlots;
        // The one acted on if they are in the dark, else whoever is.
        if (slot >= 0 && (faded & (1u << slot)) != 0) {
            faded = 1u << slot;
        }
        gScriptFadedSlots &= ~faded;
        if (faded == 0) {
            presenter()->screenFadeIn(actor != nullptr ? actor->netId : 0);
        }
        for (int other = 0; other < playerActorCount(); other++) {
            if ((faded & (1u << other)) != 0 && playerActorAt(other) != nullptr) {
                presenter()->screenFadeIn(playerActorAt(other)->netId);
            }
        }
    } else {
        scriptPredefinedError(program, "gfade_in", SCRIPT_ERROR_OBJECT_IS_NULL);
    }
}

// item_caps_total
// 0x45B4F4 op_item_caps_total
static void opItemCapsTotal(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    int amount = 0;
    if (object != nullptr) {
        amount = itemGetTotalCaps(object);
    } else {
        scriptPredefinedError(program, "item_caps_total", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, amount);
}

// item_caps_adjust
// 0x45B588 op_item_caps_adjust
static void opItemCapsAdjust(Program* program)
{
    int amount = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    int rc = -1;

    if (object != nullptr) {
        rc = itemCapsAdjust(object, amount);
    } else {
        scriptPredefinedError(program, "item_caps_adjust", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, rc);
}

// anim_action_frame
static void _op_anim_action_frame(Program* program)
{
    AnimationType anim = programStackPopEnum<AnimationType>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    int actionFrame = 0;

    if (object != nullptr) {
        FrmId fid = FrmId(object, anim, WeaponAnimation::None, object->rotation);
        CacheEntry* frmHandle;
        Art* frm = artLock(fid, &frmHandle);
        if (frm != nullptr) {
            actionFrame = artGetActionFrame(frm);
            artUnlock(frmHandle);
        }
    } else {
        scriptPredefinedError(program, "anim_action_frame", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, actionFrame);
}

// reg_anim_play_sfx
// 0x45B740 op_reg_anim_play_sfx
static void opRegAnimPlaySfx(Program* program)
{
    int delay = programStackPopInteger(program);
    char* soundEffectName = programStackPopString(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    if (soundEffectName == nullptr) {
        scriptPredefinedError(program, "reg_anim_play_sfx", SCRIPT_ERROR_FOLLOWS);
        debugPrint(" Can't match string!");
    }

    if (obj != nullptr) {
        animationRegisterPlaySoundEffect(obj, soundEffectName, delay);
    } else {
        scriptPredefinedError(program, "reg_anim_play_sfx", SCRIPT_ERROR_OBJECT_IS_NULL);
    }
}

// critter_mod_skill
// 0x45B840 op_critter_mod_skill
static void opCritterModifySkill(Program* program)
{
    int points = programStackPopInteger(program);
    Skill skill = programStackPopEnum<Skill>(program);
    Object* critter = static_cast<Object*>(programStackPopPointer(program));

    if (critter != nullptr && points != 0) {
        if (ProtoId(critter).objectType() == OBJ_TYPE_CRITTER) {
            // Same shape as set_critter_stat: vanilla's "player only" becomes
            // "any player actor". The parameter was accepted and then thrown
            // away — every call below forced gDude — so a script raising an
            // EXTRA's skill either moved the host's or fell through to the
            // error branch below.
            if (playerActorIs(critter)) {
                int normalizedPoints = abs(points);
                if (skillIsTagged(skill, critter)) {
                    // Halve number of skill points. Increment/decrement skill
                    // points routines handle that.
                    normalizedPoints /= 2;
                }

                if (points > 0) {
                    // Increment skill points one by one.
                    for (int it = 0; it < normalizedPoints; it++) {
                        skillAddForce(critter, skill);
                    }
                } else {
                    // Decrement skill points one by one.
                    for (int it = 0; it < normalizedPoints; it++) {
                        skillSubForce(critter, skill);
                    }
                }

                // TODO: Checking for critter is dude twice probably means this
                // is inlined function.
                if (critter == gDude) {
                    InterfaceItemAction leftItemAction;
                    InterfaceItemAction rightItemAction;
                    interfaceGetItemActions(&leftItemAction, &rightItemAction);
                    presenter()->hudItems(false, leftItemAction, rightItemAction);
                }
            } else {
                scriptPredefinedError(program, "critter_mod_skill", SCRIPT_ERROR_FOLLOWS);
                debugPrint(" Can't modify anyone except obj_dude!");
            }
        }
    } else {
        scriptPredefinedError(program, "critter_mod_skill", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    // CE: remove returnval, which ssl compiler doesn't expect
}

// sfx_build_char_name
// 0x45B9C4 op_sfx_build_char_name
static void opSfxBuildCharName(Program* program)
{
    CharacterSoundEffect soundEffect = programStackPopEnum<CharacterSoundEffect>(program);
    AnimationType anim = programStackPopEnum<AnimationType>(program);
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    if (obj != nullptr) {
        const char* charName = sfxBuildCharName(obj, anim, soundEffect);
        if (charName != nullptr) {
            char soundEffectName[16];
            strcpy(soundEffectName, charName);
            programStackPushString(program, soundEffectName);
            return;
        }
    } else {
        scriptPredefinedError(program, "sfx_build_char_name", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushString(program, nullptr);
}

// sfx_build_ambient_name
// 0x45BAA8 op_sfx_build_ambient_name
static void opSfxBuildAmbientName(Program* program)
{
    char* baseName = programStackPopString(program);

    char soundEffectName[16];
    strcpy(soundEffectName, gameSoundBuildAmbientSoundEffectName(baseName));
    programStackPushString(program, soundEffectName);
}

// sfx_build_interface_name
// 0x45BB54 op_sfx_build_interface_name
static void opSfxBuildInterfaceName(Program* program)
{
    char* baseName = programStackPopString(program);

    char soundEffectName[16];
    strcpy(soundEffectName, gameSoundBuildInterfaceName(baseName));
    programStackPushString(program, soundEffectName);
}

// sfx_build_item_name
// 0x45BC00 op_sfx_build_item_name
static void opSfxBuildItemName(Program* program)
{
    const char* baseName = programStackPopString(program);

    char soundEffectName[16];
    strcpy(soundEffectName, gameSoundBuildInterfaceName(baseName));
    programStackPushString(program, soundEffectName);
}

// sfx_build_weapon_name
// 0x45BCAC op_sfx_build_weapon_name
static void opSfxBuildWeaponName(Program* program)
{
    Object* target = static_cast<Object*>(programStackPopPointer(program));
    HitMode hitMode = programStackPopEnum<HitMode>(program);
    Object* weapon = static_cast<Object*>(programStackPopPointer(program));
    WeaponSoundEffect weaponSfxType = programStackPopEnum<WeaponSoundEffect>(program);

    char soundEffectName[16];
    strcpy(soundEffectName, sfxBuildWeaponName(weaponSfxType, weapon, hitMode, target));
    programStackPushString(program, soundEffectName);
}

// sfx_build_scenery_name
// 0x45BD7C op_sfx_build_scenery_name
static void opSfxBuildSceneryName(Program* program)
{
    SoundEffectActionType actionType = programStackPopEnum<SoundEffectActionType>(program);
    ScenerySoundEffect action = programStackPopEnum<ScenerySoundEffect>(program);
    char* baseName = programStackPopString(program);

    char soundEffectName[16];
    strcpy(soundEffectName, sfxBuildSceneryName(actionType, action, baseName));
    programStackPushString(program, soundEffectName);
}

// sfx_build_open_name
// 0x45BE58 op_sfx_build_open_name
static void opSfxBuildOpenName(Program* program)
{
    ScenerySoundEffect action = programStackPopEnum<ScenerySoundEffect>(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object != nullptr) {
        char soundEffectName[16];
        strcpy(soundEffectName, sfxBuildOpenName(object, action));
        programStackPushString(program, soundEffectName);
    } else {
        scriptPredefinedError(program, "sfx_build_open_name", SCRIPT_ERROR_OBJECT_IS_NULL);
        programStackPushString(program, nullptr);
    }
}

// attack_setup
// 0x45BF38 op_attack_setup
static void opAttackSetup(Program* program)
{
    Object* defender = static_cast<Object*>(programStackPopPointer(program));
    Object* attacker = static_cast<Object*>(programStackPopPointer(program));

    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    if (attacker != nullptr) {
        if (!critterIsActive(attacker) || (attacker->flags & OBJECT_HIDDEN) != OBJECT_NONE) {
            debugPrint("\n   But is already dead or invisible");
            program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
            return;
        }

        if (!critterIsActive(defender) || (defender->flags & OBJECT_HIDDEN) != OBJECT_NONE) {
            debugPrint("\n   But target is already dead or invisible");
            program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
            return;
        }

        if ((defender->data.critter.combat.maneuver & CRITTER_MANUEVER_FLEEING) != CRITTER_MANEUVER_NONE) {
            debugPrint("\n   But target is AFRAID");
            program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
            return;
        }

        if (isInCombat()) {
            if ((attacker->data.critter.combat.maneuver & CRITTER_MANEUVER_ENGAGING) == CRITTER_MANEUVER_NONE) {
                attacker->data.critter.combat.maneuver |= CRITTER_MANEUVER_ENGAGING;
                attacker->data.critter.combat.whoHitMe = defender;
            }
        } else {
            CombatStartData combat;
            combat.attacker = attacker;
            combat.defender = defender;
            combat.actionPointsBonus = 0;
            combat.accuracyBonus = 0;
            combat.damageBonus = 0;
            combat.minDamage = 0;
            combat.maxDamage = INT_MAX;
            combat.overrideAttackResults = 0;

            scriptsRequestCombat(&combat);
        }
    }

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// destroy_mult_objs
// 0x45C0E8 op_destroy_mult_objs
static void opDestroyMultipleObjects(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;

    int quantity = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    Object* self = scriptGetSelf(program);
    bool isSelf = self == object;

    int result = 0;

    if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
        _combat_delete_critter(object);
    }

    Object* owner = objectGetOwner(object);
    if (owner != nullptr) {
        int quantityToDestroy = itemGetQuantity(owner, object);
        if (quantityToDestroy > quantity) {
            quantityToDestroy = quantity;
        }

        itemRemoveWithReason(owner, object, quantityToDestroy, RemoveInventoryObjectHookReason::ItemDestroyMulti);

        if (owner == gDude) {
            bool animated = !gameUiIsDisabled();
            presenter()->hudItems(animated, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
        }

        _obj_connect(object, 1, ELEVATION_FIRST, nullptr);

        if (isSelf) {
            object->sid = -1;
            object->flags |= (OBJECT_HIDDEN | OBJECT_NO_SAVE);
        } else {
            reg_anim_clear(object);
            objectDestroy(object, nullptr);
        }

        result = quantityToDestroy;
    } else {
        reg_anim_clear(object);

        Rect rect;
        objectDestroy(object, &rect);
        presenter()->worldInvalidateRect(&rect, gElevation);
    }

    programStackPushInteger(program, result);

    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;

    if (isSelf) {
        program->flags |= PROGRAM_FLAG_CHILD_SPAWN;
    }
}

// use_obj_on_obj
// 0x45C290 op_use_obj_on_obj
static void opUseObjectOnObject(Program* program)
{
    Object* target = static_cast<Object*>(programStackPopPointer(program));
    Object* item = static_cast<Object*>(programStackPopPointer(program));

    if (item == nullptr) {
        scriptPredefinedError(program, "use_obj_on_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (target == nullptr) {
        scriptPredefinedError(program, "use_obj_on_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        scriptPredefinedError(program, "use_obj_on_obj", SCRIPT_ERROR_CANT_MATCH_PROGRAM_TO_SID);
        return;
    }

    Object* self = nullptr;
    if (!scriptContextConsumeOverrideSelf(program, &self)) {
        self = scriptGetSelf(program);
    }

    if (self == nullptr) {
        scriptPredefinedError(program, "use_obj_on_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    // SFALL: A critter using an item on itself uses it at once, as objects
    // do, instead of the action with its animation, which waits for the end
    // of a talk: a party member asked to heal himself used one stimpak after
    // the talk however many times he was asked, and answered by his health
    // before it.
    if (ProtoId(self).objectType() == OBJ_TYPE_CRITTER && target != self) {
        _action_use_an_item_on_object(self, target, item);
    } else {
        objectUseItemOn(self, target, item);
    }
}

// endgame_slideshow
// 0x45C3B0 op_endgame_slideshow
static void opEndgameSlideshow(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;
    scriptsRequestEndgame();
    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// move_obj_inven_to_obj
// 0x45C3D0 op_move_obj_inven_to_obj
static void opMoveObjectInventoryToObject(Program* program)
{
    Object* object2 = static_cast<Object*>(programStackPopPointer(program));
    Object* object1 = static_cast<Object*>(programStackPopPointer(program));

    if (object1 == nullptr) {
        scriptPredefinedError(program, "move_obj_inven_to_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    if (object2 == nullptr) {
        scriptPredefinedError(program, "move_obj_inven_to_obj", SCRIPT_ERROR_OBJECT_IS_NULL);
        return;
    }

    scriptMoveInventory(object1, object2);
}

// The command's body, also run for the other players where a script means the whole party
// (server_script_rules.cc, the Temple guard).
void scriptMoveInventory(Object* object1, Object* object2)
{
    // Worn ARMOUR grants its AC / damage-resistance / damage-threshold as BONUS
    // STATS on the wearer, so stripping it has to hand those back (below). That
    // was gated on the host, while an extra took the else-branch and kept the
    // bonuses of armour it no longer owns — permanently invisible armour, and a
    // combat-math error rather than a cosmetic one. Extras equip through the
    // player inventory screen, which DOES call adjustCritterStatsOnArmorChange, so the two directions
    // were asymmetric.
    Object* oldArmor = nullptr;
    Object* oldWeapon = nullptr;
    if (playerActorIs(object1)) {
        oldArmor = critterGetArmor(object1);
        if (invenActiveHandFor(object1) == HAND_RIGHT) {
            oldWeapon = critterGetItem2(object1);
        } else {
            oldWeapon = critterGetItem1(object1);
        }
    } else {
        oldWeapon = critterGetItem2(object1);
    }

    if (playerActorIs(object1)) {
        if (oldWeapon != nullptr) {
            InvenSlot invenSlot = invenActiveHandFor(object1) == HAND_RIGHT
                ? InvenSlot::RightHand
                : InvenSlot::LeftHand;
            scriptHooks_InvenWield(object1, oldWeapon, invenSlot, 0, 1);
        }

        if (oldArmor != nullptr) {
            scriptHooks_InvenWield(object1, oldArmor, InvenSlot::Armor, 0, 1);
        }
    } else if (oldWeapon != nullptr) {
        // CE intentionally reports the NPC weapon's actual hand slot here.
        // Sfall's op_move_obj_inven_to_obj HOOK_INVENWIELD path passes
        // InvenSlot::Armor unconditionally for NPC weapons in this case.
        ObjectFlags flags = OBJECT_NONE;
        if ((oldWeapon->flags & OBJECT_IN_LEFT_HAND) != OBJECT_NONE) {
            flags |= OBJECT_IN_LEFT_HAND;
        }

        if ((oldWeapon->flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
            flags |= OBJECT_IN_RIGHT_HAND;
        }

        correctFidForRemovedItem(object1, oldWeapon, flags);
    }

    itemMoveAll(object1, object2);

    // The stat give-back is EVERY player actor's; the gender/HUD fixups below
    // stay the host's, because they repaint one screen and rewrite the dude
    // proto's art, neither of which an extra owns.
    if (playerActorIs(object1) && oldArmor != nullptr) {
        adjustCritterStatsOnArmorChange(object1, oldArmor, nullptr);
    }

    if (object1 == gDude) {
        _proto_dude_update_gender();

        bool animated = !gameUiIsDisabled();
        presenter()->hudItems(animated, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
    }
}

// endgame_movie
// 0x45C54C op_endgame_movie
static void opEndgameMovie(Program* program)
{
    program->flags |= PROGRAM_FLAG_CHILD_CALL;
    if (serverDedicatedActive() && !endgameShouldPlayMovieAfterSlideshow()) {
        // A game whose slides do not end in the credits (Fallout 1) asks for them here, once
        // its last scene is over. Slides asked for in the same breath go out first.
        scriptsHandlePendingEndgameSlideshow();
        presenter()->endgame(ENDGAME_PART_CREDITS);
        gameMovieServerBarrierForAll();
    } else if (serverDedicatedActive() || clientViewerActive()) {
        // Server survival, the same rule as METARULE_SIGNAL_END_GAME above and for
        // the same reason, and the same viewer case with it: a viewer running this
        // opcode from a locally-executed map script reaches
        // endgameEndingHandleContinuePlaying and quits the player out of a live
        // session. A viewer plays the ending when the SERVER says so
        // (EVENT_ENDGAME), never off its own script execution.
        //
        // Unlike op_endgame_slideshow this opcode does NOT go
        // through the script request queue: it calls endgamePlayMovie() directly,
        // whose headless branch sets _game_user_wants_to_quit = 2. On a dedicated
        // server that stops the serve loop for everyone, so the oil rig script would
        // have shut the world down in the middle of the ending the players were
        // watching, moments after the slideshow request went out to them.
        //
        // The credits are already covered: the slideshow request became an
        // EVENT_ENDGAME (script_request_handler_server.cc) and each viewer plays the
        // whole sequence, slides then credits, locally. Nothing is owed here.
        debugPrint("server: op_endgame_movie from a script — suppressed (the viewers play it)\n");
    } else {
        // The request handler's endgame() plays the movie with the slideshow where the game
        // is set to; then it is not owed again here.
        if (!scriptsHandlePendingEndgameSlideshow() || !endgameShouldPlayMovieAfterSlideshow()) {
            endgamePlayMovie();
        }
    }
    program->flags &= ~PROGRAM_FLAG_CHILD_CALL;
}

// obj_art_fid
// 0x45C56C op_obj_art_fid
static void opGetObjectFid(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    int fid = 0;
    if (object != nullptr) {
        fid = object->fid;
    } else {
        scriptPredefinedError(program, "obj_art_fid", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, fid);
}

// art_anim
// 0x45C5F8 op_art_anim
static void opGetFidAnim(Program* program)
{
    int data = programStackPopInteger(program);
    programStackPushInteger(program, (data & 0xFF0000) >> 16);
}

// party_member_obj
// 0x45C66C op_party_member_obj
static void opGetPartyMember(Program* program)
{
    const ProtoId protoId = programStackPopProtoId(program);

    Object* object = partyMemberFindByProtoId(protoId);
    if (serverCompanionNotForSale(program, object)) {
        object = nullptr;
    }
    programStackPushPointer(program, object);
}

// rotation_to_tile
// 0x45C6DC op_rotation_to_tile
static void opGetRotationToTile(Program* program)
{
    int tile2 = programStackPopInteger(program);
    int tile1 = programStackPopInteger(program);

    Rotation rotation = tileGetRotationTo(tile1, tile2);
    programStackPushInteger(program, rotation);
}

// jam_lock
// 0x45C778 op_jam_lock
static void opJamLock(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    objectJamLock(object);
}

// gdialog_set_barter_mod
// 0x45C7D4 op_gdialog_set_barter_mod
static void opGameDialogSetBarterMod(Program* program)
{
    int modifier = programStackPopInteger(program);

    gameDialogSetBarterModifier(modifier);
}

// combat_difficulty
// 0x45C830 op_combat_difficulty
static void opGetCombatDifficulty(Program* program)
{
    programStackPushInteger(program, settings.preferences.combat_difficulty);
}

// obj_on_screen
// 0x45C878 op_obj_on_screen
static void opObjectOnScreen(Program* program)
{
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    int result = 0;

    if (object != nullptr) {
        if (serverDedicatedActive()) {
            // Something carried has no tile of its own and is on nobody's screen.
            if (object->tile != -1) {
                Rect objectRect;
                objectGetRect(object, &objectRect);
                result = playersSee(&objectRect, object->elevation) ? 1 : 0;
            }
        } else if (gElevation == object->elevation) {
            Rect screenRect = { 0, 0, screenGetWidth() - 1, screenGetVisibleHeight() - 1 };

            Rect objectRect;
            objectGetRect(object, &objectRect);

            if (rectIntersection(&objectRect, &screenRect, &objectRect) == 0) {
                result = 1;
            }
        }
    } else {
        scriptPredefinedError(program, "obj_on_screen", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, result);
}

// critter_is_fleeing
// 0x45C93C op_critter_is_fleeing
static void opCritterIsFleeing(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    bool fleeing = false;
    if (obj != nullptr) {
        fleeing = (obj->data.critter.combat.maneuver & CRITTER_MANUEVER_FLEEING) != CRITTER_MANEUVER_NONE;
    } else {
        scriptPredefinedError(program, "critter_is_fleeing", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushInteger(program, fleeing ? 1 : 0);
}

// critter_set_flee_state
// 0x45C9DC op_critter_set_flee_state
static void opCritterSetFleeState(Program* program)
{
    int fleeing = programStackPopInteger(program);
    Object* object = static_cast<Object*>(programStackPopPointer(program));

    if (object != nullptr) {
        if (fleeing != 0) {
            object->data.critter.combat.maneuver |= CRITTER_MANUEVER_FLEEING;
        } else {
            object->data.critter.combat.maneuver &= ~CRITTER_MANUEVER_FLEEING;
        }
    } else {
        scriptPredefinedError(program, "critter_set_flee_state", SCRIPT_ERROR_OBJECT_IS_NULL);
    }
}

// terminate_combat
// 0x45CA84 op_terminate_combat
static void opTerminateCombat(Program* program)
{
    if (isInCombat()) {
        _game_user_wants_to_quit = GAME_QUIT_REQUEST_END_COMBAT;
        Object* self = scriptGetSelf(program);
        if (self != nullptr) {
            if (ProtoId(self).objectType() == OBJ_TYPE_CRITTER) {
                self->data.critter.combat.maneuver |= CRITTER_MANEUVER_DISENGAGING;
                self->data.critter.combat.whoHitMe = nullptr;
                aiInfoSetLastTarget(self, nullptr);
            }
        }
    }
}

// debug_msg
// 0x45CAC8 op_debug_msg
static void opDebugMessage(Program* program)
{
    char* string = programStackPopString(program);

    if (string != nullptr && settings.debug.show_script_messages) {
        debugPrint("\n%s", string);
    }
}

// critter_stop_attacking
// 0x45CB70 op_critter_stop_attacking
static void opCritterStopAttacking(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));

    if (obj != nullptr) {
        obj->data.critter.combat.maneuver |= CRITTER_MANEUVER_DISENGAGING;
        obj->data.critter.combat.whoHitMe = nullptr;
        aiInfoSetLastTarget(obj, nullptr);
    } else {
        scriptPredefinedError(program, "critter_stop_attacking", SCRIPT_ERROR_OBJECT_IS_NULL);
    }
}

// tile_contains_pid_obj
// 0x45CBF8 op_tile_contains_pid_obj
static void opTileGetObjectWithPid(Program* program)
{
    const ProtoId protoId = programStackPopProtoId(program);
    MapElevation elevation = programStackPopEnum<MapElevation>(program);
    int tile = programStackPopInteger(program);
    Object* found = nullptr;

    if (tile != -1) {
        Object* object = objectFindFirstAtLocation(elevation, tile);
        while (object != nullptr) {
            if (ProtoId(object) == protoId) {
                found = object;
                break;
            }
            object = objectFindNextAtLocation();
        }
    }

    programStackPushPointer(program, found);
}

// obj_name
// 0x45CCC8 op_obj_name
static void opGetObjectName(Program* program)
{
    Object* obj = static_cast<Object*>(programStackPopPointer(program));
    if (obj != nullptr) {
        _strName = objectGetName(obj);
    } else {
        scriptPredefinedError(program, "obj_name", SCRIPT_ERROR_OBJECT_IS_NULL);
    }

    programStackPushString(program, _strName);
}

// get_pc_stat
// 0x45CD64 op_get_pc_stat
static void opGetPcStat(Program* program)
{
    PcStat pcStat = programStackPopEnum<PcStat>(program);

    // Read the same actor this program would award through give_exp_points. A
    // passive or transition script must not test host level and then credit an
    // extra (or the reverse) because its two implicit-player opcodes disagreed.
    int value = pcGetStat(pcStat, scriptContextDude(program));
    programStackPushInteger(program, value);
}

// 0x45CDD4
void _intExtraClose_()
{
    sfallOpcodesExit();
}

// 0x45CDD8 initIntExtra
void _initIntExtra()
{
    interpreterRegisterOpcode(0x80A1, opGiveExpPoints); // op_give_exp_points
    interpreterRegisterOpcode(0x80A2, opScrReturn); // op_scr_return
    interpreterRegisterOpcode(0x80A3, opPlaySfx); // op_play_sfx
    interpreterRegisterOpcode(0x80A4, opGetObjectName); // op_obj_name
    interpreterRegisterOpcode(0x80A5, opSfxBuildOpenName); // op_sfx_build_open_name
    interpreterRegisterOpcode(0x80A6, opGetPcStat); // op_get_pc_stat
    interpreterRegisterOpcode(0x80A7, opTileGetObjectWithPid); // op_tile_contains_pid_obj
    interpreterRegisterOpcode(0x80A8, opSetMapStart); // op_set_map_start
    interpreterRegisterOpcode(0x80A9, opOverrideMapStart); // op_override_map_start
    interpreterRegisterOpcode(0x80AA, opHasSkill); // op_has_skill
    interpreterRegisterOpcode(0x80AB, opUsingSkill); // op_using_skill
    interpreterRegisterOpcode(0x80AC, opRollVsSkill); // op_roll_vs_skill
    interpreterRegisterOpcode(0x80AD, opSkillContest); // op_skill_contest
    interpreterRegisterOpcode(0x80AE, opDoCheck); // op_do_check
    interpreterRegisterOpcode(0x80AF, opSuccess); // op_success
    interpreterRegisterOpcode(0x80B0, opCritical); // op_critical
    interpreterRegisterOpcode(0x80B1, opHowMuch); // op_how_much
    interpreterRegisterOpcode(0x80B2, opMarkAreaKnown); // op_mark_area_known
    interpreterRegisterOpcode(0x80B3, opReactionInfluence); // op_reaction_influence
    interpreterRegisterOpcode(0x80B4, opRandom); // op_random
    interpreterRegisterOpcode(0x80B5, opRollDice); // op_roll_dice
    interpreterRegisterOpcode(0x80B6, opMoveTo); // op_move_to
    interpreterRegisterOpcode(0x80B7, opCreateObject); // op_create_object
    interpreterRegisterOpcode(0x80B8, opDisplayMsg); // op_display_msg
    interpreterRegisterOpcode(0x80B9, opScriptOverrides); // op_script_overrides
    interpreterRegisterOpcode(0x80BA, opObjectIsCarryingObjectWithPid); // op_obj_is_carrying_obj
    interpreterRegisterOpcode(0x80BB, opTileContainsObjectWithPid); // op_tile_contains_obj_pid
    interpreterRegisterOpcode(0x80BC, opGetSelf); // op_self_obj
    interpreterRegisterOpcode(0x80BD, opGetSource); // op_source_obj
    interpreterRegisterOpcode(0x80BE, opGetTarget); // op_target_obj
    interpreterRegisterOpcode(0x80BF, opGetDude);
    interpreterRegisterOpcode(0x80C0, opGetObjectBeingUsed); // op_obj_being_used_with
    interpreterRegisterOpcode(0x80C1, opGetLocalVar); // op_get_local_var
    interpreterRegisterOpcode(0x80C2, opSetLocalVar); // op_set_local_var
    interpreterRegisterOpcode(0x80C3, opGetMapVar); // op_get_map_var
    interpreterRegisterOpcode(0x80C4, opSetMapVar); // op_set_map_var
    interpreterRegisterOpcode(0x80C5, opGetGlobalVar); // op_get_global_var
    interpreterRegisterOpcode(0x80C6, opSetGlobalVar); // op_set_global_var
    interpreterRegisterOpcode(0x80C7, opGetScriptAction); // op_script_action
    interpreterRegisterOpcode(0x80C8, opGetObjectType); // op_obj_type
    interpreterRegisterOpcode(0x80C9, opGetItemType); // op_item_subtype
    interpreterRegisterOpcode(0x80CA, opGetCritterStat); // op_get_critter_stat
    interpreterRegisterOpcode(0x80CB, opSetCritterStat); // op_set_critter_stat
    interpreterRegisterOpcode(0x80CC, opAnimateStand); // op_animate_stand_obj
    interpreterRegisterOpcode(0x80CD, opAnimateStandReverse); // animate_stand_reverse_obj
    interpreterRegisterOpcode(0x80CE, opAnimateMoveObjectToTile); // animate_move_obj_to_tile
    interpreterRegisterOpcode(0x80CF, opTileInTileRect); // tile_in_tile_rect
    interpreterRegisterOpcode(0x80D0, opAttackComplex); // op_attack
    interpreterRegisterOpcode(0x80D1, opMakeDayTime); // op_make_daytime
    interpreterRegisterOpcode(0x80D2, opTileDistanceBetween); // op_tile_distance
    interpreterRegisterOpcode(0x80D3, opTileDistanceBetweenObjects); // op_tile_distance_objs
    interpreterRegisterOpcode(0x80D4, opGetObjectTile); // op_tile_num
    interpreterRegisterOpcode(0x80D5, opGetTileInDirection); // op_tile_num_in_direction
    interpreterRegisterOpcode(0x80D6, opPickup); // op_pickup_obj
    interpreterRegisterOpcode(0x80D7, opDrop); // op_drop_obj
    interpreterRegisterOpcode(0x80D8, opAddObjectToInventory); // op_add_obj_to_inven
    interpreterRegisterOpcode(0x80D9, opRemoveObjectFromInventory); // op_rm_obj_from_inven
    interpreterRegisterOpcode(0x80DA, opWieldItem); // op_wield_obj_critter
    interpreterRegisterOpcode(0x80DB, opUseObject); // op_use_obj
    interpreterRegisterOpcode(0x80DC, opObjectCanSeeObject); // op_obj_can_see_obj
    interpreterRegisterOpcode(0x80DD, opAttackComplex); // op_attack
    interpreterRegisterOpcode(0x80DE, opStartGameDialog); // op_start_gdialog
    interpreterRegisterOpcode(0x80DF, opEndGameDialog); // op_end_gdialog
    interpreterRegisterOpcode(0x80E0, opGameDialogReaction); // op_dialogue_reaction
    interpreterRegisterOpcode(0x80E1, opMetarule3); // op_metarule3
    interpreterRegisterOpcode(0x80E2, opSetMapMusic); // op_set_map_music
    interpreterRegisterOpcode(0x80E3, opSetObjectVisibility); // op_set_obj_visibility
    interpreterRegisterOpcode(0x80E4, opLoadMap); // op_load_map
    interpreterRegisterOpcode(0x80E5, opWorldmapCitySetPos); // op_wm_area_set_pos
    interpreterRegisterOpcode(0x80E6, opSetExitGrids); // op_set_exit_grids
    interpreterRegisterOpcode(0x80E7, opAnimBusy); // op_anim_busy
    interpreterRegisterOpcode(0x80E8, opCritterHeal); // op_critter_heal
    interpreterRegisterOpcode(0x80E9, opSetLightLevel); // op_set_light_level
    interpreterRegisterOpcode(0x80EA, opGetGameTime); // op_game_time
    interpreterRegisterOpcode(0x80EB, opGetGameTimeInSeconds); // op_game_time / 10
    interpreterRegisterOpcode(0x80EC, opGetObjectElevation); // op_elevation
    interpreterRegisterOpcode(0x80ED, opKillCritter); // op_kill_critter
    interpreterRegisterOpcode(0x80EE, opKillCritterType); // op_kill_critter_type
    interpreterRegisterOpcode(0x80EF, opCritterDamage); // op_critter_damage
    interpreterRegisterOpcode(0x80F0, opAddTimerEvent); // op_add_timer_event
    interpreterRegisterOpcode(0x80F1, opRemoveTimerEvent); // op_rm_timer_event
    interpreterRegisterOpcode(0x80F2, opGameTicks); // op_game_ticks
    interpreterRegisterOpcode(0x80F3, opHasTrait); // op_has_trait
    interpreterRegisterOpcode(0x80F4, opDestroyObject); // op_destroy_object
    interpreterRegisterOpcode(0x80F5, opObjectCanHearObject); // op_obj_can_hear_obj
    interpreterRegisterOpcode(0x80F6, opGameTimeHour); // op_game_time_hour
    interpreterRegisterOpcode(0x80F7, opGetFixedParam); // op_fixed_param
    interpreterRegisterOpcode(0x80F8, opTileIsVisible); // op_tile_is_visible
    interpreterRegisterOpcode(0x80F9, opGameDialogSystemEnter); // op_dialogue_system_enter
    interpreterRegisterOpcode(0x80FA, opGetActionBeingUsed); // op_action_being_used
    interpreterRegisterOpcode(0x80FB, opGetCritterState); // critter_state
    interpreterRegisterOpcode(0x80FC, opGameTimeAdvance); // op_game_time_advance
    interpreterRegisterOpcode(0x80FD, opRadiationIncrease); // op_radiation_inc
    interpreterRegisterOpcode(0x80FE, opRadiationDecrease); // op_radiation_dec
    interpreterRegisterOpcode(0x80FF, opCritterAttemptPlacement); // critter_attempt_placement
    interpreterRegisterOpcode(0x8100, opGetObjectPid); // op_obj_pid
    interpreterRegisterOpcode(0x8101, opGetCurrentMap); // op_cur_map_index
    interpreterRegisterOpcode(0x8102, opCritterAddTrait); // op_critter_add_trait
    interpreterRegisterOpcode(0x8103, opCritterRemoveTrait); // critter_rm_trait
    interpreterRegisterOpcode(0x8104, opGetProtoData); // op_proto_data
    interpreterRegisterOpcode(0x8105, opGetMessageString); // op_message_str
    interpreterRegisterOpcode(0x8106, opCritterGetInventoryObject); // op_critter_inven_obj
    interpreterRegisterOpcode(0x8107, opSetObjectLightLevel); // op_obj_set_light_level
    interpreterRegisterOpcode(0x8108, opWorldmap); // op_scripts_request_world_map
    interpreterRegisterOpcode(0x8109, _op_inven_cmds); // op_inven_cmds
    interpreterRegisterOpcode(0x810A, opFloatMessage); // op_float_msg
    interpreterRegisterOpcode(0x810B, opMetarule); // op_metarule
    interpreterRegisterOpcode(0x810C, opAnim); // op_anim
    interpreterRegisterOpcode(0x810D, opObjectCarryingObjectByPid); // op_obj_carrying_pid_obj
    interpreterRegisterOpcode(0x810E, opRegAnimFunc); // op_reg_anim_func
    interpreterRegisterOpcode(0x810F, opRegAnimAnimate); // op_reg_anim_animate
    interpreterRegisterOpcode(0x8110, opRegAnimAnimateReverse); // op_reg_anim_animate_reverse
    interpreterRegisterOpcode(0x8111, opRegAnimObjectMoveToObject); // op_reg_anim_obj_move_to_obj
    interpreterRegisterOpcode(0x8112, opRegAnimObjectRunToObject); // op_reg_anim_obj_run_to_obj
    interpreterRegisterOpcode(0x8113, opRegAnimObjectMoveToTile); // op_reg_anim_obj_move_to_tile
    interpreterRegisterOpcode(0x8114, opRegAnimObjectRunToTile); // op_reg_anim_obj_run_to_tile
    interpreterRegisterOpcode(0x8115, opPlayGameMovie); // op_play_gmovie
    interpreterRegisterOpcode(0x8116, opAddMultipleObjectsToInventory); // op_add_mult_objs_to_inven
    interpreterRegisterOpcode(0x8117, opRemoveMultipleObjectsFromInventory); // rm_mult_objs_from_inven
    interpreterRegisterOpcode(0x8118, opGetMonth); // op_month
    interpreterRegisterOpcode(0x8119, opGetDay); // op_day
    interpreterRegisterOpcode(0x811A, opExplosion); // op_explosion
    interpreterRegisterOpcode(0x811B, opGetDaysSinceLastVisit); // op_days_since_visited
    interpreterRegisterOpcode(0x811C, _op_gsay_start);
    interpreterRegisterOpcode(0x811D, _op_gsay_end);
    interpreterRegisterOpcode(0x811E, _op_gsay_reply); // op_gsay_reply
    interpreterRegisterOpcode(0x811F, _op_gsay_option); // op_gsay_option
    interpreterRegisterOpcode(0x8120, _op_gsay_message); // op_gsay_message
    interpreterRegisterOpcode(0x8121, _op_giq_option); // op_giq_option
    interpreterRegisterOpcode(0x8122, opPoison); // op_poison
    interpreterRegisterOpcode(0x8123, opGetPoison); // op_get_poison
    interpreterRegisterOpcode(0x8124, opPartyAdd); // op_party_add
    interpreterRegisterOpcode(0x8125, opPartyRemove); // op_party_remove
    interpreterRegisterOpcode(0x8126, opRegAnimAnimateForever); // op_reg_anim_animate_forever
    interpreterRegisterOpcode(0x8127, opCritterInjure); // op_critter_injure
    interpreterRegisterOpcode(0x8128, opCombatIsInitialized); // op_is_in_combat
    interpreterRegisterOpcode(0x8129, _op_gdialog_barter); // op_gdialog_barter
    interpreterRegisterOpcode(0x812A, opGetGameDifficulty); // op_game_difficulty
    interpreterRegisterOpcode(0x812B, opGetRunningBurningGuy); // op_running_burning_guy
    interpreterRegisterOpcode(0x812C, _op_inven_unwield); // op_inven_unwield
    interpreterRegisterOpcode(0x812D, opObjectIsLocked); // op_obj_is_locked
    interpreterRegisterOpcode(0x812E, opObjectLock); // op_obj_lock
    interpreterRegisterOpcode(0x812F, opObjectUnlock); // op_obj_unlock
    interpreterRegisterOpcode(0x8131, opObjectOpen); // op_obj_open
    interpreterRegisterOpcode(0x8130, opObjectIsOpen); // op_obj_is_open
    interpreterRegisterOpcode(0x8132, opObjectClose); // op_obj_close
    interpreterRegisterOpcode(0x8133, opGameUiDisable); // op_game_ui_disable
    interpreterRegisterOpcode(0x8134, opGameUiEnable); // op_game_ui_enable
    interpreterRegisterOpcode(0x8135, opGameUiIsDisabled); // op_game_ui_is_disabled
    interpreterRegisterOpcode(0x8136, opGameFadeOut); // op_gfade_out
    interpreterRegisterOpcode(0x8137, opGameFadeIn); // op_gfade_in
    interpreterRegisterOpcode(0x8138, opItemCapsTotal); // op_item_caps_total
    interpreterRegisterOpcode(0x8139, opItemCapsAdjust); // op_item_caps_adjust
    interpreterRegisterOpcode(0x813A, _op_anim_action_frame); // op_anim_action_frame
    interpreterRegisterOpcode(0x813B, opRegAnimPlaySfx); // op_reg_anim_play_sfx
    interpreterRegisterOpcode(0x813C, opCritterModifySkill); // op_critter_mod_skill
    interpreterRegisterOpcode(0x813D, opSfxBuildCharName); // op_sfx_build_char_name
    interpreterRegisterOpcode(0x813E, opSfxBuildAmbientName); // op_sfx_build_ambient_name
    interpreterRegisterOpcode(0x813F, opSfxBuildInterfaceName); // op_sfx_build_interface_name
    interpreterRegisterOpcode(0x8140, opSfxBuildItemName); // op_sfx_build_item_name
    interpreterRegisterOpcode(0x8141, opSfxBuildWeaponName); // op_sfx_build_weapon_name
    interpreterRegisterOpcode(0x8142, opSfxBuildSceneryName); // op_sfx_build_scenery_name
    interpreterRegisterOpcode(0x8143, opAttackSetup); // op_attack_setup
    interpreterRegisterOpcode(0x8144, opDestroyMultipleObjects); // op_destroy_mult_objs
    interpreterRegisterOpcode(0x8145, opUseObjectOnObject); // op_use_obj_on_obj
    interpreterRegisterOpcode(0x8146, opEndgameSlideshow); // op_endgame_slideshow
    interpreterRegisterOpcode(0x8147, opMoveObjectInventoryToObject); // op_move_obj_inven_to_obj
    interpreterRegisterOpcode(0x8148, opEndgameMovie); // op_endgame_movie
    interpreterRegisterOpcode(0x8149, opGetObjectFid); // op_obj_art_fid
    interpreterRegisterOpcode(0x814A, opGetFidAnim); // op_art_anim
    interpreterRegisterOpcode(0x814B, opGetPartyMember); // op_party_member_obj
    interpreterRegisterOpcode(0x814C, opGetRotationToTile); // op_rotation_to_tile
    interpreterRegisterOpcode(0x814D, opJamLock); // op_jam_lock
    interpreterRegisterOpcode(0x814E, opGameDialogSetBarterMod); // op_gdialog_set_barter_mod
    interpreterRegisterOpcode(0x814F, opGetCombatDifficulty); // op_combat_difficulty
    interpreterRegisterOpcode(0x8150, opObjectOnScreen); // op_obj_on_screen
    interpreterRegisterOpcode(0x8151, opCritterIsFleeing); // op_critter_is_fleeing
    interpreterRegisterOpcode(0x8152, opCritterSetFleeState); // op_critter_set_flee_state
    interpreterRegisterOpcode(0x8153, opTerminateCombat); // op_terminate_combat
    interpreterRegisterOpcode(0x8154, opDebugMessage); // op_debug_msg
    interpreterRegisterOpcode(0x8155, opCritterStopAttacking); // op_critter_stop_attacking

    sfallOpcodesInit();
}

// NOTE: Uncollapsed 0x45D878.
//
// 0x45D878
void intExtraUpdate()
{
}

// NOTE: Uncollapsed 0x45D878.
//
// 0x45D878
void intExtraRemoveProgramReferences(Program* program)
{
}

} // namespace fallout
