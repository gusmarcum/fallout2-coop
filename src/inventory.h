#ifndef INVENTORY_H
#define INVENTORY_H

#include <functional>

#include "animation.h"
#include "art.h"
#include "enums.h"
#include "obj_types.h"
#include "proto_types.h"

namespace fallout {

#define INVENTORY_SLOT_WIDTH 64
#define INVENTORY_SLOT_HEIGHT 48

// Extra slots per scroller added by the expanded barter/trade window.
constexpr int kExpandedBarterExtraSlots = 1;

enum Hand : int {
    // Item1 (Punch)
    HAND_LEFT,
    // Item2 (Kick)
    HAND_RIGHT,
    HAND_COUNT,
};

typedef void InventoryPrintItemDescriptionHandler(const char* string);

void inventoryResetDude();
void inventorySetDude(Object* obj, const ProtoId& protoId);
void inventoryOpen();
// Per-critter form of the configurable inventory AP cost. The no-argument
// version answers for gDude; a dedicated server has several player actors
// and no screen, so item.cc's charge point asks about a named critter.
int inventoryGetInvenApCostFor(Object* critter);
int inventoryGetInvenApCost();
void inventorySetInvenApCost(int cost);
void inventoryResetInvenApCost();
void adjustCritterStatsOnArmorChange(Object* critter, Object* oldArmor, Object* newArmor);
FrmId inventoryComputeCritterFrmId(Object* critter, const ProtoId& baseProtoId, Object* rightHandItem, Object* leftHandItem, Object* armor, Hand activeHand, AnimationType anim, Rotation rotation);
void inventoryOpenUseItemOn(Object* targetObj);
Object* critterGetItem2(Object* critter);
Object* critterGetItem1(Object* critter);
Object* critterGetArmor(Object* critter);
void critterRestoreLightWithoutFlare(Object* critter);

struct CritterEquipped {
    Object* leftHand = nullptr;
    Object* rightHand = nullptr;
    Object* armor = nullptr;
    int weight = 0;
};
CritterEquipped critterStripEquipped(Object* critter);
void critterRestoreEquipped(Object* critter, CritterEquipped& equipped);
int critterEquippedWeight(const CritterEquipped& equipped);
Object* objectGetCarriedObjectByProtoId(Object* obj, const ProtoId& protoId);
int objectGetCarriedQuantityByProtoId(Object* obj, const ProtoId& protoId);
Object* inventoryFindByType(Object* obj, ItemType itemType, int* indexPtr);
Object* inventoryFindById(Object* obj, int id);
Object* inventoryItemByIndex(Object* obj, int index);
// Makes critter equip a given item in a given hand slot with an animation.
// 0 - left hand, 1 - right hand. If item is armor, hand value is ignored.
int inventoryEquip(Object* critter, Object* item, Hand hand);
// Which hand this critter is holding up (HAND_LEFT / HAND_RIGHT). A player actor on a
// dedicated server answers from the per-seat registry (`hand` verb), gDude from its own
// interface bar, everyone else from vanilla's NPCs-use-the-right-slot rule. Use this
// anywhere the old code reached for interfaceGetCurrentHand(), which is stubbed to
// HAND_LEFT on the server and therefore wrong for every seat.
int invenActiveHandFor(Object* critter);
// Same as inven_wield but allows to wield item without animation.
int inventoryEquipFunc(Object* critter, Object* item, Hand hand, bool animate);
// Makes critter unequip an item in a given hand slot with an animation.
int inventoryUnequip(Object* critter, Hand hand);
// Recompute the fid's weapon nibble (0xF000) from the critter's CURRENT hand contents. Call
// after any path that removes a wielded weapon without going through wield/unwield, or the
// sprite keeps holding something that no longer exists. No-op when both hands are armed.
void invenRederiveWeaponFid(Object* critter);
// Same as inven_unwield but allows to unwield item without animation.
int inventoryUnequipFunc(Object* critter, Hand hand, bool animate);
int inventoryOpenLooting(Object* looter, Object* target);
int inventoryOpenStealing(Object* thief, Object* target);
void inventoryOpenTrade(int win, Object* barterer, Object* playerTable, Object* bartererTable, int barterMod);

// Park the server tick inside an OPEN trade and service the control channel
// until the driver's next barter intent lands (the barter twin of
// gameDialogSetServerPump). Returning false bails the trade.
//
// Without this the headless drain is FIXTURE-shaped, not interactive: it breaks
// the instant the intent queue runs dry, which is right for a golden that
// pre-queues every move but means a live trade closes before the player has
// touched anything. Installed by f2_server only; nullptr everywhere else, which
// is what keeps the goldens on their original break-on-empty behavior.
void barterSetServerPump(std::function<bool()> pump);

// VIEWER-side trade window: render the mirrored tables the barter stream built,
// and hold the screen until the server ends the trade. Not a trade -- the trade
// is the server's; this is what it looks like. See the note at the definition.
void inventoryOpenTradeViewer(Object* merchant, Object* playerTable, Object* merchantTable);

// Hooks the PLAYER-TO-PLAYER trade (client_trade.cc) installs on the viewer trade
// screen while one is open, both null otherwise: `repaint` runs after every repaint
// of the screen (it draws the status line into the dialog reply area), `canTake`
// says whether a drag may start from the OTHER side's pack (never, in a player
// trade — they have to offer it). Function pointers rather than client_trade
// calls, so this file, which f2_server links too, gains no client dependency.
void inventoryTradeViewerSetHooks(void (*repaint)(), bool (*canTake)());

// -- STEAL / PICKPOCKET / PLANT, server-authoritative (co-op) ---------------
// The dedicated server owns the steal screen the way it owns a trade: it runs
// the session, rolls the Steal skill for every transfer, and parks the tick
// while the thief works. See stealSessionRun's definition for the whole shape.

// Run a steal session on the server. Called from the dedicated server's
// SCRIPT_REQUEST_STEALING handler; blocks (pumping the control channel) until
// the thief closes the screen, is caught, or the pump bails.
void stealSessionRun(Object* thief, Object* target);

// Park the server tick inside an OPEN steal screen and service the control
// channel until the thief's next intent lands (the steal twin of
// barterSetServerPump). Returning false bails the session. Installed by
// f2_server only; nullptr everywhere else.
void stealSetServerPump(std::function<bool()> pump);

// Is a steal session live right now, and who is in it? The trust boundary for
// the stake/splant/sdone verbs: a steal verb is meaningless (and must be
// refused) outside a session the sender's own actor is driving.
bool stealSessionActive();
Object* stealSessionThief();
Object* stealSessionTarget();

// VIEWER-side steal screen: render the vanilla loot/steal window anchored on
// the THIEF (so every player watches the same pockets being emptied, which is
// the point), with transfers rerouted to the steal verbs for the thief and
// refused for everyone else.
void inventoryOpenStealingViewer(Object* thief, Object* target);
// Forget which armour's bonuses are applied to whom (bugs/018). Called on a server map
// load: object ids are reused once a map is torn down, so a stale entry could suppress a
// real unequip on whatever inherits the id.
void invenArmorLedgerReset();
int inventorySetTimer(Object* item);
int inventoryGetWindow();
void inventoryDisplayStats();
void inventoryRedraw(int redrawSide);
Object* inventoryGetTargetObject();
int inventoryUnwieldSlot(Object* critter, InvenSlot slot);

} // namespace fallout

#endif /* INVENTORY_H */
