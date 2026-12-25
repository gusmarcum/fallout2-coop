#ifndef COMBAT_H
#define COMBAT_H

#include "combat_defs.h"
#include "db.h"
#include "enums.h"
#include "obj_types.h"

namespace fallout {

extern int _combatNumTurns;
extern CombatState gCombatState;

extern int _combat_free_move;

struct MeleeApproach {
    int tile = -1;
    int movementAp = 0;
    int attackAp = 0;

    bool isAffordable() const;
};

int combatInit();
void combatReset();
void combatExit();
int _find_cid(int a1, int a2, Object** a3, int a4);
int combatLoad(File* stream);
int combatSave(File* stream);
bool _combat_safety_invalidate_weapon(Object* attacker, Object* weapon, HitMode hitMode, Object* defender, int* safeDistancePtr);
bool _combatTestIncidentalHit(Object* attacker, Object* defender, Object* attackerFriend, Object* weapon);
Object* _combat_whose_turn();
bool combatPartyPairIgnored(Object* a, Object* b);
// A viewer runs no combat loop, so nothing there sets whose turn it is: it is told
// (TURN_START) and passes it on here. The one thing a viewer reads it for is the armor
// class stat, which adds a critter's unspent action points except on its own turn; with
// the turn never set, the counter on the interface bar showed the bonus all through the
// player's own turn and lost a point with every action point spent (GitHub issue 24).
// Compared, never dereferenced, on a viewer: null it when the fight or the world goes.
void combatViewerSetTurnObject(Object* obj);
// ►► WHICH WAY A KNOCKED-DOWN CRITTER FELL (GitHub issue 39, bugs/076). On the dedicated
// server a critter that is knocked down keeps its standing art, so nothing there says
// whether it lies on its back or its front, and three things need to know: the blood a
// kill where it lies is shown with, the art its corpse is left in, and the animation it
// gets up with. Kept from the blow that put it down until it stands, wakes or dies.
// ANIM_FALL_BACK or ANIM_FALL_FRONT; -1 when not known (laid down by a script's flag).
void combatNoteKnockdownFall(Object* critter, int anim);
int combatKnockdownFall(Object* critter);
void combatForgetKnockdownFall(Object* critter);
void _combat_data_init(Object* obj);
Object* aiInfoGetFriendlyDead(Object* obj);
int aiInfoSetFriendlyDead(Object* a1, Object* a2);
Object* aiInfoGetLastTarget(Object* obj);
int aiInfoSetLastTarget(Object* a1, Object* a2);
Object* aiInfoGetLastItem(Object* obj);
int aiInfoSetLastItem(Object* obj, Object* a2);
void _combat_update_critter_outline_for_los(Object* critter, bool enableOutline);
void _combat_over_from_load();
// `earner` is the player actor the XP belongs to; nullptr means gDude (vanilla
// behavior). Pass one wherever the caller knows who made the kill
// (PLAYER_SHEET_DESIGN.md §4).
void _combat_give_exps(int exp_points, Object* earner = nullptr);
bool combatPlayerTurnShouldBreak();
bool combatPlayerTurnOutOfAp();
int combatPlayerTurnResolve();
void _combat_turn_run();

// Why a single-beat intent drain stopped (P2 resumable combat). kEndTurn = a
// turn-ending authority tripped (combatPlayerTurnShouldBreak/OutOfAp, an
// explicit END_TURN, or an unexecutable attack); kQueueDrained = ran out of
// queued intents with no turn-ending reason (the legacy auto-end-turn case, and
// the point where the resumable session WAITS across beats instead).
enum class CombatPumpStop {
    kEndTurn,
    kQueueDrained,
};

struct CombatPumpOutcome {
    CombatPumpStop stop;
    int consumed; // intents successfully consumed this call (idle-timer reset)
};

// Drain the currently-queued dude combat intents for THIS beat, calling the same
// core entry points the AI uses (combat_intent.h). The extracted body of the
// server branch of _combat_input — shared so the legacy path stays byte-identical
// and the resumable session (combat.cc) reuses it verbatim (do NOT duplicate the
// serverResolveTarget/serverDudeHitMode logic). Legacy _combat_input ignores the
// outcome (empty queue ends the turn); the session inspects it to decide whether
// to wait for more intents across beats.
//
// `actorSlot` names WHOSE turn is being pumped: only that player's intents are
// consumed (MP_PROPOSAL Ch 8.4). The caller must already hold a ServerActorScope
// for that actor — the body reads gDude deep inside the core attack/move entry
// points, and the scope is what makes those reads mean "the acting player".
// Slot 0 (the host) is the default and the only value the legacy path uses.
CombatPumpOutcome combatServerPumpIntents(int actorSlot = 0);

// Resumable server-combat session (P2; F2_SERVER_RESUMABLE_COMBAT, default OFF).
// When enabled, _combat() sets up a session and returns instead of draining the
// fight inside one scriptsHandleRequests call; serverTick advances it one beat at
// a time. combatSessionActive() is false on every gate-off/client/golden path.
bool combatSessionActive();

// A save is about to be LOADED over a running fight (F7 quickload, or an admin
// `load` while the world runs). Ends the fight the way vanilla's F7 does —
// _combat_over_from_load, then the teardown's load branch — and leaves the
// session machine inactive, so the loader never runs under a live turn.
// Main-phase only (server_admin.cc drives it). No-op without a session.
void combatSessionEndForLoad();

// Co-op revive (server): put a critter that was brought back MID-FIGHT back into
// the combatant block, with a joiner's action points, so it gets turns again. A
// corpse's roster entry is swept past the non-combatants at round end and nothing
// ever looks there again (vanilla has no resurrection), so without this a revived
// player stood at 1 HP with no turn until the fight ended. No-op out of combat,
// for a critter already fighting, or for one that is not on the roster at all.
void combatRosterRejoin(Object* critter);

// Dedicated-server lifecycle hook: invoked exactly when a fresh combat begins,
// before the combat roster/turn machine runs. The server control plane uses it
// to cancel free-roam walk-then-act latches at the actual phase boundary.
void combatSetEnterHook(void (*hook)());

// Re-emit the authoritative current-turn checkpoint. Used when the control plane
// catches a client on the wrong side of the combat/free-roam boundary; TURN_START
// is idempotent and repairs combat mode, owner and AP on every viewer.
void combatEmitCurrentTurnCheckpoint();

// Rearm the resumable-combat player-turn idle timer. For player activity that
// does NOT arrive as a combat intent and so never reaches the pump that normally
// rearms it — today: OPENING the in-combat inventory screen, so the player gets
// a full budget to browse in rather than inheriting whatever was left of it.
//
// Called once at open, NOT per action inside the screen: those actions are free,
// so rearming on each would let a player hold the whole fight open indefinitely.
// The budget from the open is the hard bound; when it expires the turn ends and
// the screen is revoked (presenter inventoryRevoke).
void combatSessionRearmIdleTimer();
void combatSessionAdvance();
void _combat(CombatStartData* csd);

// Install the wire-viewer attack-commit hook (COMBAT_CLIENT_DESIGN.md §3.b). The
// SDL viewer registers a function that forwards a fully-selected attack upstream as
// a `cattack` verb; _combat_attack_this calls it at the commit point instead of
// _combat_attack when clientViewerActive(). Null (and thus inert) everywhere else.
void combatSetViewerAttackHook(void (*hook)(Object* target, int hitMode, int hitLocation));
void attackInit(Attack* attack, Object* attacker, Object* defender, HitMode hitMode, HitLocation hitLocation);

// True iff an in-combat MOVE bracket should record its walk over the presentation record
// channel (COMBAT_MOVE_RECORD_DESIGN.md). Used by combat_ai/combat_drain to wrap the
// reg_anim move brackets in an ambient record section. False off the record backend / SP /
// out of combat → today's EVENT_MOVE glide path.
bool combatMoveRecorded();

// Close a MOVE record bracket: end the ambient section, ship the actor's presSeq, commit the
// deferred authoritative walk. No-op when !recording. See combat.cc.
void combatMoveRecordClose(bool recording, Object* actor);

int _combat_attack(Object* attacker, Object* defender, HitMode hitMode, HitLocation hitLocation);
int _combat_bullet_start(const Object* attacker, const Object* target);
void _compute_explosion_on_extras(Attack* attack, bool isFromAttacker, bool isGrenade, bool noDamage);
int _determine_to_hit(Object* a1, Object* a2, HitLocation hitLocation, HitMode hitMode);
int _determine_to_hit_no_range(Object* attacker, Object* defender, HitLocation hitLocation, HitMode hitMode, unsigned char* a5);
int _determine_to_hit_from_tile(Object* attacker, int tile, Object* defender, HitLocation hitLocation, HitMode hitMode);
void attackComputeDeathFlags(Attack* attack);
void _apply_damage(Attack* attack, bool animated);
void _combat_display(Attack* attack);
// Narrate an attack to EVERY player in the right person (and name who did it with
// what) — call this, not _combat_display, from anywhere that reports an attack's
// outcome. Reduces to exactly one vanilla _combat_display pass outside a co-op
// session. See combat_drain.cc.
void combatNarrateAttack(Attack* attack);
void _combat_anim_begin();
void _combat_anim_finished();
CombatBadShot _combat_check_bad_shot(Object* attacker, Object* defender, HitMode hitMode, bool aiming);
bool _combat_to_hit(Object* target, int* accuracy, MeleeApproach* approach = nullptr);
void _combat_attack_this(Object* target, bool allowMeleeApproach = false);
void _combat_outline_on();
void _combat_outline_off();
void _combat_highlight_change();
bool _combat_is_shot_blocked(Object* sourceObj, int from, int to, Object* targetObj, int* numCrittersOnLof);
int _combat_player_knocked_out_by();
int _combat_explode_scenery(Object* a1, Object* a2);
void _combat_delete_critter(Object* obj);

// ONE FIGHT, SEVERAL FLOORS (GitHub issue 98). A fight in the original is about the floor
// the player is on. A party can be on several, and everything used to follow the one who
// changed floors last: the others got no turns, and what lived on their floor left them
// alone. With more than one player the fight takes in every floor a living player is on.
bool combatSpansFloors(); // more than one player, on the dedicated server
bool combatCoversFloor(MapElevation elevation); // the running fight has that floor's people
bool combatFloorChangeEndsFight(); // a player just changed floors: is anybody left to fight?
void _combatKillCritterOutsideCombat(Object* critter_obj, char* msg);

int combatGetTargetHighlight();
int criticalsGetValue(KillType killType, HitLocation hitLocation, CriticalEffect effect, CriticalHitDataMember dataMember);
void criticalsSetValue(KillType killType, HitLocation hitLocation, CriticalEffect effect, CriticalHitDataMember dataMember, int value);
void criticalsResetValue(KillType killType, HitLocation hitLocation, CriticalEffect effect, CriticalHitDataMember dataMember);
bool criticalsNoTimeLimits();
int unarmedGetDamage(HitMode hitMode, int* minDamagePtr, int* maxDamagePtr);
int unarmedGetBonusCriticalChance(HitMode hitMode);
int unarmedGetActionPointCost(HitMode hitMode);
bool unarmedIsPenetrating(HitMode hitMode);
HitMode unarmedGetPunchHitMode(bool isSecondary);
HitMode unarmedGetKickHitMode(bool isSecondary);
bool unarmedIsPenetrating(HitMode hitMode);
bool damageModGetBonusHthDamageFix();
bool damageModGetDisplayBonusDamage();
int combat_get_hit_location_penalty(HitLocation hitLocation);
void combat_set_hit_location_penalty(HitLocation hitLocation, int penalty);
void combat_reset_hit_location_penalty();
void combatSetFo1HitChance(bool enabled);
void combatResetFo1HitChance();
Attack* combat_get_data();

static inline bool isInCombat()
{
    return (gCombatState & COMBAT_STATE_IN_COMBAT) != 0;
}

static inline bool isUnarmedHitMode(HitMode hitMode)
{
    return hitMode == HIT_MODE_PUNCH
        || hitMode == HIT_MODE_KICK
        || (hitMode >= FIRST_ADVANCED_UNARMED_HIT_MODE && hitMode <= LAST_ADVANCED_UNARMED_HIT_MODE);
}

} // namespace fallout

#endif /* COMBAT_H */
