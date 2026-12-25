#ifndef ITEM_H
#define ITEM_H

#include <vector>

#include "art.h"
#include "art_defs.h"
#include "db.h"
#include "enums.h"
#include "obj_types.h"
#include "proto_instance.h"
#include "proto_types.h"

namespace fallout {

enum AttackType : int {
    ATTACK_TYPE_INVALID = -1,
    ATTACK_TYPE_NONE,
    ATTACK_TYPE_UNARMED,
    ATTACK_TYPE_MELEE,
    ATTACK_TYPE_THROW,
    ATTACK_TYPE_RANGED,
    ATTACK_TYPE_COUNT,
    ATTACK_TYPE_FIRST = ATTACK_TYPE_NONE
};

enum HealingItem : int {
    HEALING_ITEM_STIMPAK,
    HEALING_ITEM_SUPER_STIMPAK,
    HEALING_ITEM_HEALING_POWDER,
    HEALING_ITEM_COUNT,
    HEALING_ITEM_FIRST = HEALING_ITEM_STIMPAK
};

inline HealingItem operator++(HealingItem& e, int)
{
    HealingItem result = e;
    e = static_cast<HealingItem>(static_cast<int>(e) + 1);
    return result;
}

int itemsInit();
void itemsReset();
void itemsExit();
int itemsLoad(File* stream);
int itemsSave(File* stream);
int itemAttemptAdd(Object* owner, Object* itemToAdd, int quantity);
int itemAdd(Object* owner, Object* itemToAdd, int quantity);
int itemRemove(Object* owner, Object* itemToRemove, int quantity);
int itemRemoveWithReason(Object* owner, Object* itemToRemove, int quantity, RemoveInventoryObjectHookReason reason, Object* target = nullptr);
int itemRemoveQuietly(Object* owner, Object* itemToRemove, int quantity);
int itemMove(Object* from, Object* to, Object* item, int quantity);
int itemMoveForce(Object* from, Object* to, Object* item, int quantity);
void itemMoveAll(Object* from, Object* to);
int itemMoveAllHidden(Object* from, Object* to);
int itemDestroyAllHidden(Object* owner);
int itemDropAll(Object* critter, int tile);
char* itemGetName(Object* obj);
char* itemGetDescription(Object* obj);
ItemType itemGetType(Object* item);
MaterialType itemGetMaterial(Object* item);
int itemGetSize(Object* obj);
int itemGetWeight(Object* item);
int itemGetCost(Object* obj);
int objectGetCost(Object* obj);
int objectGetInventoryWeight(Object* obj);
bool dudeIsWeaponDisabled(Object* weapon);
FrmId itemGetInventoryFrmId(Object* obj);
Object* critterGetWeaponForHitMode(Object* critter, HitMode hitMode);
int itemGetActionPointCost(Object* obj, HitMode hitMode, bool aiming);
int itemGetQuantity(Object* obj, Object* item);
int itemIsQueued(Object* obj);
Object* itemGetQueued(Object* obj);
bool itemCanSellUsedGeiger();
Object* itemReplace(Object* owner, Object* itemToReplace, ObjectFlags flags);
// Preview the replacement after consuming one item, without changing inventory.
Object* itemReplacementAfterUse(Object* owner, Object* item);
bool itemIsHidden(Object* obj);
bool itemIsHiddenByPid(int pid);
AttackType weaponGetAttackTypeForHitMode(Object* weapon, HitMode hitMode);
Skill weaponGetSkillForHitMode(Object* weapon, HitMode hitMode);
int weaponGetSkillValue(Object* critter, HitMode hitMode);
int weaponGetDamageMinMax(Object* weapon, int* minDamagePtr, int* maxDamagePtr);
int weaponGetDamage(Object* critter, HitMode hitMode);
DamageType weaponGetDamageType(Object* critter, Object* weapon);
int weaponIsTwoHanded(Object* weapon);
AnimationType critterGetAnimationForHitMode(Object* critter, HitMode hitMode);
AnimationType weaponGetAnimationForHitMode(Object* weapon, HitMode hitMode);
int ammoGetCapacity(Object* ammoOrWeapon);
int ammoGetQuantity(Object* ammoOrWeapon);
CaliberType ammoGetCaliber(Object* ammoOrWeapon);
void ammoSetQuantity(Object* ammoOrWeapon, int quantity);
int weaponAttemptReload(Object* critter, Object* weapon);
bool weaponCanBeReloadedWith(Object* weapon, Object* ammo);
bool weaponCanBeReloadedWithReplacingAmmo(Object* weapon, Object* ammo);
int weaponReload(Object* weapon, Object* ammo);
int weaponGetRange(Object* critter, HitMode hitMode);
int weaponGetActionPointCost(Object* critter, HitMode hitMode, bool aiming);
int weaponGetMinStrengthRequired(Object* weapon);
int weaponGetCriticalFailureType(Object* weapon);
Perk weaponGetPerk(Object* weapon);
int weaponGetBurstRounds(Object* weapon);
WeaponAnimation weaponGetAnimationCode(Object* weapon);

// ►► DOES THIS CRITTER'S ART HAVE FRAMES FOR WIELDING THIS WEAPON? Asks the SAME question
// _invenWieldFunc asks before equipping (inventory.cc: buildFid + artExists), but from a
// weapon PID, so a caller can pick a weapon a critter can actually hold WITHOUT creating a
// candidate object per guess.
//
// Worth a named function because the failure it prevents is nasty and silent: a critter
// handed a weapon its frame set has no animation for does not equip it and FIGHTS UNARMED —
// looking armed to the operator while punching. A tribal body with a rifle, or the dude with
// a throwing knife (both observed in this codebase).
bool weaponArtSupportedForCritter(Object* critter, int weaponPid);
ProtoId weaponGetProjectileProtoId(Object* weapon);
ProtoId weaponGetAmmoTypeProtoId(Object* weapon);
char weaponGetSoundId(Object* weapon);
bool critterCanAim(Object* critter, HitMode hitMode);
void aimedShotOverridesReset();
void forceAimedShots(const ProtoId& protoId);
void disableAimedShots(const ProtoId& protoId);
int weaponCanBeUnloaded(Object* weapon);
Object* weaponUnload(Object* weapon);
int weaponGetPrimaryActionPointCost(Object* weapon);
int weaponGetSecondaryActionPointCost(Object* weapon);
int weaponComputeAmmoCost(const Object* obj, int* ammoQty);
bool weaponHasAmmoForAttack(const Object* weapon, HitMode hitMode);
bool weaponIsGrenade(Object* weapon);
int weaponGetDamageRadius(Object* weapon, HitMode hitMode);
int weaponGetGrenadeExplosionRadius(Object* weapon);
int weaponGetRocketExplosionRadius(Object* weapon);
int weaponGetAmmoArmorClassModifier(Object* weapon);
int weaponGetAmmoDamageResistanceModifier(Object* weapon);
int weaponGetAmmoDamageMultiplier(Object* weapon);
int weaponGetAmmoDamageDivisor(Object* weapon);
int armorGetArmorClass(Object* armor);
int armorGetDamageResistance(Object* armor, DamageType damageType);
int armorGetDamageThreshold(Object* armor, DamageType damageType);
Perk armorGetPerk(Object* armor);
CritterFrameId armorGetMaleFrameId(Object* armor);
CritterFrameId armorGetFemaleFrameId(Object* armor);
int miscItemGetMaxCharges(Object* miscItem);
int miscItemGetCharges(Object* miscItem);
int miscItemSetCharges(Object* miscItem, int charges);
int miscItemGetPowerType(Object* miscItem);
ProtoId miscItemGetPowerTypeProtoId(Object* miscItem);
bool miscItemUsesCharges(Object* obj);
UseItemResultCode miscItemUseCharged(Object* critter, Object* item);
int miscItemConsumeCharge(Object* miscItem);
int miscItemTrickleEventProcess(Object* item_obj, void* data);
bool miscItemIsOn(Object* obj);
int miscItemTurnOn(Object* item_obj);
int miscItemTurnOff(Object* item_obj);
int miscItemTurnOffFromQueue(Object* obj, void* data);
int containerGetMaxSize(Object* container);
int containerGetTotalSize(Object* container);
int ammoGetArmorClassModifier(Object* armor);
int ammoGetDamageResistanceModifier(Object* armor);
int ammoGetDamageMultiplier(Object* armor);
int ammoGetDamageDivisor(Object* armor);
UseItemResultCode drugItemTakeDrug(Object* critter_obj, Object* item_obj);
int drugItemClear(Object* obj, void* data);
int drugEffectEventProcess(Object* obj, void* data);
void drugEffectEventsEndForDeath(Object* critter);
int drugEffectEventRead(File* stream, void** dataPtr);
int drugEffectEventWrite(File* stream, void* data);
std::vector<int> drugEffectEventsGetPids();
void drugEffectEventsSetLoadedPids(const std::vector<int>& pids);
void drugEffectEventsRestorePids();
int withdrawalClear(Object* obj, void* data);
int withdrawalEventProcess(Object* obj, void* data);
int withdrawalEventRead(File* stream, void** dataPtr);
int withdrawalEventWrite(File* stream, void* data);
typedef enum LootTransferResult {
    LOOT_TRANSFER_OK,
    LOOT_TRANSFER_CAUGHT_STEALING,
    // The steal roll failed without being noticed. Upstream separated this from
    // being caught, and it matters: a failed roll must not move the item, which
    // the old two-way answer could not express.
    LOOT_TRANSFER_STEAL_FAILED,
    LOOT_TRANSFER_NO_ROOM,
} LootTransferResult;

// stealXpOverride, when given, receives the experience upstream's steal roll
// wants awarded in place of the default, or is left alone.
LootTransferResult lootTransferItem(Object* dude, Object* target, Object* item, int quantity, bool isPlanting, bool isSteal, int* stealXpOverride);
void equipmentDetach(Object* critter, Object** leftHandPtr, Object** rightHandPtr, Object** armorPtr);
void equipmentApply(Object* critter, Object* leftHand, Object* rightHand, Object* armor);
bool inventoryApCostApply(Object* critter);
// hookAlreadyChecked says the caller has already asked HOOK_INVENTORYMOVE_GROUND
// about this item, which the context menu does when it unequips before dropping.
// It suppresses the single-object asks only; a stack still asks per object, and
// the money remainder is a different object so it asks for itself.
bool itemDropStack(Object* owner, Object* item, int quantity, bool hookAlreadyChecked = false);
bool itemUseDrug(Object* user, Object* owner, Object* item, bool inventoryResident);
int itemUseFromInventory(Object* user, Object* owner, Object* item, bool inventoryResident);
void weaponUnloadIntoInventory(Object* owner, Object* item, bool inventoryResident);
int containerStoreItem(Object* critter, Object* container, Object* item, int quantityToMove, bool inventoryResident);
// replaceAmmo is upstream's fast_ammo_load reload-with-a-different-type: the
// weapon is emptied first and the packs that come out go back to the critter.
int weaponLoadAmmo(Object* critter, Object* weapon, Object* ammo, int quantityToMove, bool ammoInventoryResident, bool* firstPackConsumedPtr, bool replaceAmmo = false);
typedef enum LootOpenResult {
    LOOT_OPEN_OK,
    LOOT_OPEN_NO_STEAL, // "can't find anything to take" feedback
    LOOT_OPEN_BLOCKED, // silent refusal (closed container, script override)
} LootOpenResult;

LootOpenResult lootOpenCheck(Object* looter, Object* target, bool isSteal);
Object* lootTargetDetach(Object* target, bool isSteal, Object** item1Ptr, Object** item2Ptr, Object** armorPtr);
void lootTargetReattach(Object* target, Object* hiddenBox, Object* item1, Object* item2, Object* armor);
void lootCaughtStealingReact(Object* looter, Object* target);
bool lootTakeAll(Object* looter, Object* target);
bool lootStealExperience(Object* looter, Object* target, int stealingXp, int* xpGainedPtr);

typedef enum BarterResult {
    BARTER_RESULT_OK,
    BARTER_RESULT_TOO_HEAVY, // dude can't carry the goods
    BARTER_RESULT_NPC_TOO_HEAVY, // party member can't carry the offer
    BARTER_RESULT_BAD_OFFER, // offer not good enough
} BarterResult;

int barterReactionModifier(Object* critter);
int barterComputeValue(Object* dude, Object* npc, Object* barterTable, int barterMod, bool speakerIsPartyMember);
BarterResult barterAttemptTransaction(Object* dude, Object* offerTable, Object* npc, Object* barterTable, int barterMod, bool speakerIsPartyMember);
int itemGetTotalCaps(Object* obj);
int itemCapsAdjust(Object* obj, int amount);
int itemGetMoney(Object* obj);
int itemSetMoney(Object* obj, int amount);

bool booksGetInfo(const ProtoId& protoId, int* messageIdPtr, Skill* skillPtr);
bool explosionEmitsLight();
void weaponSetGrenadeExplosionRadius(int value);
void weaponSetRocketExplosionRadius(int value);
void explosiveAdd(const ProtoId& protoId, const ProtoId& activeProtoId, int minDamage, int maxDamage);
bool explosiveIsExplosive(const ProtoId& protoId);
bool explosiveIsActiveExplosive(const ProtoId& protoId);
bool explosiveActivate(ProtoId& protoId);
bool explosiveSetDamage(const ProtoId& protoId, int minDamage, int maxDamage);
bool explosiveGetDamage(const ProtoId& protoId, int* minDamagePtr, int* maxDamagePtr);
void explosionSettingsReset();
void explosionGetPattern(Rotation* startRotationPtr, Rotation* endRotationPtr);
void explosionSetPattern(Rotation startRotation, Rotation endRotation);
MiscFrmId explosionGetFrmId();
void explosionSetFrmId(MiscFrmId frm);
void explosionSetRadius(int radius);
DamageType explosionGetDamageType();
void explosionSetDamageType(DamageType damageType);
int explosionGetMaxTargets();
void explosionSetMaxTargets(int maxTargets);
bool itemIsHealing(const ProtoId& protoId);

// Server-only legacy migration; call after ALL player sheets and queues load.
void itemInitializePlayerAddictions();
// Also reads replicated personal state on clients; legacy/SP falls back to gvars.
bool itemIsAddictedByGvar(Object* actor, int gvar);
// A script that reads or sets one of the addiction variables means the player it is
// dealing with (gDude). False: not one of them, or not co-op; use the variable itself.
bool itemScriptGetAddiction(int gvar, int* value);
bool itemScriptSetAddiction(int gvar, int value);

} // namespace fallout

#endif /* ITEM_H */
