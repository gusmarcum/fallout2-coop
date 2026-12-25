#ifndef ACTIONS_H
#define ACTIONS_H

#include "combat_defs.h"
#include "enums.h"
#include "map_defs.h"
#include "obj_types.h"

namespace fallout {

extern Rotation rotation;

int _action_attack(Attack* attack);
int _action_use_an_item_on_object(Object* user, Object* targetObj, Object* item);
int actionUseItemOnObjectWithApCost(Object* user, Object* targetObj, Object* item);
void actionResolveDroppedExplosive(Object* dropper);
int _action_use_an_object(Object* user, Object* targetObj);
int actionPickUp(Object* critter, Object* item);
int actionLootCritter(Object* critter, Object* target);
int _action_skill_use(Skill skill);
int actionUseSkill(Object* user, Object* target, Skill skill);
bool _is_hit_from_front(const Object* attacker, const Object* defender);
// The fall a knocked-down critter is SHOWN taking (ANIM_FALL_BACK or ANIM_FALL_FRONT),
// worked out the way _show_damage_to_object works it out, for the server to keep
// (combatNoteKnockdownFall, GitHub issue 39).
int actionKnockdownFall(Object* critter, bool hitFromFront, int knockbackDistance);
bool _can_see(Object* source, Object* target);
bool _action_explode_running();
int actionExplode(int tile, MapElevation elevation, int minDamage, int maxDamage, Object* sourceObj, bool animate);
void actionExplodeReplay(int tile, int elevation, Attack* attack);
// Presentation record/replay seam for the _show_death callback (POC,
// PRESENTATION_RECORD_REPLAY_SPEC.md). ...CallbackPtr = the pointer the server
// recorder matches to defunctionalize the registration; ...ReplayShowDeath = the
// viewer registering the real _show_death from a decoded CALL{SHOW_DEATH} op.
// The STATE half of _show_death (drop inventory to the floor for the two
// ANNIHILATION deaths, anim 30/31). Exported because the seam splits it from the
// presentation half: the viewer replays _show_death but must NOT run this, and
// the dedicated server never runs _show_death at all, so it calls this directly.
void actionDeathDropItems(Object* obj, int anim);

void* actionShowDeathCallbackPtr();

// See server_anim.cc's state-bearing-callback allowlist.
void* actionTalkToCallbackPtr();
// The forced reach check (_is_next_to) that guards an approach's outcome; the server
// recorder judges it after the approach walk (server_anim.cc, GitHub issue 13).
void* actionIsNextToCallbackPtr();
void actionPresReplayShowDeath(Object* obj, int anim);
// Recorder-match pointer for the ranged projectile-hide callback, folded into
// PRES_OP_HIDE_FORCED (no dedicated tag) — see actions.cc.
void* actionHideProjectileCallbackPtr();
// Headless mirror of _action_ranged's inline thrown-weapon consumption, applied
// authoritatively from the server's _combat_apply_attack_results — see actions.cc.
void actionThrowConsumeHeadless(Attack* attack);
int actionTalk(Object* obj, Object* critter);
void actionDamage(int tile, MapElevation elevation, int minDamage, int maxDamage, DamageType damageType, bool animated, bool bypassArmor);
bool actionCheckPush(Object* obj, Object* target);
int actionPush(Object* obj, Object* target);
int _action_can_talk_to(Object* obj, Object* critter);
int _knockback_dest_tile(Object* obj, int maxDistance, Rotation rotation);
void _combat_apply_knockback(Attack* attack);
// Split halves for the melee/ranged reorder (pacing design §8.5): compute the dests
// against the pre-damage board BEFORE _apply_damage, commit (emit the MOVE) AFTER
// attackResult so the knockback delta rides after the event that reserves the victim.
// victims/dests must have capacity 1 + EXPLOSION_TARGET_COUNT.
int _combat_compute_knockback(Attack* attack, Object** victims, int* dests);
void _combat_commit_knockback(Object** victims, const int* dests, int count);

} // namespace fallout

#endif /* ACTIONS_H */
