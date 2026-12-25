#ifndef ANIMATION_H
#define ANIMATION_H

#include <stddef.h>

#include "art.h"
#include "enums.h"
#include "obj_types.h"
#include "path.h"

namespace fallout {

// Signature of animation callback accepting 2 parameters.
typedef int(AnimationCallback)(void* a1, void* a2);

// Signature of animation callback accepting 3 parameters.
typedef int(AnimationCallback3)(void* a1, void* a2, void* a3);

// StraightPathNode, PathBuilderCallback and the pathfinder entry points live
// in path.h: the search is SDL-free and belongs in the core, while the rest of
// animation.cc drives presentation.

enum class AnimationMovePath {
    Normal,
    ExactAvoidingExitGrids,
};

struct AnimationMoveOptions {
    AnimationMovePath path = AnimationMovePath::Normal;
    // -1 disables the per-step AP floor.
    int minimumRemainingAp = -1;
};

void animationInit();
void animationReset();
void animationExit();
bool animationCheckCombatMode();
void animationSetCombatCheck(bool enable);
void animationResetCombatCheck();
int reg_anim_begin(AnimationRequestOptions requestOptions);
int _register_priority(int a1);
int reg_anim_clear(Object* a1);
int reg_anim_end();
int animationIsBusy(Object* a1);
// The answer to a SCRIPT's anim_busy. The same as animationIsBusy on a client; on the
// dedicated server, "is a walk of this object still under way" (bugs/068).
int animationIsBusyForScript(Object* a1);
// animationIsBusy minus the sequences registered INSIGNIFICANT, i.e. the idle fidget.
// For the co-op viewer's out-of-combat input gate (issue 15).
int animationIsBusyIgnoringFidgets(Object* a1);
// Diagnostic twin of animationIsBusy: writes the sequences that count as busy for
// `obj` (sequence, slot, kind, anim) into `out`. Empty string when nothing does.
void animationDescribeBusy(Object* obj, char* out, size_t cap);
int animationRegisterMoveToObject(Object* owner, Object* destination, int actionPoints, int delay);
int animationRegisterRunToObject(Object* owner, Object* destination, int actionPoints, int delay);
int animationRegisterMoveToTile(Object* owner, int tile, MapElevation elevation, int actionPoints, int delay, AnimationMoveOptions options = {});
int animationRegisterRunToTile(Object* owner, int tile, MapElevation elevation, int actionPoints, int delay);
int animationRegisterMoveToTileStraight(Object* object, int tile, MapElevation elevation, AnimationType anim, int delay);
int animationRegisterMoveToTileStraightAndWaitForComplete(Object* owner, int tile, MapElevation elev, AnimationType anim, int delay);
int animationRegisterAnimate(Object* owner, AnimationType anim, int delay);
int animationRegisterAnimateReversed(Object* owner, AnimationType anim, int delay);
int animationRegisterAnimateAndHide(Object* owner, AnimationType anim, int delay);
int animationRegisterRotateToTile(Object* owner, int tile);
int animationRegisterRotateClockwise(Object* owner);
int animationRegisterRotateCounterClockwise(Object* owner);
int animationRegisterHideObject(Object* object);
int animationRegisterHideObjectForced(Object* object);
int animationRegisterCallback(void* a1, void* a2, AnimationCallback* proc, int delay);
int animationRegisterCallback3(void* a1, void* a2, void* a3, AnimationCallback3* proc, int delay);
int animationRegisterCallbackForced(void* a1, void* a2, AnimationCallback* proc, int delay);
int animationRegisterSetFlag(Object* object, ObjectFlags flag, int delay);
int animationRegisterUnsetFlag(Object* object, ObjectFlags flag, int delay);
int animationRegisterSetFrmId(Object* owner, const FrmId& frmId, int delay);
int animationRegisterTakeOutWeapon(Object* owner, WeaponAnimation weaponAnimationCode, int delay);
int animationRegisterSetLightDistance(Object* owner, int lightDistance, int delay);
int animationRegisterToggleOutline(Object* object, bool outline, int delay);
int animationRegisterPlaySoundEffect(Object* owner, const char* soundEffectName, int delay);
int animationRegisterAnimateForever(Object* owner, AnimationType anim, int delay);
int animationRegisterPing(AnimationRequestOptions requestOptions, int delay);
int _make_path(Object* object, int from, int to, unsigned char* rotations, int requireEmptyDest);
void _object_animate();
int dudeMoveGetReservedActionPoints();
int dudeMoveGetReservedStepLimit(int actionPoints);
int dudeMoveGetLandingTile(int tile, int actionPoints, int* stepsPtr, int* actionPointsSpentPtr);
int _check_move(int* actionPointsPtr);
int _dude_move(int actionPoints);
int _dude_run(int actionPoints);
void _dude_fidget();
void _dude_stand(Object* obj, Rotation rotation, const FrmId& frmId);
void _dude_standup(Object* a1, int waitForNetId = 0);
void animationStop();

int animationRegisterSetLightIntensity(Object* owner, int lightDistance, int lightIntensity, int delay);

} // namespace fallout

#endif /* ANIMATION_H */
