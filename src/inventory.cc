#include "inventory.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "actions.h"
#include "animation.h"
#include "art.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "content_config.h"
#include "critter.h"
#include "dbox.h"
#include "debug.h"
#include "dialog.h"
#include "display_monitor.h"
#include "draw.h"
#include "game.h"
#include "game_dialog.h"
#include "game_mouse.h"
#include "game_sound.h"
#include "input.h"
#include "interface.h"
#include "inventory_ui.h"
#include "interpreter_extra.h"
#include "item.h"
#include "kb.h"
#include "light.h"
#include "map.h"
#include "message.h"
#include "mouse.h"
#include "object.h"
#include "party_member.h"
#include "perk.h"
#include "platform_compat.h"
#include "pres_record.h"
#include "presenter.h"
#include "server_loop.h"
#include "server_players.h"
#include "proto.h"
#include "proto_instance.h"
#include "random.h"
#include "reaction.h"
#include "scheduler.h"
#include "scripts.h"
#include "settings.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "stat.h"
#include "svga.h"
#include "text_font.h"
#include "tile.h"
#include "window_manager.h"

namespace fallout {

// 0x519058 inven_dude
Object* _inven_dude = nullptr;

// Probably fid of armor to display in inventory dialog.
//
// 0x51905C inven_pid
ProtoId inventoryProtoId = ProtoId::Empty();

// 0x59E954 i_worn
Object* gInventoryArmor;

// 0x59E958 i_lhand
Object* gInventoryLeftHandItem;

// item2
// 0x59E968 i_rhand
Object* gInventoryRightHandItem;

// Current inventory AP cost
static constexpr int kDefaultInventoryApCost = 4;
static constexpr int kDefaultQuickPocketsApCostReduction = 2;

// Current inventory AP cost
static int inventoryApCost = kDefaultInventoryApCost;
static int inventoryDefaultApCost = kDefaultInventoryApCost;
static int quickPocketsApCostReduction = kDefaultQuickPocketsApCostReduction;

// ►► WHICH ARMOUR'S BONUSES ARE CURRENTLY ON EACH BODY, so the same suit cannot be
// taken off twice. Everything _adjust_ac does is a DELTA — armour class, every damage
// resistance and threshold, and the suit's own perk are each `bonus - old + new` — and
// none of it checks whether `old` is actually applied. perkRemoveEffect in particular
// subtracts flat, with no notion of whether the perk is held. So a second removal of a
// suit already taken off silently charges the player for it twice: Advanced Power Armor
// is +4 Strength, and a live world logged
//
//     armor perk 68 -> -1 for slot 0 (Strength now 5)
//     armor perk 68 -> -1 for slot 0 (Strength now 1)
//
// nine down to one, with the armour class and resistances quietly going the same way
// (bugs/018). Seven call sites adjust armour, and widening the perk to every player
// actor (bugs/012) let more than one of them fire for a single unequip.
//
// The ledger only ever SUPPRESSES a removal it knows is redundant. A body it has not
// seen is trusted exactly as before, so the first call on any critter, in single player
// and in both golden suites, behaves identically. Keyed by object id and dropped on a
// map load, because ids are reused when a map is torn down.
static std::unordered_map<int, int> gArmorBonusApplied; // critter id -> armour id, 0 = none

void invenArmorLedgerReset()
{
    gArmorBonusApplied.clear();
}

// 0x46E724
void inventoryResetDude()
{
    _inven_dude = gDude;
    inventoryProtoId = CritterProtoTypeId::Dude;
}

int inventoryGetInvenApCostFor(Object* critter)
{
    int quickPockets = 0;
    if (critter != nullptr) {
        quickPockets = perkGetRank(critter, PERK_QUICK_POCKETS);
    }

    return std::max(inventoryApCost - quickPocketsApCostReduction * quickPockets, 0);
}

int inventoryGetInvenApCost()
{
    return inventoryGetInvenApCostFor(gDude);
}

void inventorySetInvenApCost(int cost)
{
    inventoryApCost = std::max(cost, 0);
}

void inventoryResetInvenApCost()
{
    configGetInt(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "inventory_ap_cost", &inventoryDefaultApCost, kDefaultInventoryApCost);
    configGetInt(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "quick_pockets_ap_cost_reduction", &quickPocketsApCostReduction, kDefaultQuickPocketsApCostReduction);

    inventoryApCost = inventoryDefaultApCost;
}

// inven_set_dude
void inventorySetDude(Object* obj, const ProtoId& protoId)
{
    _inven_dude = obj;
    inventoryProtoId = protoId;
}

// TODO(CE): move to more generic location
FrmId inventoryComputeCritterFrmId(Object* critter, const ProtoId& baseProtoId, Object* rightHandItem, Object* leftHandItem, Object* armor, Hand activeHand, AnimationType anim, Rotation rotation)
{
    if (FrmId(critter).objectType() != OBJ_TYPE_CRITTER) {
        return FrmId(critter);
    }

    Proto* proto = nullptr;

    CritterFrameId inventoryFrameId = _art_vault_guy_num;
    if (protoGetProto(baseProtoId, &proto) != -1) {
        inventoryFrameId = FrmId(proto).frameId<CritterFrameId>();
    }

    if (armor != nullptr) {
        if (protoGetProto(armor, &proto) != -1 && proto != nullptr) {
            if (critterGetStat(critter, STAT_GENDER) == GENDER_FEMALE) {
                inventoryFrameId = FrmId(proto->item.data.armor.femaleFid).frameId<CritterFrameId>();
            } else {
                inventoryFrameId = FrmId(proto->item.data.armor.maleFid).frameId<CritterFrameId>();
            }

            if (inventoryFrameId == CritterFrameId::Invalid) {
                inventoryFrameId = _art_vault_guy_num;
            }
        }
    }

    WeaponAnimation animationCode = WeaponAnimation::None;
    Object* itemInHand = activeHand == HAND_RIGHT ? rightHandItem : leftHandItem;
    if (itemInHand != nullptr) {
        if (protoGetProto(itemInHand, &proto) != -1
            && proto != nullptr
            && proto->item.type == ITEM_TYPE_WEAPON) {
            animationCode = proto->item.data.weapon.animationCode;
        }
    }

    return CritterFrmId(inventoryFrameId, anim, animationCode, rotation);
}

// This function removes armor bonuses and effects granted by [oldArmor] and
// adds appropriate bonuses and effects granted by [newArmor]. Both [oldArmor]
// and [newArmor] can be NULL.
//
// 0x4715F8
void adjustCritterStatsOnArmorChange(Object* critter, Object* oldArmor, Object* newArmor)
{
    if (critter != nullptr) {
        auto it = gArmorBonusApplied.find(critter->id);
        if (it != gArmorBonusApplied.end() && oldArmor != nullptr && it->second != oldArmor->id) {
            // This suit's bonuses are not on this body: either nothing is applied, or a
            // different suit is. Taking it off again would charge for it a second time.
            if (serverDedicatedActive()) {
                fprintf(stderr, "f2_server: armor bonuses for item id=%d are not applied to"
                                " critter id=%d (applied: %d) — redundant removal ignored\n",
                    oldArmor->id, critter->id, it->second);
            }
            oldArmor = nullptr;
        }
        gArmorBonusApplied[critter->id] = newArmor != nullptr ? newArmor->id : 0;
    }

    int oldArmorClass = armorGetArmorClass(oldArmor);
    int newArmorClass = armorGetArmorClass(newArmor);
    critterAdjustBonusStat(critter, STAT_ARMOR_CLASS, std::int64_t { newArmorClass } - oldArmorClass);

    Stat damageResistanceStat = STAT_DAMAGE_RESISTANCE;
    Stat damageThresholdStat = STAT_DAMAGE_THRESHOLD;
    for (DamageType damageType = DAMAGE_TYPE_FIRST; damageType < DAMAGE_TYPE_COUNT; damageType++) {
        int oldArmorDamageResistance = armorGetDamageResistance(oldArmor, damageType);
        int newArmorDamageResistance = armorGetDamageResistance(newArmor, damageType);
        critterAdjustBonusStat(critter, damageResistanceStat, std::int64_t { newArmorDamageResistance } - oldArmorDamageResistance);

        int oldArmorDamageThreshold = armorGetDamageThreshold(oldArmor, damageType);
        int newArmorDamageThreshold = armorGetDamageThreshold(newArmor, damageType);
        critterAdjustBonusStat(critter, damageThresholdStat, std::int64_t { newArmorDamageThreshold } - oldArmorDamageThreshold);

        damageResistanceStat++;
        damageThresholdStat++;
    }

    // The armor's own perk (Powered Armor: +3 Strength and radiation resistance;
    // the advanced suits likewise). Vanilla applies it to party members only, and
    // the dude is party member zero — but a second PLAYER's body is not in the
    // party list, so an extra got the armor's class and resistances above and never
    // its perk (owner-reported: a T-51b that did not raise a friend's Strength).
    // playerActorIs is `critter == gDude` with an empty registry, so single-player
    // and the goldens evaluate exactly the condition they always did.
    if (objectIsPartyMember(critter) || playerActorIs(critter)) {
        int oldPerk = -1;
        int newPerk = -1;
        if (oldArmor != nullptr) {
            Perk perk = armorGetPerk(oldArmor);
            oldPerk = static_cast<int>(perk);
            perkRemoveEffect(critter, perk);
        }

        if (newArmor != nullptr) {
            Perk perk = armorGetPerk(newArmor);
            newPerk = static_cast<int>(perk);
            perkAddEffect(critter, perk);
        }

        if (serverDedicatedActive() && playerActorIs(critter)) {
            fprintf(stderr, "f2_server: armor perk %d -> %d for slot %d (Strength now %d)\n",
                oldPerk, newPerk, playerActorSlotOf(critter), critterGetStat(critter, STAT_STRENGTH));
        }
    }
}

// 0x471B70
Object* critterGetItem2(Object* critter)
{
    int i;
    Inventory* inventory;
    Object* item;

    if (gInventoryRightHandItem != nullptr && critter == _inven_dude) {
        return gInventoryRightHandItem;
    }

    inventory = &(critter->data.inventory);
    for (i = 0; i < inventory->length; i++) {
        item = inventory->items[i].item;
        if (item->flags & OBJECT_IN_RIGHT_HAND) {
            return item;
        }
    }

    return nullptr;
}

// 0x471BBC
Object* critterGetItem1(Object* critter)
{
    int i;
    Inventory* inventory;
    Object* item;

    if (gInventoryLeftHandItem != nullptr && critter == _inven_dude) {
        return gInventoryLeftHandItem;
    }

    inventory = &(critter->data.inventory);
    for (i = 0; i < inventory->length; i++) {
        item = inventory->items[i].item;
        if (item->flags & OBJECT_IN_LEFT_HAND) {
            return item;
        }
    }

    return nullptr;
}

// 0x471C08
Object* critterGetArmor(Object* critter)
{
    int i;
    Inventory* inventory;
    Object* item;

    if (gInventoryArmor != nullptr && critter == _inven_dude) {
        return gInventoryArmor;
    }

    inventory = &(critter->data.inventory);
    for (i = 0; i < inventory->length; i++) {
        item = inventory->items[i].item;
        if (item->flags & OBJECT_WORN) {
            return item;
        }
    }

    return nullptr;
}

// Critter inventories are displayed without equipped items in almost all cases.  This is accomplished by
// temporarily removing them when inventory is viewed.
int critterEquippedWeight(const CritterEquipped& equipped)
{
    int weight = 0;
    if (equipped.leftHand != nullptr) {
        weight += itemGetWeight(equipped.leftHand);
    }
    if (equipped.rightHand != nullptr && equipped.rightHand != equipped.leftHand) {
        weight += itemGetWeight(equipped.rightHand);
    }
    if (equipped.armor != nullptr) {
        weight += itemGetWeight(equipped.armor);
    }
    return weight;
}

CritterEquipped critterStripEquipped(Object* critter)
{
    CritterEquipped equipped;
    Inventory* inv = &critter->data.inventory;
    for (int i = 0; i < inv->length; i++) {
        Object* item = inv->items[i].item;
        if ((item->flags & OBJECT_IN_LEFT_HAND) != OBJECT_NONE) {
            if ((item->flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
                equipped.rightHand = item;
            }
            equipped.leftHand = item;
        } else if ((item->flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
            equipped.rightHand = item;
        } else if ((item->flags & OBJECT_WORN) != OBJECT_NONE) {
            equipped.armor = item;
        }
    }
    equipped.weight = critterEquippedWeight(equipped);
    if (equipped.leftHand != nullptr) {
        itemRemoveWithReason(critter, equipped.leftHand, 1, RemoveInventoryObjectHookReason::LeftHandEquipped);
    }
    if (equipped.rightHand != nullptr && equipped.rightHand != equipped.leftHand) {
        itemRemoveWithReason(critter, equipped.rightHand, 1, RemoveInventoryObjectHookReason::RightHandEquipped);
    }
    if (equipped.armor != nullptr) {
        itemRemoveWithReason(critter, equipped.armor, 1, RemoveInventoryObjectHookReason::ArmorEquipped);
    }
    return equipped;
}

void critterRestoreEquipped(Object* critter, CritterEquipped& equipped)
{
    if (equipped.leftHand != nullptr) {
        equipped.leftHand->flags |= OBJECT_IN_LEFT_HAND;
        if (equipped.leftHand == equipped.rightHand) equipped.leftHand->flags |= OBJECT_IN_RIGHT_HAND;
        itemAdd(critter, equipped.leftHand, 1);
    }
    if (equipped.rightHand != nullptr && equipped.rightHand != equipped.leftHand) {
        equipped.rightHand->flags |= OBJECT_IN_RIGHT_HAND;
        itemAdd(critter, equipped.rightHand, 1);
    }
    if (equipped.armor != nullptr) {
        equipped.armor->flags |= OBJECT_WORN;
        itemAdd(critter, equipped.armor, 1);
    }
    equipped = {};
}

// 0x471CA0
Object* objectGetCarriedObjectByProtoId(Object* obj, const ProtoId& protoId)
{
    Inventory* inventory = &(obj->data.inventory);

    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (ProtoId(inventoryItem->item) == protoId) {
            return inventoryItem->item;
        }

        Object* found = objectGetCarriedObjectByProtoId(inventoryItem->item, protoId);
        if (found != nullptr) {
            return found;
        }
    }

    return nullptr;
}

// 0x471CDC
int objectGetCarriedQuantityByProtoId(Object* object, const ProtoId& protoId)
{
    int quantity = 0;

    Inventory* inventory = &(object->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (ProtoId(inventoryItem->item) == protoId) {
            quantity += inventoryItem->quantity;
        }

        quantity += objectGetCarriedQuantityByProtoId(inventoryItem->item, protoId);
    }

    return quantity;
}

// Finds next item of given [itemType] (can be -1 which means any type of
// item).
//
// The [index] is used to control where to continue the search from, -1 - from
// the beginning.
//
// 0x472698
Object* inventoryFindByType(Object* obj, ItemType itemType, int* indexPtr)
{
    int dummy = -1;
    if (indexPtr == nullptr) {
        indexPtr = &dummy;
    }

    *indexPtr += 1;

    Inventory* inventory = &(obj->data.inventory);

    // TODO: Refactor with for loop.
    if (*indexPtr >= inventory->length) {
        return nullptr;
    }

    while (itemType != -1 && itemGetType(inventory->items[*indexPtr].item) != itemType) {
        *indexPtr += 1;

        if (*indexPtr >= inventory->length) {
            return nullptr;
        }
    }

    return inventory->items[*indexPtr].item;
}

// Searches for an item with a given id inside given obj's inventory.
//
// 0x4726EC
Object* inventoryFindById(Object* obj, int id)
{
    if (obj->id == id) {
        return obj;
    }

    Inventory* inventory = &(obj->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        Object* item = inventoryItem->item;
        if (item->id == id) {
            return item;
        }

        if (itemGetType(item) == ITEM_TYPE_CONTAINER) {
            item = inventoryFindById(item, id);
            if (item != nullptr) {
                return item;
            }
        }
    }

    return nullptr;
}

// Returns inventory item at a given index.
//
// 0x472740
Object* inventoryItemByIndex(Object* obj, int index)
{
    Inventory* inventory;

    inventory = &(obj->data.inventory);

    if (index < 0 || index >= inventory->length) {
        return nullptr;
    }

    return inventory->items[index].item;
}

// inven_wield
// 0x472758
int inventoryEquip(Object* critter, Object* item, Hand hand)
{
    return inventoryEquipFunc(critter, item, hand, true);
}

// 0x472768
int inventoryEquipFunc(Object* critter, Object* item, Hand handIndex, bool animate)
{
    ItemType itemType = itemGetType(item);

    InvenSlot invenSlot = itemType == ITEM_TYPE_ARMOR
        ? InvenSlot::Armor
        : (handIndex == HAND_RIGHT ? InvenSlot::RightHand : InvenSlot::LeftHand);
    if (!scriptHooks_InvenWield(critter, item, invenSlot, 1, 0)) {
        return -1;
    }

    // PRESENTATION-RECORD (weapon-draw family, PRESENTATION_RECORD_REPLAY_SPEC.md §8):
    // capture the wield's reg_anim leaves (put-away + take-out draw) in a record section
    // and ship them as EVENT_PRES_SEQ instead of the combat-only weaponTakeOut cue below.
    // Unlike explosion/damage there is NO !serverLoopActive() gate to relax here — iso is
    // enabled server-side so this animate branch already runs; the section only CAPTURES
    // its leaves. The inline authoritative state (in-hand flags / armed fid / light) still
    // executes (the section restores only RNG, which these leaves don't draw). Ship only an
    // actual weapon TAKE-OUT (recordedDraw); armor / unarmed swaps abort the section — their
    // fid rides OBJECT_DELTA, so shipping would double-apply on the viewer. The section must
    // wrap reg_anim_begin (it records SEQ_BEGIN), so the mid-function -1 returns abort it.
    // Actor = the wielder, so the viewer glues the draw behind any approach glide. Inert
    // (recording=false) in the client/golden binary → goldens byte-identical.
    bool recording = animate && !isoIsDisabled() && presRecordEnabled();
    bool recordedDraw = false;
    if (recording) {
        presRecordSectionBegin();
    }

    if (animate) {
        if (!isoIsDisabled()) {
            reg_anim_begin(ANIMATION_REQUEST_RESERVED);
        }
    }

    if (itemType == ITEM_TYPE_ARMOR) {
        Object* armor = critterGetArmor(critter);
        if (armor != nullptr) {
            armor->flags &= ~OBJECT_WORN;
        }

        item->flags |= OBJECT_WORN;

        CritterFrameId baseFrameId;
        if (critterGetStat(critter, STAT_GENDER) == GENDER_FEMALE) {
            baseFrameId = armorGetFemaleFrameId(item);
        } else {
            baseFrameId = armorGetMaleFrameId(item);
        }

        if (baseFrameId == CritterFrameId::Invalid) {
            baseFrameId = CritterFrameId::First;
        }

        if (critter == gDude) {
            if (!isoIsDisabled()) {
                const CritterFrmId frmId = CritterFrmId(baseFrameId, ANIM_STAND, FrmId(critter).weaponAnimation(), critter->rotation + 1);
                animationRegisterSetFrmId(critter, frmId, 0);
            }
        } else {
            adjustCritterStatsOnArmorChange(critter, armor, item);
        }
    } else {
        Hand hand;
        if (critter == gDude) {
            hand = interfaceGetCurrentHand();
        } else {
            hand = HAND_RIGHT;
        }

        // ►►►► THE GATE BELOW IS A WEAPON QUESTION, AND ONLY A WEAPON HAS THE FIELDS IT
        // READS. weaponGetAnimationCode reads proto->item.data.weapon.animationCode — the
        // FIRST INT OF A UNION. On a misc item that is `misc.powerTypePid`, on a drug it is
        // `drug.stat[0]`; the number that comes back is not an animation code, it is
        // whatever the other arm happens to hold. A shovel (pid 289) has powerTypePid -1,
        // so this built a fid with weapon nibble 0xF, artExists said no, and the wield was
        // REFUSED — you could not put a shovel in your hand. A stimpak reads stat[0] = 7
        // and fails the same way. Vanilla gets away with it because its inventory screen
        // never calls this for a hand drop (_switch_hand just parks the item in the UI
        // slot); our co-op viewer routes every hand equip through the invwield verb, so the
        // server runs the wield for real and the garbage read became a player-visible wall.
        //
        // Vanilla's own code, further below, is the oracle: it recomputes this exact value
        // as `itemGetType(item) == ITEM_TYPE_WEAPON ? weaponGetAnimationCode(item) : 0`.
        // The guard existed; the gate simply predated it. Non-weapon = unarmed art, which
        // every critter has, so the wield proceeds and the hand slot works as it does in
        // single player. (weaponArtSupportedForCritter already refuses to read a non-weapon
        // proto for the same reason — this is that rule applied where it was missing.)
        bool itemIsWeapon = itemType == ITEM_TYPE_WEAPON;
        WeaponAnimation weaponAnimationCode = itemIsWeapon ? weaponGetAnimationCode(item) : WeaponAnimation::None;
        AnimationType hitModeAnimationCode = itemIsWeapon
            ? weaponGetAnimationForHitMode(item, HIT_MODE_RIGHT_WEAPON_PRIMARY)
            : ANIM_STAND;
        const FrmId frmId = FrmId(critter, hitModeAnimationCode, weaponAnimationCode, critter->rotation + 1);
        if (!frmId.exist()) {
            // ►►►► THIS FAILURE WAS INVISIBLE ON THE DEDICATED SERVER, and it silently
            // degrades combat: the critter does NOT equip the weapon, so it fights
            // UNARMED — no wielded weapon on any client, no draw, and punch-range
            // attacks from something the operator believes is armed. Vanilla only
            // debugPrints it, and f2_server never installs gDebugPrintProc, so the line
            // goes nowhere ([[presentation-backpressure-gap]]'s gotcha).
            //
            // The cause is ART, not logic: this critter's base body has no animation for
            // (hit-mode, weapon) — a tribal/civilian frame set with a rifle, say. Already
            // confirmed once in this codebase: it is why the check.sh combat gates fought
            // unarmed on klatoxcv (@3d5021f).
            debugPrint("\ninven_wield failed!  ERROR ERROR ERROR!");
            fprintf(stderr, "f2_server: inven_wield FAILED (art missing) critter_net=%d pid=%d "
                            "item_pid=%d fid=0x%x baseFrm=%d hitAnim=%d weapAnim=%d — it will "
                            "fight UNARMED\n",
                critter->netId, critter->pid, item->pid, frmId.fid(), FrmId(critter).frameId(),
                static_cast<int>(hitModeAnimationCode), static_cast<int>(weaponAnimationCode));
            if (recording) {
                presRecordSectionAbort();
            }
            return -1;
        }

        Object* equippedItem;
        if (handIndex == HAND_RIGHT) {
            equippedItem = critterGetItem2(critter);
            item->flags |= OBJECT_IN_RIGHT_HAND;
        } else {
            equippedItem = critterGetItem1(critter);
            item->flags |= OBJECT_IN_LEFT_HAND;
        }
        if (getenv("F2_TRACE_EVENTS") != nullptr) {
            fprintf(stderr, "[wield] critter_net=%d item_pid=%d hand=%d animate=%d\n",
                critter->netId, item->pid, static_cast<int>(handIndex), animate);
        }

        Rect rect;
        if (equippedItem != nullptr) {
            equippedItem->flags &= ~OBJECT_IN_ANY_HAND;

            if (ProtoId(equippedItem) == ItemProtoTypeId::LitFlare) {
                critterRestoreLightWithoutFlare(critter);
            }
        }

        if (ProtoId(item) == ItemProtoTypeId::LitFlare) {
            int lightDistance = item->lightDistance;
            if (lightDistance < critter->lightDistance) {
                lightDistance = critter->lightDistance;
            }

            int lightIntensity = item->lightIntensity;
            if (lightIntensity < critter->lightIntensity) {
                lightIntensity = critter->lightIntensity;
            }

            objectSetLight(critter, lightDistance, lightIntensity, &rect);
            presenter()->worldInvalidateRect(&rect, gElevation);
        }

        // SFALL: Fix for "Unlimited Ammo" exploit: one item of a stack is
        // wielded, the rest stays in the inventory. A whole stack in hand
        // (from `wield_obj_critter`, a party member's equipping) shared one
        // weapon's ammo.
        ObjectFlags handFlags = item->flags & OBJECT_IN_ANY_HAND;
        bool removed = itemRemoveWithReason(critter, item, 1, RemoveInventoryObjectHookReason::WieldStack, nullptr) == 0;

        Object* stackInHand = handIndex == HAND_RIGHT ? critterGetItem2(critter) : critterGetItem1(critter);
        if (stackInHand != nullptr) {
            stackInHand->flags &= ~OBJECT_IN_ANY_HAND;
        }

        item->flags |= handFlags;

        if (removed) {
            itemAdd(critter, item, 1);
        }

        if (itemGetType(item) == ITEM_TYPE_WEAPON) {
            weaponAnimationCode = weaponGetAnimationCode(item);
        } else {
            weaponAnimationCode = WeaponAnimation::None;
        }

        if (hand == handIndex) {
            // Server-authoritative armed fid (COMBAT_CLIENT_DESIGN.md §6, Fable review).
            // On the server the take-out below is a no-op AND _action_attack is skipped,
            // so without this the critter's fid never reflects its drawn weapon server-
            // side: a mid-fight joiner would see an unarmed pose holding a gun, and
            // put-away/swap would have no authoritative final fid. Set the armed stand
            // fid directly (same fid the vanilla non-animate branch's _dude_stand uses);
            // it rides OBJECT_DELTA, and viewers HOLD it during the draw replay. Server-
            // only (client/goldens use the animate path); combat-scoped to match the emit.
            // Register put-away and take-out from the PREVIOUS pose first.
            // Publishing the new pose before that check invents a put-away when
            // an empty-handed critter equips its first weapon.
            auto settleServerWeaponFid = [&]() {
                if (!serverLoopActive() || !isInCombat()) return;
                const FrmId armedFrmId = FrmId(critter, ANIM_STAND, weaponAnimationCode, critter->rotation + 1);
                objectSetFrmId(critter, armedFrmId, nullptr);
                objectSetFrame(critter, 0, nullptr);
                if (getenv("F2_TRACE_EVENTS") != nullptr) {
                    fprintf(stderr, "[swield-armfid] net=%d armedFid=0x%x wpnCode=%d\n",
                        critter->netId, armedFrmId.fid(), static_cast<int>(weaponAnimationCode));
                }
            };

            if (FrmId(critter).weaponAnimation() != WeaponAnimation::None) {
                if (animate) {
                    if (!isoIsDisabled()) {
                        const char* soundEffectName = sfxBuildCharName(critter, ANIM_PUT_AWAY, CharacterSoundEffect::Unused);
                        animationRegisterPlaySoundEffect(critter, soundEffectName, 0);
                        animationRegisterAnimate(critter, ANIM_PUT_AWAY, 0);
                    }
                }
            }

            if (animate && !isoIsDisabled()) {
                if (weaponAnimationCode != WeaponAnimation::None) {
                    animationRegisterTakeOutWeapon(critter, weaponAnimationCode, -1);
                    recordedDraw = true; // a real draw — ship the recorded section below
                } else {
                    const FrmId frmId = FrmId(critter, ANIM_STAND, WeaponAnimation::None, critter->rotation + 1);
                    animationRegisterSetFrmId(critter, frmId, -1);
                }
            } else {
                const FrmId frmId = FrmId(critter, ANIM_STAND, weaponAnimationCode, critter->rotation + 1);
                _dude_stand(critter, critter->rotation, frmId);
            }
            settleServerWeaponFid();
        }
    }

    if (animate) {
        if (!isoIsDisabled()) {
            int rc = reg_anim_end();
            if (recording) {
                if (recordedDraw) {
                    presRecordSectionEnd();
                    presenter()->presSeq(presRecordData(), presRecordSize(), presRecordOpCount(), critter->netId);
                } else {
                    // Armor / unarmed swap: nothing to replay (fid rides OBJECT_DELTA).
                    presRecordSectionAbort();
                }
            }
            return rc;
        }
    }

    if (recording) {
        // recording implies animate && !isoIsDisabled(), so the branch above returned;
        // this only balances the section if that invariant ever changes.
        presRecordSectionAbort();
    }
    return 0;
}

// inven_unwield
// 0x472A54
int inventoryUnequip(Object* critter_obj, Hand hand)
{
    return inventoryUnequipFunc(critter_obj, hand, true);
}

// CE: Restore a critter's own light unless a lit flare is still in either hand.
void critterRestoreLightWithoutFlare(Object* critter)
{
    Object* leftHandItem = critterGetItem1(critter);
    if (leftHandItem != nullptr && ProtoId(leftHandItem) == ItemProtoTypeId::LitFlare) {
        return;
    }

    Object* rightHandItem = critterGetItem2(critter);
    if (rightHandItem != nullptr && ProtoId(rightHandItem) == ItemProtoTypeId::LitFlare) {
        return;
    }

    int lightDistance;
    int lightIntensity;
    if (critter == gDude) {
        lightDistance = 4;
        lightIntensity = LIGHT_INTENSITY_MAX;
    } else {
        Proto* proto;
        if (protoGetProto(critter, &proto) == -1) {
            return;
        }

        lightDistance = proto->lightDistance;
        lightIntensity = proto->lightIntensity;
    }

    Rect rect;
    if (objectSetLight(critter, lightDistance, lightIntensity, &rect) == 0) {
        presenter()->worldInvalidateRect(&rect, critter->elevation);
    }
}

// Re-derive the WEAPON half of a critter's fid from what is actually in its hands.
//
// Bits 0xF000 of the fid are what the SPRITE is holding, and they are normally written by
// wield/unwield EVENTS. Any path that removes a weapon without going through those events
// leaves the sprite holding a gun that no longer exists — owner-reported after a critical
// destroyed a shotgun: "no weapon equipped, but my character is still holding some kind of
// rifle." Asking "what is in the hands NOW?" cannot go stale the way an event can.
//
// ►► And unlike _invenUnwieldFunc this needs no agreement about which hand is ACTIVE. That
// agreement is exactly what broke the first attempt at this fix: the client's interface said
// LEFT while the server registry's default said RIGHT, so `activeHand == hand` failed and the
// re-derive never ran. A post-condition ("nothing armed, so show nothing") has no such
// dependency. When both hands hold weapons the server registry supplies the active hand;
// elsewhere an already-matching fid is preserved, so this remains a safe post-condition.
void invenRederiveWeaponFid(Object* critter)
{
    if (critter == nullptr || FrmId(critter).objectType() != OBJ_TYPE_CRITTER) {
        return;
    }

    Object* leftItem = critterGetItem1(critter);
    Object* rightItem = critterGetItem2(critter);
    bool leftIsWeapon = leftItem != nullptr && itemGetType(leftItem) == ITEM_TYPE_WEAPON;
    bool rightIsWeapon = rightItem != nullptr && itemGetType(rightItem) == ITEM_TYPE_WEAPON;

    WeaponAnimation weaponAnimationCode;
    if (!leftIsWeapon && !rightIsWeapon) {
        weaponAnimationCode = WeaponAnimation::None;
    } else if (leftIsWeapon != rightIsWeapon) {
        // ONE weapon held. On the dedicated server a PLAYER's sprite shows the weapon
        // in the ACTIVE hand only (vanilla: the dude switching to an empty hand
        // stands unarmed with the gun still in the other slot). This used to arm the
        // sprite from whichever hand held the weapon — and objectDeltaScan calls this
        // every beat, so a `hand` swap to the empty hand was undone one beat later:
        // "my sprite shows a rifle out but I have my hands out" (owner, live). NPCs
        // keep the any-hand rule; vanilla's AI only ever uses the right slot anyway.
        bool weaponInLeft = leftIsWeapon;
        if (serverDedicatedActive() && playerActorIs(critter)) {
            int activeHand = serverActorActiveHand(playerActorSlotOf(critter));
            bool weaponInActiveHand = (activeHand == HAND_LEFT) == weaponInLeft;
            weaponAnimationCode = weaponInActiveHand
                ? weaponGetAnimationCode(weaponInLeft ? leftItem : rightItem)
                : WeaponAnimation::None;
        } else {
            weaponAnimationCode = weaponGetAnimationCode(weaponInLeft ? leftItem : rightItem);
        }
    } else {
        WeaponAnimation currentCode = FrmId(critter).weaponAnimation();
        WeaponAnimation leftCode = weaponGetAnimationCode(leftItem);
        WeaponAnimation rightCode = weaponGetAnimationCode(rightItem);
        if (currentCode == leftCode || currentCode == rightCode) {
            return;
        }
        if (serverDedicatedActive() && playerActorIs(critter)) {
            weaponAnimationCode = serverActorActiveHand(playerActorSlotOf(critter)) == HAND_LEFT
                ? leftCode
                : rightCode;
        } else {
            return;
        }
    }

    if (FrmId(critter).weaponAnimation() == weaponAnimationCode) {
        return;
    }

    // objectSetFrame because objectSetFid does NOT reset obj->frame, and a frame index past
    // the new art's count renders NOTHING ([[frame-index-render-gotcha]]).
    const FrmId frmId = FrmId(critter, ANIM_STAND, weaponAnimationCode, FrmId(critter).rotation());
    _dude_stand(critter, critter->rotation, frmId);
    objectSetFrame(critter, 0, nullptr);
}

// WHICH HAND IS THIS CRITTER ACTUALLY HOLDING UP? Three answers, in authority order.
//
// ►► A PLAYER ACTOR ON A DEDICATED SERVER: the per-seat registry value (`hand` verb).
// interfaceGetCurrentHand() is a STUB there (`return HAND_LEFT`, server_stubs.cc, and
// already noted as a banked gap in that file), so asking it pins every seat to the left
// hand forever. That made every RIGHT-hand unwield fail `activeHand == hand` and skip the
// fid re-derive below. Owner-reported symptom: "no weapon equipped, but my character is
// still holding some kind of rifle." It is a shared-path defect, not a co-op one; a caller
// working around it (destroying a weapon and then re-deriving the fid itself) would just
// fork this function.
//
// gDude ON A CLIENT keeps its own interface, so single-player and the goldens are
// untouched; anyone else keeps vanilla's NPCs-only-use-the-right-slot assumption.
//
// Extracted from _invenUnwieldFunc so the SCRIPT-facing readers of the active hand
// (interpreter_extra.cc: critter_inven_obj, inven_unwield, wield_obj_critter,
// METARULE_INVEN_UNWIELD_WHO) answer the same question the same way. They were all still
// calling the stub directly, which is what let an NCR guard keep seeing a holstered gun.
int invenActiveHandFor(Object* critter)
{
    if (serverDedicatedActive() && playerActorIs(critter)) {
        return serverActorActiveHand(playerActorSlotOf(critter));
    }
    if (critter == gDude) {
        return interfaceGetCurrentHand();
    }
    return HAND_RIGHT; // NPC's only ever use right slot
}

// 0x472A64
int inventoryUnequipFunc(Object* critter, Hand hand, bool animate)
{
    Object* item;

    // The ACTIVE hand decides whether this unwield touches the fid at all: only the active
    // hand's weapon is on the SPRITE (fid bits 0xF000).
    int activeHand = invenActiveHandFor(critter);

    if (hand) {
        item = critterGetItem2(critter);
    } else {
        item = critterGetItem1(critter);
    }

    // Notify scripts before mutating the OBJECT_IN_ANY_HAND flag..
    if (item != nullptr) {
        InvenSlot invenSlot = hand == HAND_RIGHT ? InvenSlot::RightHand : InvenSlot::LeftHand;
        if (!scriptHooks_InvenWield(critter, item, invenSlot, 0, 0)) {
            return -1;
        }
    }

    if (item) {
        item->flags &= ~OBJECT_IN_ANY_HAND;

        // CE: Restore light when unwielding a lit flare.
        if (ProtoId(item) == ItemProtoTypeId::LitFlare) {
            critterRestoreLightWithoutFlare(critter);
        }
    }

    if (activeHand == hand && (FrmId(critter).weaponAnimation() != WeaponAnimation::None)) {
        if (animate && !isoIsDisabled()) {
            reg_anim_begin(ANIMATION_REQUEST_RESERVED);

            const char* sfx = sfxBuildCharName(critter, ANIM_PUT_AWAY, CharacterSoundEffect::Unused);
            animationRegisterPlaySoundEffect(critter, sfx, 0);

            animationRegisterAnimate(critter, ANIM_PUT_AWAY, 0);

            const FrmId frmId = FrmId(critter, ANIM_STAND, WeaponAnimation::None, critter->rotation + 1);
            animationRegisterSetFrmId(critter, frmId, -1);

            return reg_anim_end();
        }

        const FrmId frmId = FrmId(critter, ANIM_STAND, WeaponAnimation::None, critter->rotation + 1);
        _dude_stand(critter, critter->rotation, frmId);
    }

    return 0;
}

} // namespace fallout
