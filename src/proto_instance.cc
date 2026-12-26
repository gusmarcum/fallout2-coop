#include "proto_instance.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include <unordered_map>

#include "animation.h"
#include "animation_defs.h"
#include "art.h"
#include "color.h"
#include "combat.h"
#include "combat_ap.h"
#include "server_players.h"
#include "server_script_rules.h" // ServerPlayerScript
#include "critter.h"
#include "debug.h"
#include "display_monitor.h"
#include "game.h"
#include "game_dialog.h"
#include "game_sound.h"
#include "game_vars.h"
#include "geometry.h"
#include "interface.h"
#include "interpreter_extra.h"
#include "inventory.h"
#include "item.h"
#include "map.h"
#include "memory.h"
#include "message.h"
#include "msg_channel.h"
#include "object.h"
#include "object_delta.h" // objectDeltaNotePresentedFrame — suppress door/container frame double-stream
#include "palette.h"
#include "party_member.h"
#include "perk.h"
#include "platform_compat.h"
#include "pres_record.h" // presRecord* — record the door slide as a presentation sequence
#include "presenter.h"
#include "proto.h"
#include "queue.h"
#include "random.h"
#include "scripts.h"
#include "server_loop.h"
#include "sfall_script_hooks.h"
#include "sim_clock.h" // simClockNow — the per-beat scripted-door ledger (bugs/015)
#include "skill.h"
#include "stat.h"
#include "string_utils.h"
#include "tile.h"
#include "worldmap.h"

namespace fallout {

// ►►►► LOOKING IS PRIVATE. This bridge used to call the BROADCAST consoleMessage, so
// every description any player read was printed on everybody's screen — owner-observed
// as "P2 inspects and the whole server is told <you see xyz with a spear 35/35>". Worse
// than noise: with Awareness the line carries the target's exact HP and weapon, so one
// player's perk silently leaked its intel to seats that had not earned it.
//
// consoleMessageFor(0, …) IS the old broadcast, byte-for-byte (presenter_network special-
// cases address 0), so every OTHER user of this bridge — the inventory's description
// callback, single player, the golden probes — is unchanged. Only the paths that open a
// PresenterNarrationScope below become per-seat.
static void presenterConsoleMessageBridge(const char* string)
{
    presenter()->consoleMessageFor(presenterNarrationAddress(), string);
}

static bool objectGetInvenSlot(Object* critter, Object* item, InvenSlot* slot);
static int _obj_remove_from_inven(Object* critter, Object* item, bool runInvenWieldHook = true);
static UseItemResultCode _obj_use_book(Object* item);
static UseItemResultCode _obj_use_flare(Object* critter, Object* item);
static UseItemResultCode _obj_use_radio(Object* item);
static UseItemResultCode _obj_use_explosive(Object* explosive);
static UseItemResultCode _obj_use_power_on_car(Object* ammo);
static UseItemResultCode _obj_use_misc_item(Object* item);
static int _protinstTestDroppedExplosive(Object* explosiveItem);
static UseItemResultCode _protinst_default_use_item(Object* user, Object* targetObj, Object* item);
static int scriptExecProcWithObjects(int sid, Object* source, Object* target, ScriptProc proc);
static int useLadderDown(Object* user, Object* ladder);
static int useLadderUp(Object* user, Object* ladder);
static int useStairs(Object* user, Object* stairs);
static int _set_door_state_open(Object* door, Object* obj2);
static int _set_door_state_closed(Object* door, Object* obj2);
static int _check_door_state(Object* door, Object* obj2);
static bool _obj_is_portal(Object* obj);
static bool _obj_is_lockable(Object* obj);
static int objectOpenClose(Object* obj);
static bool objectIsJammed(Object* obj);

// Accessed but not really used
//
//  0x49A990
static MessageListItem stru_49A990;

// set script objects and return scriptOverrides value (if the script still exists)
static int scriptExecProcWithObjects(int sid, Object* source, Object* target, ScriptProc proc)
{
    scriptSetObjects(sid, source, target);
    scriptExecProc(sid, proc);

    // subtle: some scripts delete themselves (and the object) during execution, so we handle them carefully afterward

    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        return -1;
    }

    return script->scriptOverrides;
}

// 0x49A9A0
int objectGetSid(Object* object, int* sidPtr)
{
    *sidPtr = object->sid;
    if (*sidPtr == -1) {
        return -1;
    }

    return 0;
}

// 0x49A9B4
int objectSetScriptFromProto(Object* object, int* sidPtr)
{
    *sidPtr = -1;

    const ProtoId protoId = object;
    Proto* proto;
    if (protoGetProto(protoId, &proto) == -1) {
        return -1;
    }

    int sid;
    ObjectType objectType = protoId.objectType();
    if (objectType < OBJ_TYPE_TILE) {
        sid = proto->sid;
    } else if (objectType == OBJ_TYPE_TILE) {
        sid = proto->tile.sid;
    } else if (objectType == OBJ_TYPE_MISC) {
        sid = -1;
    } else {
        assert(false && "Should be unreachable");
    }

    if (sid == -1) {
        return -1;
    }

    ScriptType scriptType = scriptTypeFromSid(sid);
    if (scriptAdd(sidPtr, scriptType) == -1) {
        return -1;
    }

    Script* script;
    if (scriptGetScript(*sidPtr, &script) == -1) {
        return -1;
    }

    script->index = scriptIdFromSid(sid);

    if (objectType == OBJ_TYPE_CRITTER) {
        object->scriptIndex = script->index;
    }

    if (scriptType == SCRIPT_TYPE_SPATIAL) {
        script->sp.built_tile = builtTileCreate(object->tile, object->elevation);
        script->sp.radius = 3;
    }

    if (object->id == -1) {
        object->id = scriptsNewObjectId();
    }

    script->ownerId = object->id;
    script->owner = object;

    _scr_find_str_run_info(scriptIdFromSid(sid), &(script->field_50), *sidPtr);

    return 0;
}

// 0x49AAC0 obj_new_sid_inst
int objectSetScript(Object* obj, ScriptType scriptType, int scriptIndex)
{
    if (scriptIndex == -1) {
        return -1;
    }

    int sid;
    if (scriptAdd(&sid, scriptType) == -1) {
        return -1;
    }

    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        return -1;
    }

    script->index = scriptIndex;
    if (scriptType == SCRIPT_TYPE_SPATIAL) {
        script->sp.built_tile = builtTileCreate(obj->tile, obj->elevation);
        script->sp.radius = 3;
    }

    obj->sid = sid;

    obj->id = scriptsNewObjectId();
    script->ownerId = obj->id;

    script->owner = obj;

    _scr_find_str_run_info(scriptIndex & 0xFFFFFF, &(script->field_50), sid);

    if (ProtoId(obj).objectType() == OBJ_TYPE_CRITTER) {
        obj->scriptIndex = script->index;
    }

    return 0;
}

// 0x49AC3C
int objectLookAt(Object* critter, Object* target)
{
    // Address the description to whoever looked (see presenterConsoleMessageBridge).
    // netId 0 — single player, a scripted critter, an actor with no wire identity —
    // means broadcast, which is the pre-existing behavior verbatim.
    PresenterNarrationScope narration(critter != nullptr ? critter->netId : 0);
    return objectLookAtFunc(critter, target, presenterConsoleMessageBridge);
}

// 0x49AC4C
int objectLookAtFunc(Object* critter, Object* target, void (*fn)(const char* string))
{
    if (critterIsDead(critter)) {
        return -1;
    }

    if (FrmId(target).objectType() == OBJ_TYPE_TILE) {
        return -1;
    }

    Proto* proto;
    if (protoGetProto(target, &proto) == -1) {
        return -1;
    }

    bool scriptOverrides = false;

    if (target->sid != -1) {
        int scriptProcResult = scriptExecProcWithObjects(target->sid, critter, target, SCRIPT_PROC_LOOK_AT);
        if (scriptProcResult == -1) {
            return -1;
        }

        scriptOverrides = scriptProcResult != 0;
    }

    if (!scriptOverrides) {
        MessageListItem messageListItem;

        if (ProtoId(target).objectType() == OBJ_TYPE_CRITTER && critterIsDead(target)) {
            messageListItem.num = 491 + randomBetween(0, 1);
        } else {
            messageListItem.num = 490;
        }

        if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
            const char* objectName = objectGetName(target);

            char formattedText[260];
            snprintf(formattedText, sizeof(formattedText), messageListItem.text, objectName);

            fn(formattedText);
        }
    }

    return -1;
}

// 0x49AD78
int objectExamine(Object* critter, Object* target)
{
    // Same as objectLookAt: the examine text, including the Awareness HP/weapon line,
    // belongs to the player who examined and to nobody else.
    PresenterNarrationScope narration(critter != nullptr ? critter->netId : 0);
    return objectExamineFunc(critter, target, presenterConsoleMessageBridge);
}

// Performs examine (reading description) action and passes resulting text
// to given callback.
//
// [critter] is a critter who's performing an action. Can be NULL.
// [fn] can be called up to three times when [target] is an ammo.
//
// 0x49AD88
int objectExamineFunc(Object* critter, Object* target, void (*fn)(const char* string))
{
    if (critterIsDead(critter)) {
        return -1;
    }

    if (FrmId(target).objectType() == OBJ_TYPE_TILE) {
        return -1;
    }

    bool scriptOverrides = false;
    if (target->sid != -1) {
        int scriptProcResult = scriptExecProcWithObjects(target->sid, critter, target, SCRIPT_PROC_DESCRIPTION);
        if (scriptProcResult == -1) {
            return -1;
        }

        scriptOverrides = scriptProcResult != 0;
    }

    if (!scriptOverrides) {
        std::string hookDescription;
        if (scriptHooks_DescriptionObject(target, hookDescription)) {
            fn(hookDescription.c_str());
        } else {
            char* description = objectGetDescription(target);
            if (description != nullptr && strcmp(description, _proto_none_str) == 0) {
                description = nullptr;
            }

            if (description == nullptr || *description == '\0') {
                MessageListItem messageListItem;
                messageListItem.num = 493;
                if (!messageListGetItem(&gProtoMessageList, &messageListItem)) {
                    debugPrint("\nError: Can't find msg num!");
                }
                fn(messageListItem.text);
            } else {
                if (ProtoId(target).objectType() != OBJ_TYPE_CRITTER || !critterIsDead(target)) {
                    fn(description);
                }
            }
        }
    }

    if (critter == nullptr || critter != gDude) {
        return 0;
    }

    char formattedText[260];

    ObjectType type = ProtoId(target).objectType();
    if (type == OBJ_TYPE_CRITTER) {
        if (target != gDude && perkGetRank(gDude, PERK_AWARENESS) && !critterIsDead(target)) {
            MessageListItem hpMessageListItem;

            if (critterGetBodyType(target) != BODY_TYPE_BIPED) {
                // It has %d/%d hps
                hpMessageListItem.num = 537;
            } else {
                // 535: He has %d/%d hps
                // 536: She has %d/%d hps
                hpMessageListItem.num = 535 + critterGetStat(target, STAT_GENDER);
            }

            Object* item2 = critterGetItem2(target);
            if (item2 != nullptr && itemGetType(item2) != ITEM_TYPE_WEAPON) {
                item2 = nullptr;
            }

            if (!messageListGetItem(&gProtoMessageList, &hpMessageListItem)) {
                debugPrint("\nError: Can't find msg num!");
                exit(1);
            }

            if (item2 != nullptr) {
                MessageListItem weaponMessageListItem;

                if (ammoGetCaliber(item2) != CALIBER_TYPE_NONE) {
                    weaponMessageListItem.num = 547; // and is wielding a %s with %d/%d shots of %s.
                } else {
                    weaponMessageListItem.num = 546; // and is wielding a %s.
                }

                if (!messageListGetItem(&gProtoMessageList, &weaponMessageListItem)) {
                    debugPrint("\nError: Can't find msg num!");
                    exit(1);
                }

                char format[80];
                snprintf(format, sizeof(format), "%s%s", hpMessageListItem.text, weaponMessageListItem.text);

                if (ammoGetCaliber(item2) != CALIBER_TYPE_NONE) {
                    const ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(item2);
                    const char* ammoName = protoGetName(ammoTypeProtoId);
                    const int ammoCapacity = ammoGetCapacity(item2);
                    const int ammoQuantity = ammoGetQuantity(item2);
                    const char* weaponName = objectGetName(item2);
                    const int maxiumHitPoints = critterGetStat(target, STAT_MAXIMUM_HIT_POINTS);
                    const int currentHitPoints = critterGetStat(target, STAT_CURRENT_HIT_POINTS);
                    snprintf(formattedText, sizeof(formattedText),
                        format,
                        currentHitPoints,
                        maxiumHitPoints,
                        weaponName,
                        ammoQuantity,
                        ammoCapacity,
                        ammoName);
                } else {
                    const char* weaponName = objectGetName(item2);
                    const int maxiumHitPoints = critterGetStat(target, STAT_MAXIMUM_HIT_POINTS);
                    const int currentHitPoints = critterGetStat(target, STAT_CURRENT_HIT_POINTS);
                    snprintf(formattedText, sizeof(formattedText),
                        format,
                        currentHitPoints,
                        maxiumHitPoints,
                        weaponName);
                }
            } else {
                MessageListItem endingMessageListItem;

                if (critterIsCrippled(target)) {
                    endingMessageListItem.num = 544; // ,
                } else {
                    endingMessageListItem.num = 545; // .
                }

                if (!messageListGetItem(&gProtoMessageList, &endingMessageListItem)) {
                    debugPrint("\nError: Can't find msg num!");
                    exit(1);
                }

                const int maxiumHitPoints = critterGetStat(target, STAT_MAXIMUM_HIT_POINTS);
                const int currentHitPoints = critterGetStat(target, STAT_CURRENT_HIT_POINTS);
                snprintf(formattedText, sizeof(formattedText), hpMessageListItem.text, currentHitPoints, maxiumHitPoints);
                stringAppend(formattedText, endingMessageListItem.text);
            }
        } else {
            int crippledMsgIdOffset = critterIsCrippled(target) ? -2 : 0;
            int healthLevel;

            const int maximumHitPoints = critterGetStat(target, STAT_MAXIMUM_HIT_POINTS);
            const int currentHitPoints = critterGetStat(target, STAT_CURRENT_HIT_POINTS);
            if (maximumHitPoints <= 0 || currentHitPoints <= 0 || critterIsDead(target)) {
                healthLevel = 0;
            } else if (currentHitPoints == maximumHitPoints) {
                healthLevel = 4;
            } else {
                healthLevel = (currentHitPoints * 3) / maximumHitPoints + 1;
            }

            MessageListItem hpMessageListItem;
            hpMessageListItem.num = 500 + healthLevel;
            if (!messageListGetItem(&gProtoMessageList, &hpMessageListItem)) {
                debugPrint("\nError: Can't find msg num!");
                exit(1);
            }

            if (healthLevel > 4) {
                // Error: lookup_val out of range
                hpMessageListItem.num = 550;
                if (!messageListGetItem(&gProtoMessageList, &hpMessageListItem)) {
                    debugPrint("\nError: Can't find msg num!");
                    exit(1);
                }

                debugPrint("%s", hpMessageListItem.text);
                return 0;
            }

            MessageListItem msg;
            if (target == gDude) {
                // You look %s
                msg.num = 520 + crippledMsgIdOffset;
                if (!messageListGetItem(&gProtoMessageList, &msg)) {
                    debugPrint("\nError: Can't find msg num!");
                    exit(1);
                }

                snprintf(formattedText, sizeof(formattedText), msg.text, hpMessageListItem.text);
            } else {
                // %s %s
                msg.num = 521 + crippledMsgIdOffset;
                if (!messageListGetItem(&gProtoMessageList, &msg)) {
                    debugPrint("\nError: Can't find msg num!");
                    exit(1);
                }

                // He/she looks: %s
                MessageListItem prefixMsg;
                prefixMsg.num = 522 + critterGetStat(target, STAT_GENDER);
                if (!messageListGetItem(&gProtoMessageList, &prefixMsg)) {
                    debugPrint("\nError: Can't find msg num!");
                    exit(1);
                }

                snprintf(formattedText, sizeof(formattedText), prefixMsg.text, hpMessageListItem.text);
            }
        }

        if (critterIsCrippled(target)) {
            const int maximumHitPoints = critterGetStat(target, STAT_MAXIMUM_HIT_POINTS);
            const int currentHitPoints = critterGetStat(target, STAT_CURRENT_HIT_POINTS);

            MessageListItem crippledMsg;
            crippledMsg.num = maximumHitPoints >= currentHitPoints ? 531 : 530;

            if (target == gDude) {
                crippledMsg.num += 2;
            }

            if (!messageListGetItem(&gProtoMessageList, &crippledMsg)) {
                debugPrint("\nError: Can't find msg num!");
                exit(1);
            }

            stringAppend(formattedText, crippledMsg.text);
        }

        fn(formattedText);
    } else if (type == OBJ_TYPE_SCENERY) {
        if (ProtoId(target) == SceneryProtoTypeId::Car) {
            MessageListItem carMessageListItem;
            carMessageListItem.num = 549; // The car is running at %d%% power.

            int car = gameGetGlobalVar(GVAR_PLAYER_GOT_CAR);
            if (car == 0) {
                carMessageListItem.num = 548; // The car doesn't look like it's working right now.
            }

            if (!messageListGetItem(&gProtoMessageList, &carMessageListItem)) {
                debugPrint("\nError: Can't find msg num!");
                exit(1);
            }

            if (car != 0) {
                snprintf(formattedText, sizeof(formattedText), carMessageListItem.text, 100 * wmCarGasAmount() / 80000);
            } else {
                stringCopy(formattedText, carMessageListItem.text);
            }

            fn(formattedText);
        }
    } else if (type == OBJ_TYPE_ITEM) {
        ItemType itemType = itemGetType(target);
        if (itemType == ITEM_TYPE_WEAPON) {
            if (ammoGetCaliber(target) != CALIBER_TYPE_NONE) {
                MessageListItem weaponMessageListItem;
                weaponMessageListItem.num = 526;

                if (!messageListGetItem(&gProtoMessageList, &weaponMessageListItem)) {
                    debugPrint("\nError: Can't find msg num!");
                    exit(1);
                }

                const ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(target);
                const char* ammoName = protoGetName(ammoTypeProtoId);
                int ammoCapacity = ammoGetCapacity(target);
                int ammoQuantity = ammoGetQuantity(target);
                snprintf(formattedText, sizeof(formattedText), weaponMessageListItem.text, ammoQuantity, ammoCapacity, ammoName);
                fn(formattedText);
            }
        } else if (itemType == ITEM_TYPE_AMMO) {
            // SFALL: Fix ammo details when examining in barter screen.
            // CE: Underlying `gameDialogRenderSupplementaryMessage` cannot
            // accumulate strings like `inventoryRenderItemDescription` does.
            char ammoFormattedText[260 * 3];
            ammoFormattedText[0] = '\0';

            MessageListItem ammoMessageListItem;
            ammoMessageListItem.num = 510;

            if (!messageListGetItem(&gProtoMessageList, &ammoMessageListItem)) {
                debugPrint("\nError: Can't find msg num!");
                exit(1);
            }

            snprintf(formattedText, sizeof(formattedText),
                ammoMessageListItem.text,
                ammoGetArmorClassModifier(target));
            if (fn == gameDialogRenderSupplementaryMessage) {
                strcat(ammoFormattedText, formattedText);
            } else {
                fn(formattedText);
            }

            ammoMessageListItem.num++;
            if (!messageListGetItem(&gProtoMessageList, &ammoMessageListItem)) {
                debugPrint("\nError: Can't find msg num!");
                exit(1);
            }

            snprintf(formattedText, sizeof(formattedText),
                ammoMessageListItem.text,
                ammoGetDamageResistanceModifier(target));
            if (fn == gameDialogRenderSupplementaryMessage) {
                strcat(ammoFormattedText, ", ");
                strcat(ammoFormattedText, formattedText);
            } else {
                fn(formattedText);
            }

            ammoMessageListItem.num++;
            if (!messageListGetItem(&gProtoMessageList, &ammoMessageListItem)) {
                debugPrint("\nError: Can't find msg num!");
                exit(1);
            }

            snprintf(formattedText, sizeof(formattedText),
                ammoMessageListItem.text,
                ammoGetDamageMultiplier(target),
                ammoGetDamageDivisor(target));
            if (fn == gameDialogRenderSupplementaryMessage) {
                strcat(ammoFormattedText, ", ");
                strcat(ammoFormattedText, formattedText);
                strcat(ammoFormattedText, ".");
                fn(ammoFormattedText);
            } else {
                fn(formattedText);
            }
        }
    }

    return 0;
}

// 0x49B650
int objectPickup(Object* critter, Object* item)
{
    bool overriden = false;

    if (critter == gDude && !scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_PICKUP, item, nullptr)) {
        return 0;
    }

    if (item->sid != -1) {
        int scriptProcResult = scriptExecProcWithObjects(item->sid, critter, item, SCRIPT_PROC_PICKUP);
        if (scriptProcResult == -1) {
            return -1;
        }

        overriden = scriptProcResult != 0;
    }

    if (!overriden) {
        int rc;
        if (ProtoId(item) == ItemProtoTypeId::Money) {
            int amount = itemGetMoney(item);
            if (amount <= 0) {
                amount = 1;
            }

            rc = itemAttemptAdd(critter, item, amount);
            if (rc == 0) {
                itemSetMoney(item, 0);
            }
        } else {
            // SFALL: Fix for NPC stuck in a loop of picking up items in combat:
            // in combat an NPC picks up the item regardless of its weight.
            if (!playerActorIs(critter) && isInCombat()) {
                rc = itemAdd(critter, item, 1);
            } else {
                rc = itemAttemptAdd(critter, item, 1);
            }
        }

        if (rc == 0) {
            Rect rect;
            _obj_disconnect(item, &rect);
            presenter()->worldInvalidateRect(&rect, item->elevation);
        } else if (!playerActorIs(critter)) {
            // SFALL: Fix for the incorrect message being displayed when the NPC
            // cannot pick up an item due to not enough space in the inventory
            // (the player's one).
            // %s cannot pick up the item.
            MessageListItem messageListItem;
            messageListItem.num = 1000;
            const char* format = "%s cannot pick up the item.";
            if (messageListGetItem(&gCeMessageList, &messageListItem)) {
                format = messageListItem.text;
            }

            char formattedMessage[160];
            snprintf(formattedMessage, sizeof(formattedMessage), format, critterGetName(critter));
            presenter()->consoleMessage(formattedMessage);
        } else {
            MessageListItem messageListItem;
            // You cannot pick up that item. You are at your maximum weight capacity.
            messageListItem.num = 905;
            if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
        }
    }

    return 0;
}

// The slot of the critter's item: in a hand or worn.
static bool objectGetInvenSlot(Object* critter, Object* item, InvenSlot* slot)
{
    if (critterGetItem2(critter) == item) {
        *slot = InvenSlot::RightHand;
        return true;
    } else if (critterGetItem1(critter) == item) {
        *slot = InvenSlot::LeftHand;
        return true;
    } else if (critterGetArmor(critter) == item) {
        *slot = InvenSlot::Armor;
        return true;
    }

    return false;
}

// 0x49B73C
static int _obj_remove_from_inven(Object* critter, Object* item, bool runInvenWieldHook)
{
    Rect updatedRect;
    FrmId frmId;
    int appearanceUpdateType = 0;
    InvenSlot slot = InvenSlot::Armor;
    bool hasSlot = objectGetInvenSlot(critter, item, &slot);

    if (hasSlot) {
        if (runInvenWieldHook) {
            scriptHooks_InvenWield(critter, item, slot, 0, 1);
        }
        if (slot == InvenSlot::RightHand) {
            if (critter != gDude || interfaceGetCurrentHand() == HAND_RIGHT) {
                frmId = FrmId(critter, WeaponAnimation::None, critter->rotation);
                objectSetFrmId(critter, frmId, &updatedRect);
                appearanceUpdateType = 2;
            } else {
                appearanceUpdateType = 1;
            }
        } else if (slot == InvenSlot::LeftHand) {
            if (critter == gDude && interfaceGetCurrentHand() == HAND_LEFT) {
                frmId = FrmId(critter, WeaponAnimation::None, critter->rotation);
                objectSetFrmId(critter, frmId, &updatedRect);
                appearanceUpdateType = 2;
            } else {
                appearanceUpdateType = 1;
            }
        } else if (slot == InvenSlot::Armor) {
            if (critter == gDude) {
                CritterFrameId defaultFrameId = CritterFrameId::First;

                Proto* proto;
                if (protoGetProto(CritterProtoTypeId::Dude, &proto) != -1) {
                    defaultFrameId = FrmId(proto).frameId<CritterFrameId>();
                }

                // That proto is the host's. A second player who drops the armor they are
                // wearing goes back to their OWN bare body (issue 28).
                if (playerActorSlotOf(critter) > 0) {
                    defaultFrameId = static_cast<CritterFrameId>(protoPlayerActorBareFrmId(critter));
                }

                const FrmId dudeFrmId = FrmId(critter);
                frmId = FrmId(defaultFrameId, dudeFrmId.animationType(), dudeFrmId.weaponAnimation(), critter->rotation);
                objectSetFrmId(critter, frmId, &updatedRect);
                appearanceUpdateType = 3;
            }
        }
    }

    int rc = itemRemove(critter, item, 1);

    if (appearanceUpdateType >= 2) {
        presenter()->worldInvalidateRect(&updatedRect, critter->elevation);
    }

    if (appearanceUpdateType <= 2 && critter == gDude) {
        presenter()->hudItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
    }

    return rc;
}

// 0x49B8B0
int objectDrop(Object* invenObj, Object* itemObj)
{
    if (itemObj == nullptr) {
        return -1;
    }

    bool scriptOverrides = false;
    ServerPlayerScript own(invenObj);
    if (own.sid() != -1) {
        int scriptProcResult = scriptExecProcWithObjects(own.sid(), itemObj, nullptr, SCRIPT_PROC_IS_DROPPING);
        if (scriptProcResult == -1) {
            return -1;
        }

        scriptOverrides = scriptProcResult != 0;
    }

    if (scriptOverrides) {
        return 0;
    }

    if (itemObj->sid != -1) {
        int scriptProcResult = scriptExecProcWithObjects(itemObj->sid, invenObj, itemObj, SCRIPT_PROC_DROP);
        if (scriptProcResult == -1) {
            return -1;
        }

        scriptOverrides = scriptProcResult != 0;
    }

    if (scriptOverrides) {
        return 0;
    }

    // SFALL: Fix for drop_obj function: the stats of the armor the player or
    // a party member wears go with it. As in sfall, HOOK_INVENWIELD runs
    // first (with the armor's stats still on), so removing the item doesn't
    // run it again.
    InvenSlot slot;
    if (objectGetInvenSlot(invenObj, itemObj, &slot)) {
        scriptHooks_InvenWield(invenObj, itemObj, slot, 0, 1);
    }

    if ((itemObj->flags & OBJECT_WORN) != OBJECT_NONE && objectIsPartyMember(invenObj)) {
        adjustCritterStatsOnArmorChange(invenObj, itemObj, nullptr);
    }

    if (_obj_remove_from_inven(invenObj, itemObj, false) == 0) {
        Object* owner = objectGetOwner(invenObj);
        if (owner == nullptr) {
            owner = invenObj;
        }

        Rect updatedRect;
        _obj_connect(itemObj, owner->tile, owner->elevation, &updatedRect);
        presenter()->worldInvalidateRect(&updatedRect, owner->elevation);
    }

    return 0;
}

// 0x49B9A0
int objectDestroy(Object* obj)
{
    if (obj == nullptr) {
        return -1;
    }

    MapElevation elev;
    Object* owner = obj->owner;
    if (owner != nullptr) {
        _obj_remove_from_inven(owner, obj);
    } else {
        elev = obj->elevation;
    }

    queueRemoveEvents(obj);

    Rect rect;
    objectDestroy(obj, &rect);

    if (owner == nullptr) {
        presenter()->worldInvalidateRect(&rect, elev);
    }

    return 0;
}

// Read a book.
//
// 0x49B9F0
static UseItemResultCode _obj_use_book(Object* book)
{
    MessageListItem messageListItem;

    int messageId = -1;
    Skill skill;

    // SFALL
    if (!booksGetInfo(book, &messageId, &skill)) {
        return USE_ITEM_RESULT_ERROR;
    }

    if (isInCombat()) {
        // You cannot do that in combat.
        messageListItem.num = 902;
        if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
            presenter()->consoleMessage(messageListItem.text);
        }

        return USE_ITEM_RESULT_OK;
    }

    int increase = (100 - skillGetValue(gDude, skill)) / 10;
    if (increase <= 0) {
        messageId = 801;
    } else {
        if (perkGetRank(gDude, PERK_COMPREHENSION)) {
            increase = (100 + perkGetComprehensionBonus()) * increase / 100;
        }

        bool increased = false;
        for (int i = 0; i < increase; i++) {
            if (skillAddForce(gDude, skill) != 0) {
                break;
            }

            increased = true;
        }

        if (!increased) {
            messageId = 801;
        }
    }

    // Reading a book is the reader's hour, not everyone's: this runs inside the acting
    // player's ServerActorScope, so gDude IS whoever opened the book.
    presenter()->screenFadeOut(gDude != nullptr ? gDude->netId : 0);

    int intelligence = critterGetStat(gDude, STAT_INTELLIGENCE);
    gameTimeAddSeconds(3600 * (11 - intelligence));

    scriptsExecMapUpdateProc();

    presenter()->screenFadeIn(gDude != nullptr ? gDude->netId : 0);

    // Co-op: what was learned is the reader's; the others are told why the clock jumped.
    int reader = 0;
    if (playerActorCount() > 1 && gDude != nullptr) {
        reader = gDude->netId;
        char line[256];
        snprintf(line, sizeof(line), "%s is reading. Time passes for everyone.", critterGetName(gDude));
        for (int slot = 0; slot < playerActorCount(); slot++) {
            Object* other = playerActorAt(slot);
            if (other != nullptr && other != gDude) {
                presenter()->consoleMessageStyled(other->netId, kMsgChannelSystem, line);
            }
        }
    }

    // You read the book.
    messageListItem.num = 800;
    if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
        presenter()->consoleMessageFor(reader, messageListItem.text);
    }

    messageListItem.num = messageId;
    if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
        presenter()->consoleMessageFor(reader, messageListItem.text);
    }

    return USE_ITEM_RESULT_REMOVE;
}

// Light a flare.
//
// 0x49BBA8
static UseItemResultCode _obj_use_flare(Object* critter, Object* flare)
{
    MessageListItem messageListItem;

    if (ProtoId(flare) != ItemProtoTypeId::Flare) {
        return USE_ITEM_RESULT_ERROR;
    }

    if ((flare->flags & OBJECT_QUEUED) != OBJECT_NONE) {
        if (critter == gDude) {
            // The flare is already lit.
            messageListItem.num = 588;
            if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
        }
    } else {
        // CE: Light one flare rather than the whole stack, which is what the singular message
        // below has always said. A stack is a single object, so lighting it in place turned every
        // flare in it into a lit flare sharing one timer; when that fired it spent one and left
        // the rest burning for good. itemRemoveWithReason() takes one off a
        // stack — _obj_copy() leaves the remainder behind and hands this pointer back as a single
        // item — and is what the inventory screen does before it reaches here.
        // Whose inventory it is, not who is using it. They are the same for every path the game
        // takes today — the backpack window lists the player's own items — but the flare's own
        // owner is the thing that has to give it up, it costs nothing to ask, and it puts the lit
        // flare back where it came from when that is a container rather than a pocket.
        Object* holder = flare->owner != nullptr ? flare->owner : critter;
        bool takenOffAStack = holder != nullptr
            && itemGetQuantity(holder, flare) > 1
            && itemRemoveWithReason(holder, flare, 1, RemoveInventoryObjectHookReason::UseObj) == 0;

        if (critter == gDude) {
            // You light the flare.
            messageListItem.num = 587;
            if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
        }

        flare->pid = ProtoId(ItemProtoTypeId::LitFlare).pid();

        objectSetLight(flare, 8, 0x10000, nullptr);
        queueAddEvent(72000, flare, nullptr, EVENT_TYPE_FLARE);

        if (takenOffAStack && itemAdd(holder, flare, 1) != 0) {
            // Nothing sensible is left to do with it, and dropping it at their feet beats
            // leaking it: it is lit, so it lights the ground the way a thrown one would.
            Object* ground = critter != nullptr ? critter : holder;
            _obj_connect(flare, ground->tile, ground->elevation, nullptr);
        }
    }

    return USE_ITEM_RESULT_OK;
}

// 0x49BC60
static UseItemResultCode _obj_use_radio(Object* item)
{
    if (item->sid == -1) {
        return USE_ITEM_RESULT_ERROR;
    }

    if (scriptExecProcWithObjects(item->sid, gDude, item, SCRIPT_PROC_USE) == -1) {
        return USE_ITEM_RESULT_ERROR;
    }

    return USE_ITEM_RESULT_OK;
}

// 0x49BCB4
// Arm an already-validated explosive with a `seconds` countdown. This is the pure
// post-modal body of _obj_use_explosive (the "You set the timer" message + activate
// + Traps/Demolition roll + queue the timed EVENT_TYPE_EXPLOSION). It is headless-
// safe: no UI, no blocking loop. Split out so the server can arm a charge over the
// wire (server_control.cc useitem_armexplosive verb) by supplying the seconds the
// viewer picked in its LOCAL SET_TIMER dial, skipping the blocking _inven_set_timer
// modal while running byte-identical arm logic. `seconds` must already be validated
// (>= 0; vanilla's dial enforces 0..180 stepped by 10).
void _obj_arm_explosive(Object* explosive, int seconds)
{
    MessageListItem messageListItem;

    // You set the timer.
    messageListItem.num = 589;
    if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
        if (playerActorCount() > 1 && gDude != nullptr) {
            // ►► CO-OP: "You set the timer" belongs to the one who set it. As a broadcast
            // it told every player that THEY had just armed a charge (GitHub issue 5).
            // The server arms under the actor's scope (server_control.cc
            // useitem_armexplosive), so gDude is the one holding the charge; the rest of
            // the party reads it in the third person, which is also the warning they need.
            presenter()->consoleMessageFor(gDude->netId, messageListItem.text);

            char line[160];
            snprintf(line, sizeof(line), "%s sets the timer.", critterGetName(gDude));
            for (int slot = 0; slot < playerActorCount(); slot++) {
                Object* other = playerActorAt(slot);
                if (other != nullptr && other != gDude) {
                    presenter()->consoleMessageFor(other->netId, line);
                }
            }
        } else {
            presenter()->consoleMessage(messageListItem.text);
        }
    }

    // SFALL
    ProtoId explosiveProtoId = explosive;
    explosiveActivate(explosiveProtoId);
    explosive->pid = explosiveProtoId.pid();

    int delay = 10 * seconds;

    Roll roll;
    if (perkHasRank(gDude, PERK_DEMOLITION_EXPERT)) {
        roll = Roll::Success;
    } else {
        roll = skillRoll(gDude, SKILL_TRAPS, 0, nullptr);
    }

    EventType eventType;
    switch (roll) {
    case Roll::CriticalFailure:
        delay = 0;
        eventType = EVENT_TYPE_EXPLOSION_FAILURE;
        break;
    case Roll::Failure:
        eventType = EVENT_TYPE_EXPLOSION_FAILURE;
        delay /= 2;
        break;
    default:
        eventType = EVENT_TYPE_EXPLOSION;
        break;
    }

    // HOOK_EXPLOSIVETIMER. Upstream added this guard to the inline body this
    // function was extracted from, so it has to arrive here or the hook stops
    // firing for every path, including the server's armexplosive verb.
    if (scriptHooks_ExplosiveTimer(explosive, 10 * seconds, eventType) == -1) {
        // Co-op: whose charge it is goes with the fuse. A save does not keep it.
        int* armedBy = (int*)internal_malloc(sizeof(*armedBy));
        if (armedBy != nullptr) {
            *armedBy = playerActorSlotOf(gDude);
        }
        queueAddEvent(delay, explosive, armedBy, eventType);
    }
}

static UseItemResultCode _obj_use_explosive(Object* explosive)
{
    MessageListItem messageListItem;

    // SFALL
    if (!explosiveIsExplosive(explosive)) {
        return USE_ITEM_RESULT_ERROR;
    }

    if ((explosive->flags & OBJECT_QUEUED) != OBJECT_NONE) {
        // The timer is already ticking.
        messageListItem.num = 590;
        if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
            presenter()->consoleMessage(messageListItem.text);
        }
    } else {
        int seconds = inventorySetTimer(explosive);
        if (seconds != -1) {
            _obj_arm_explosive(explosive, seconds);
        }
    }

    return USE_ITEM_RESULT_DROP;
}

// Recharge car with given item
// Returns -1 when car cannot be recharged with given item.
// Returns 1 when car is recharged.
//
// 0x49BDE8
static UseItemResultCode _obj_use_power_on_car(Object* item)
{
    MessageListItem messageListItem;
    int messageNum;

    memcpy(&messageListItem, &stru_49A990, sizeof(messageListItem));

    bool isEnergy = false;
    int energyDensity;

    switch (ProtoId(item).protoId<ItemProtoTypeId>()) {
    case ItemProtoTypeId::SmallEnergyCell:
        energyDensity = 16000;
        isEnergy = true;
        break;
    case ItemProtoTypeId::MicroFusionCell:
        energyDensity = 40000;
        isEnergy = true;
        break;
    default:
        break;
    }

    if (!isEnergy) {
        return USE_ITEM_RESULT_ERROR;
    }

    // SFALL: Fix for cells getting consumed even when the car is already fully
    // charged.
    UseItemResultCode rc;
    if (wmCarGasAmount() < CAR_FUEL_MAX) {
        int energy = ammoGetQuantity(item) * energyDensity;
        int capacity = ammoGetCapacity(item);

        // NOTE: that function will never return -1
        if (wmCarFillGas(energy / capacity) == -1) {
            return USE_ITEM_RESULT_ERROR;
        }

        // You charge the car with more power.
        messageNum = 595;
        rc = USE_ITEM_RESULT_REMOVE;
    } else {
        // The car is already full of power.
        messageNum = 596;
        rc = USE_ITEM_RESULT_OK;
    }

    char* text = getmsg(&gProtoMessageList, &messageListItem, messageNum);
    presenter()->consoleMessage(text);

    return rc;
}

// 0x49BE88
static UseItemResultCode _obj_use_misc_item(Object* item)
{
    if (item == nullptr) {
        return USE_ITEM_RESULT_ERROR;
    }

    switch (ProtoId(item).protoId<ItemProtoTypeId>()) {
    case ItemProtoTypeId::RamirezBoxClosed:
    case ItemProtoTypeId::RaidersMap:
    case ItemProtoTypeId::CatsPawIssue5:
    case ItemProtoTypeId::PipBoyLingualEnhancer:
    case ItemProtoTypeId::SurveyMap:
    case ItemProtoTypeId::PipBoyMedicalEnhancer:
        if (item->sid == -1) {
            return USE_ITEM_RESULT_REMOVE;
        }

        if (scriptExecProcWithObjects(item->sid, gDude, item, SCRIPT_PROC_USE) == -1) {
            return USE_ITEM_RESULT_ERROR;
        }

        return USE_ITEM_RESULT_REMOVE;
    default:
        return USE_ITEM_RESULT_ERROR;
    }
}

// 0x49BF38
// returns 0 on success, -1 on error, 1 to remove item, 2 to drop explosive
UseItemResultCode objectUseItemInternal(Object* critter, Object* item)
{
    UseItemResultCode rc;
    MessageListItem messageListItem;

    int hookResult = scriptHooks_UseItem(critter, item);
    if (hookResult != -1) {
        return static_cast<UseItemResultCode>(hookResult);
    }

    switch (itemGetType(item)) {
    case ITEM_TYPE_DRUG:
        rc = USE_ITEM_RESULT_ERROR;
        break;
    case ITEM_TYPE_WEAPON:
    case ITEM_TYPE_MISC:
        rc = _obj_use_book(item);
        if (rc != USE_ITEM_RESULT_ERROR) {
            break;
        }

        rc = _obj_use_flare(critter, item);
        if (rc == 0) {
            break;
        }

        rc = _obj_use_misc_item(item);
        if (rc != USE_ITEM_RESULT_ERROR) {
            break;
        }

        rc = _obj_use_radio(item);
        if (rc == 0) {
            break;
        }

        rc = _obj_use_explosive(item);
        if (rc == USE_ITEM_RESULT_OK || rc == USE_ITEM_RESULT_DROP) {
            break;
        }

        if (miscItemUsesCharges(item)) {
            rc = miscItemUseCharged(critter, item);
            if (rc == USE_ITEM_RESULT_OK) {
                break;
            }
        }
        // FALLTHROUGH
    default:
        // "That does nothing"
        messageListItem.num = 582;
        if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
            presenter()->consoleMessage(messageListItem.text);
        }

        rc = USE_ITEM_RESULT_ERROR;
    }

    return rc;
}

// 0x49BFE8
static int _protinstTestDroppedExplosive(Object* explosiveItem)
{
    // SFALL
    if (explosiveIsActiveExplosive(explosiveItem)) {
        Attack attack;
        attackInit(&attack, gDude, nullptr, HIT_MODE_PUNCH, HIT_LOCATION_TORSO);
        attack.attackerFlags = DAM_HIT;
        attack.tile = gDude->tile;
        _compute_explosion_on_extras(&attack, 0, 0, 1);

        int team = gDude->data.critter.combat.team;
        Object* watcher = nullptr;
        for (int index = 0; index < attack.extrasLength; index++) {
            Object* target = attack.extras[index];
            if (target != gDude
                && target->data.critter.combat.team != team
                && rollIsSuccess(statRoll(target, STAT_PERCEPTION, 0, nullptr))) {
                critterSetWhoHitMe(target, gDude);
                if (watcher == nullptr) {
                    watcher = target;
                }
            }
        }

        if (watcher != nullptr && !isInCombat()) {
            CombatStartData combat;
            combat.attacker = watcher;
            combat.defender = gDude;
            combat.actionPointsBonus = 0;
            combat.accuracyBonus = 0;
            combat.minDamage = 0;
            combat.maxDamage = 99999;
            combat.overrideAttackResults = 0;
            scriptsRequestCombat(&combat);
        }
    }
    return 0;
}

// 0x49C124
UseItemResultCode objectUseItem(Object* userObj, Object* item)
{
    UseItemResultCode rc = objectUseItemInternal(userObj, item);
    if (rc == USE_ITEM_RESULT_REMOVE || rc == USE_ITEM_RESULT_DROP) {
        Object* root = objectGetOwner(item);
        if (root != nullptr) {
            ObjectFlags flags = item->flags & OBJECT_IN_ANY_HAND;
            itemRemoveWithReason(root, item, 1, RemoveInventoryObjectHookReason::UseObj);
            Object* replacementItem = itemReplace(root, item, flags);
            if (root == gDude) {
                InterfaceItemAction leftItemAction;
                InterfaceItemAction rightItemAction;
                interfaceGetItemActions(&leftItemAction, &rightItemAction);
                if (replacementItem == nullptr) {
                    if ((flags & OBJECT_IN_LEFT_HAND) != OBJECT_NONE) {
                        leftItemAction = INTERFACE_ITEM_ACTION_DEFAULT;
                    } else if ((flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
                        rightItemAction = INTERFACE_ITEM_ACTION_DEFAULT;
                    } else {
                        leftItemAction = INTERFACE_ITEM_ACTION_DEFAULT;
                        rightItemAction = INTERFACE_ITEM_ACTION_DEFAULT;
                    }
                }
                presenter()->hudItems(false, leftItemAction, rightItemAction);
            }
        }

        if (rc == USE_ITEM_RESULT_REMOVE) {
            objectDestroy(item);
        } else if (root != nullptr) {
            Rect updatedRect;
            _obj_connect(item, root->tile, root->elevation, &updatedRect);
            presenter()->worldInvalidateRect(&updatedRect, root->elevation);
            _protinstTestDroppedExplosive(item);
        }

        rc = USE_ITEM_RESULT_OK;
    }

    scriptsExecMapUpdateProc();

    return rc;
}

// 0x49C240
static UseItemResultCode _protinst_default_use_item(Object* user, Object* targetObj, Object* item)
{
    char formattedText[90];
    MessageListItem messageListItem;

    UseItemResultCode rc;
    switch (itemGetType(item)) {
    case ITEM_TYPE_DRUG:
        if (ProtoId(targetObj).objectType() != OBJ_TYPE_CRITTER) {
            if (user == gDude) {
                // That does nothing
                messageListItem.num = 582;
                if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
                    presenter()->consoleMessage(messageListItem.text);
                }
            }
            return USE_ITEM_RESULT_ERROR;
        }

        if (critterIsDead(targetObj)) {
            // 583: To your dismay, you realize that it is already dead.
            // 584: As you reach down, you realize that it is already dead.
            // 585: Alas, you are too late.
            // 586: That won't work on the dead.
            messageListItem.num = 583 + randomBetween(0, 3);
            if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
            return USE_ITEM_RESULT_ERROR;
        }

        rc = drugItemTakeDrug(targetObj, item);

        if (user == gDude && targetObj != gDude) {
            // TODO: Looks like there is bug in this branch, message 580 will never be shown,
            // as we can only be here when target is not dude.

            // 580: You use the %s.
            // 581: You use the %s on %s.
            messageListItem.num = 580 + (targetObj != gDude);
            if (!messageListGetItem(&gProtoMessageList, &messageListItem)) {
                return USE_ITEM_RESULT_ERROR;
            }

            snprintf(formattedText, sizeof(formattedText), messageListItem.text, objectGetName(item), objectGetName(targetObj));
            presenter()->consoleMessage(formattedText);
        }

        if (targetObj == gDude) {
            presenter()->hudHitPoints(true);
        }

        return rc;
    case ITEM_TYPE_AMMO:
        // SFALL: Fix for being able to charge the car by using cells on other
        // scenery/critters.
        if (ProtoId(targetObj) == SceneryProtoTypeId::Car || ProtoId(targetObj) == ItemProtoTypeId::CarTrunk) {
            rc = _obj_use_power_on_car(item);
            if (rc == USE_ITEM_RESULT_REMOVE) {
                return USE_ITEM_RESULT_REMOVE;
            }
            if (rc == USE_ITEM_RESULT_OK) {
                return USE_ITEM_RESULT_ERROR;
            }
        }
        break;
    case ITEM_TYPE_WEAPON:
    case ITEM_TYPE_MISC:
        rc = _obj_use_flare(user, item);
        if (rc == USE_ITEM_RESULT_OK) {
            return USE_ITEM_RESULT_OK;
        }
        break;
    default:
        break;
    }

    messageListItem.num = 582;
    if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
        snprintf(formattedText, sizeof(formattedText), "%s", messageListItem.text);
        presenter()->consoleMessage(formattedText);
    }
    return USE_ITEM_RESULT_ERROR;
}

// 0x49C3CC
// returns 0 on success, -1 on error, 1 to remove item
UseItemResultCode objectUseItemOnInternal(Object* critter, Object* targetObj, Object* item)
{
    int hookResult = scriptHooks_UseItemOn(critter, targetObj, item);
    if (hookResult != -1) {
        return static_cast<UseItemResultCode>(hookResult);
    }

    int messageId = -1;
    int skillBonus = 0;
    Skill skill = SKILL_INVALID;

    switch (ProtoId(item).protoId<ItemProtoTypeId>()) {
    case ItemProtoTypeId::DoctorsBag:
        // The supplies in the Doctor's Bag run out.
        messageId = 900;
        skillBonus = 20;
        skill = SKILL_DOCTOR;
        break;
    case ItemProtoTypeId::FirstAidKit:
        // The supplies in the First Aid Kit run out.
        messageId = 901;
        skillBonus = 20;
        skill = SKILL_FIRST_AID;
        break;
    case ItemProtoTypeId::ParamedicsBag:
        // The supplies in the Paramedic's Bag run out.
        messageId = 910;
        skillBonus = 40;
        skill = SKILL_DOCTOR;
        break;
    case ItemProtoTypeId::FieldMedicsFirstAidKit:
        // The supplies in the Field Medic First Aid Kit run out.
        messageId = 911;
        skillBonus = 40;
        skill = SKILL_FIRST_AID;
        break;
    default:
        break;
    }

    if (skill == SKILL_INVALID) {
        const int itemSid = item->sid;
        if (itemSid != -1) {
            Script* itemScript;

            scriptSetObjects(itemSid, critter, targetObj);
            scriptExecProc(itemSid, SCRIPT_PROC_USE_OBJ_ON);

            if (scriptGetScript(itemSid, &itemScript) == -1) {
                return USE_ITEM_RESULT_ERROR;
            }

            if (itemScript->returnValue != 0) {
                // FO didn't have any check for return value, and it's probably not needed anyway.
                return static_cast<UseItemResultCode>(itemScript->returnValue);
            }
        }

        // Using a thing on yourself asks your own script.
        ServerPlayerScript own(critter == targetObj ? targetObj : nullptr);
        const int targetSid = critter == targetObj ? own.sid() : targetObj->sid;
        if (targetSid == -1) {
            return _protinst_default_use_item(critter, targetObj, item);
        }

        Script* targetScript;

        scriptSetObjects(targetSid, critter, item);
        scriptExecProc(targetSid, SCRIPT_PROC_USE_OBJ_ON);

        if (scriptGetScript(targetSid, &targetScript) == -1) {
            return USE_ITEM_RESULT_ERROR;
        }

        if (!targetScript->scriptOverrides) {
            return _protinst_default_use_item(critter, targetObj, item);
        }

        // FO didn't have any check for return value, and it's probably not needed anyway.
        return static_cast<UseItemResultCode>(targetScript->returnValue);
    }

    if (isInCombat()) {
        MessageListItem messageListItem;
        // You cannot do that in combat.
        messageListItem.num = 902;
        if (critter == gDude) {
            if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
        }
        return USE_ITEM_RESULT_ERROR;
    }

    if (skillUse(critter, targetObj, skill, skillBonus) != 0) {
        return USE_ITEM_RESULT_OK;
    }

    if (randomBetween(1, 10) != 1) {
        return USE_ITEM_RESULT_OK;
    }

    MessageListItem messageListItem;
    messageListItem.num = messageId;
    if (critter == gDude) {
        if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
            presenter()->consoleMessage(messageListItem.text);
        }
    }

    return USE_ITEM_RESULT_REMOVE;
}

// 0x49C5FC
UseItemResultCode objectUseItemOn(Object* user, Object* targetObj, Object* item)
{
    UseItemResultCode rc = objectUseItemOnInternal(user, targetObj, item);

    if (rc == USE_ITEM_RESULT_REMOVE) {
        if (user != nullptr) {
            ObjectFlags flags = item->flags & OBJECT_IN_ANY_HAND;
            itemRemoveWithReason(user, item, 1, RemoveInventoryObjectHookReason::UseDrugOn);

            Object* replacedItem = itemReplace(user, item, flags);

            // CE: Fix rare crash when using uninitialized action variables. The
            // following code is on par with |objectUseItem| which does not
            // crash.
            if (user == gDude) {
                InterfaceItemAction leftItemAction;
                InterfaceItemAction rightItemAction;
                interfaceGetItemActions(&leftItemAction, &rightItemAction);

                if (replacedItem == nullptr) {
                    if ((flags & OBJECT_IN_LEFT_HAND) != OBJECT_NONE) {
                        leftItemAction = INTERFACE_ITEM_ACTION_DEFAULT;
                    } else if ((flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
                        rightItemAction = INTERFACE_ITEM_ACTION_DEFAULT;
                    } else {
                        leftItemAction = INTERFACE_ITEM_ACTION_DEFAULT;
                        rightItemAction = INTERFACE_ITEM_ACTION_DEFAULT;
                    }
                }

                presenter()->hudItems(false, leftItemAction, rightItemAction);
            }
        }

        objectDestroy(item);

        rc = USE_ITEM_RESULT_OK;
    }

    scriptsExecMapUpdateProc();

    return rc;
}

// 0x49C6BC
int checkSceneryUseActionPointCost(Object* obj, Object* _)
{
    (void)_; // unused

    if (!isInCombat()) {
        return 0;
    }

    // Policy switch, combat_ap.h: charging off → using and looting world objects
    // in combat is free and never refused. One of the three charge points.
    if (!kCombatApChargeEnabled) {
        return 0;
    }

    int actionPoints = obj->data.critter.combat.ap;
    if (actionPoints >= 3) {
        obj->data.critter.combat.ap = actionPoints - 3;

        if (obj == gDude) {
            presenter()->hudActionPoints(gDude->data.critter.combat.ap, _combat_free_move);
        }

        return 0;
    }

    MessageListItem messageListItem;
    // You don't have enough action points.
    messageListItem.num = 700;

    // Generalized from `obj == gDude` to "any player actor", and ADDRESSED to that
    // actor. The old test silently gave an extra player no feedback at all in
    // co-op (they are not gDude), which is the same class of bug as every other
    // hardwired gDude comparison — see mp-actor-architecture. Addressing keeps it
    // off everyone else's log: this is a refusal, so nothing happened.
    if (playerActorIs(obj)) {
        if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
            presenter()->consoleMessageFor(obj->netId, messageListItem.text);
        }
    }

    return -1;
}

// The cave under Modoc's outhouse, in the Restoration Project. When the methane goes off
// with the party inside, that mod's rocks set GVAR_MODOC_SHITTY_DEATH and the ladder's
// script refuses every use while it is set (the original's rocks never set it). Alone,
// nobody is left to climb it. In co-op the dead can be revived, and they were stuck down
// there for good (GitHub issue 45). So once the last blast is over (no timer left on any
// of the rocks), the ladder works again.
static void modocCaveReopenLadder(Object* target)
{
    constexpr int kModocCaveLadderPid = 0x0200008B;
    constexpr int kModocCaveRocksPid = 0x02000051;

    if (!serverLoopActive() || target->pid != kModocCaveLadderPid
        || compat_strnicmp(gMapHeader.name, "MODSHIT", 7) != 0
        || gameGetGlobalVar(GVAR_MODOC_SHITTY_DEATH) == 0) {
        return;
    }

    for (Object* obj = objectFindFirstAtElevation(target->elevation); obj != nullptr; obj = objectFindNextAtElevation()) {
        if (obj->pid == kModocCaveRocksPid && queueHasEvent(obj, EVENT_TYPE_SCRIPT)) {
            return;
        }
    }

    gameSetGlobalVar(GVAR_MODOC_SHITTY_DEATH, 0);
}

// 0x49C740
int objectUse(Object* user, Object* targetObj)
{
    ObjectType type = FrmId(targetObj).objectType();
    if (user == gDude) {
        if (type != OBJ_TYPE_SCENERY) {
            return -1;
        }
    } else {
        if (type != OBJ_TYPE_SCENERY) {
            return 0;
        }
    }

    Proto* sceneryProto;
    if (protoGetProto(targetObj, &sceneryProto) == -1) {
        return -1;
    }

    if (ProtoId(targetObj).objectType() == OBJ_TYPE_SCENERY && sceneryProto->scenery.type == SCENERY_TYPE_DOOR) {
        return objectUseDoor(user, targetObj);
    }

    bool scriptOverrides = false;

    modocCaveReopenLadder(targetObj);

    // The car's script sets the story going as soon as it runs, so the others are asked
    // before that. A car it would refuse anyway (not repaired, no fuel) asks nothing.
    if (ProtoId(targetObj) == SceneryProtoTypeId::Car && playerInteractionActor() == user
        && gameGetGlobalVar(GVAR_PLAYER_GOT_CAR) != 0 && !wmCarIsOutOfGas()) {
        MapTransition transition;
        memset(&transition, 0, sizeof(transition));
        transition.map = MAP_TRANSITION;
        if (mapExitGateHolds(&transition, user, targetObj)) {
            return 0;
        }
    }

    if (targetObj->sid != -1) {
        int scriptProcResult = scriptExecProcWithObjects(targetObj->sid, user, targetObj, SCRIPT_PROC_USE);
        if (scriptProcResult == -1) {
            return -1;
        }

        scriptOverrides = scriptProcResult != 0;
    }

    if (!scriptOverrides) {
        if (ProtoId(targetObj).objectType() == OBJ_TYPE_SCENERY) {
            if (sceneryProto->scenery.type == SCENERY_TYPE_LADDER_DOWN) {
                if (useLadderDown(user, targetObj) == 0) {
                    scriptOverrides = true;
                }
            } else if (sceneryProto->scenery.type == SCENERY_TYPE_LADDER_UP) {
                if (useLadderUp(user, targetObj) == 0) {
                    scriptOverrides = true;
                }
            } else if (sceneryProto->scenery.type == SCENERY_TYPE_STAIRS) {
                if (useStairs(user, targetObj) == 0) {
                    scriptOverrides = true;
                }
            }
        }
    }

    if (!scriptOverrides) {
        if (user == gDude) {
            // You see: %s
            MessageListItem messageListItem;
            messageListItem.num = 480;
            if (!messageListGetItem(&gProtoMessageList, &messageListItem)) {
                return -1;
            }

            char formattedText[260];
            const char* name = objectGetName(targetObj);
            snprintf(formattedText, sizeof(formattedText), messageListItem.text, name);
            presenter()->consoleMessage(formattedText);
        }
    }

    scriptsExecMapUpdateProc();

    return 0;
}

// Where a ladder or a stair within the map puts its user. The player who climbed first may still
// stand there, and the next one steps off beside them (bugs/147).
static int climbArrivalTile(Object* user, int tile, MapElevation elevation)
{
    if (serverDedicatedActive() && playerActorIs(user)) {
        Object* other = _obj_blocking_at(user, tile, elevation);
        if (other != nullptr && ProtoId(other).objectType() == OBJ_TYPE_CRITTER) {
            int free = playerActorFindFreeTileNear(tile, elevation);
            if (free != -1) {
                return free;
            }
        }
    }
    return tile;
}

// 0x49C900
static int useLadderDown(Object* user, Object* ladder)
{
    int builtTile = ladder->data.scenery.ladder.destinationBuiltTile;
    if (builtTile == -1) {
        return -1;
    }

    int tile = builtTileGetTile(builtTile);
    MapElevation elevation = builtTileGetElevation(builtTile);
    if (ladder->data.scenery.ladder.destinationMap != 0) {
        MapTransition transition;
        memset(&transition, 0, sizeof(transition));

        transition.map = ladder->data.scenery.ladder.destinationMap;
        transition.elevation = elevation;
        transition.tile = tile;
        transition.rotation = builtTileGetRotation(builtTile);

        // A player's own climb may be held while the others are asked, a script's never is.
        if (playerInteractionActor() != user || !mapExitGateHolds(&transition, user)) {
            mapSetTransition(&transition);

            wmMapMarkMapEntranceState(transition.map, elevation, 1);
        }
    } else {
        Rect updatedRect;
        if (objectSetLocation(user, climbArrivalTile(user, tile, elevation), elevation, &updatedRect) == -1) {
            return -1;
        }

        presenter()->worldInvalidateRect(&updatedRect, gElevation);
    }

    return 0;
}

// 0x49C9A4
static int useLadderUp(Object* user, Object* ladder)
{
    int builtTile = ladder->data.scenery.ladder.destinationBuiltTile;
    if (builtTile == -1) {
        return -1;
    }

    int tile = builtTileGetTile(builtTile);
    MapElevation elevation = builtTileGetElevation(builtTile);
    if (ladder->data.scenery.ladder.destinationMap != 0) {
        MapTransition transition;
        memset(&transition, 0, sizeof(transition));

        transition.map = ladder->data.scenery.ladder.destinationMap;
        transition.elevation = elevation;
        transition.tile = tile;
        transition.rotation = builtTileGetRotation(builtTile);

        // A player's own climb may be held while the others are asked, a script's never is.
        if (playerInteractionActor() != user || !mapExitGateHolds(&transition, user)) {
            mapSetTransition(&transition);

            wmMapMarkMapEntranceState(transition.map, elevation, 1);
        }
    } else {
        Rect updatedRect;
        if (objectSetLocation(user, climbArrivalTile(user, tile, elevation), elevation, &updatedRect) == -1) {
            return -1;
        }

        presenter()->worldInvalidateRect(&updatedRect, gElevation);
    }

    return 0;
}

// 0x49CA48
static int useStairs(Object* user, Object* stairs)
{
    int builtTile = stairs->data.scenery.stairs.destinationBuiltTile;
    if (builtTile == -1) {
        return -1;
    }

    int tile = builtTileGetTile(builtTile);
    MapElevation elevation = builtTileGetElevation(builtTile);
    if (stairs->data.scenery.stairs.destinationMap > 0) {
        MapTransition transition;
        memset(&transition, 0, sizeof(transition));

        transition.map = stairs->data.scenery.stairs.destinationMap;
        transition.elevation = elevation;
        transition.tile = tile;
        transition.rotation = builtTileGetRotation(builtTile);

        // A player's own climb may be held while the others are asked, a script's never is.
        if (playerInteractionActor() != user || !mapExitGateHolds(&transition, user)) {
            mapSetTransition(&transition);

            wmMapMarkMapEntranceState(transition.map, elevation, 1);
        }
    } else {
        Rect updatedRect;
        if (objectSetLocation(user, climbArrivalTile(user, tile, elevation), elevation, &updatedRect) == -1) {
            return -1;
        }

        presenter()->worldInvalidateRect(&updatedRect, gElevation);
    }

    return 0;
}

// 0x49CAF4
static const bool kWorldTrace = getenv("F2_TRACE_WORLD") != nullptr; // [world] diagnostics (doors, containers, map state)

static int _set_door_state_open(Object* door, Object* obj2)
{
    door->data.scenery.door.openFlags |= DOOR_FLAG_OPEN;
    if (kWorldTrace) {
        fprintf(stderr, "[world] door netId=%d tile=%d elev=%d -> OPEN\n", door->netId, door->tile, door->elevation);
    }
    return 0;
}

// 0x49CB04
static int _set_door_state_closed(Object* door, Object* obj2)
{
    door->data.scenery.door.openFlags &= ~DOOR_FLAG_OPEN;
    if (kWorldTrace) {
        fprintf(stderr, "[world] door netId=%d tile=%d elev=%d -> CLOSED\n", door->netId, door->tile, door->elevation);
    }
    return 0;
}

// 0x49CB14
static int _check_door_state(Object* door, Object* obj2)
{
    if ((door->data.scenery.door.openFlags & DOOR_FLAG_OPEN) == 0) {
        // SFALL: Fix flags on non-door objects.
        if (_obj_is_portal(door)) {
            door->flags &= ~OBJECT_OPEN_DOOR;
        }

        _obj_rebuild_all_light();
        presenter()->worldInvalidate();

        if (door->frame == 0) {
            return 0;
        }

        // Vanilla reaches this callback with the reversed animation already finished
        // (frame 0, returned above). The headless server never animates, so THIS is
        // where its doors close — and the loop that used to be here subtracted the
        // offsets of frames N-1..0 where the animation subtracts N..1: nine pixels short
        // per cycle on a vault door, saved into the map and shipped to every viewer, the
        // drift behind bugs/010. Step the sprite back exactly as the animation would.
        Rect dirty;
        if (objectSetFrameWithArtOffsets(door, 0, &dirty) == -1) {
            return -1;
        }
        if (kWorldTrace) {
            fprintf(stderr, "[world] door netId=%d frame=%d offsets=%d,%d\n", door->netId, door->frame, door->x, door->y);
        }

        presenter()->worldInvalidateRect(&dirty, gElevation);
        return 0;
    } else {
        // SFALL: Fix flags on non-door objects.
        if (_obj_is_portal(door)) {
            door->flags |= OBJECT_OPEN_DOOR;
        }

        _obj_rebuild_all_light();
        presenter()->worldInvalidate();

        CacheEntry* artHandle;
        Art* art = artLock(FrmId(door), &artHandle);
        if (art == nullptr) {
            return -1;
        }

        int frameCount = artGetFrameCount(art);
        artUnlock(artHandle);
        if (door->frame == frameCount - 1) {
            return 0;
        }

        // Same step as the forward animation: plus the offsets of frames N+1..last.
        Rect dirty;
        if (objectSetFrameWithArtOffsets(door, frameCount - 1, &dirty) == -1) {
            return -1;
        }
        if (kWorldTrace) {
            fprintf(stderr, "[world] door netId=%d frame=%d offsets=%d,%d\n", door->netId, door->frame, door->x, door->y);
        }

        presenter()->worldInvalidateRect(&dirty, gElevation);
        return 0;
    }
}

// Put every door's sprite where its frame says it belongs. Returns how many moved.
//
// A door slides by ART OFFSETS: each frame of vdoorf/vdoors moves the sprite up a few
// pixels, 61 in all, and the engine keeps the running sum in obj->x/y. Vanilla only ever
// changes a door's frame by animating it, so the sum is always right. The headless
// server never animates: _check_door_state is the code that actually moves the frame,
// and until 2026-09-05 its closing branch fell nine pixels short per cycle (see there).
// The drift went into every map .SAV and from there into every viewer's blob load —
// how a Navarro door came to hover a door's height above its frame (bugs/010). Shipped
// maps store exactly the animation's cumulative offsets for doors saved open and zero
// for closed ones (all 341 door records checked), so the frame alone determines where a
// door rests; worlds saved by older servers get put back on that mark at load.
int doorArtOffsetsNormalizeAll()
{
    int moved = 0;
    for (MapElevation elevation = ELEVATION_FIRST; elevation < ELEVATION_COUNT; elevation++) {
        Object* obj = objectFindFirstAtElevation(elevation);
        while (obj != nullptr) {
            if (ProtoId(obj).objectType() == OBJ_TYPE_SCENERY
                && FrmId(obj).objectType() == OBJ_TYPE_SCENERY
                && _obj_is_portal(obj)) {
                int x;
                int y;
                if (objectArtOffsetsForFrame(obj, obj->frame, &x, &y) == 0
                    && (obj->x != x || obj->y != y)) {
                    if (kWorldTrace) {
                        fprintf(stderr, "[world] door tile=%d elev=%d frame=%d offsets %d,%d -> %d,%d (normalized)\n",
                            obj->tile, obj->elevation, obj->frame, obj->x, obj->y, x, y);
                    }
                    Rect temp;
                    _obj_offset(obj, x - obj->x, y - obj->y, &temp);
                    moved++;
                }
            }
            obj = objectFindNextAtElevation();
        }
    }
    return moved;
}

// Present a door/openable-scenery open/close SLIDE to viewers. Default path streams
// the bespoke EVENT_DOOR_STATE cue (clientDoorAnimPlay). Under F2_SERVER_PRES_RECORD,
// record the SAME reg_anim the viewer would run (SFX + door ANIM_STAND forward=open /
// reversed=close) as a generic presentation sequence and ship it via EVENT_PRES_SEQ —
// the state callbacks (_set_door_state_*/_check_door_state) auto-DROP under record
// (state already applied by the fast-path). Additive + gated: EVENT_DOOR_STATE stays
// the default until this is live-verified. `actorNetId` = the approaching user (0 =
// none, e.g. a scripted open) so the viewer drains that actor's approach glide first.
static void doorPresentSlide(Object* door, bool opening, int actorNetId)
{
    presRecordSectionBegin();
    reg_anim_begin(ANIMATION_REQUEST_RESERVED);
    if (opening) {
        const char* sfx = sfxBuildOpenName(door, ScenerySoundEffect::Open);
        animationRegisterPlaySoundEffect(door, sfx, -1);
        animationRegisterAnimate(door, ANIM_STAND, 0);
    } else {
        const char* sfx = sfxBuildOpenName(door, ScenerySoundEffect::Closed);
        animationRegisterPlaySoundEffect(door, sfx, -1);
        animationRegisterAnimateReversed(door, ANIM_STAND, 0);
    }
    reg_anim_end();
    presRecordSectionEnd();
    presenter()->presSeq(presRecordData(), presRecordSize(), presRecordOpCount(), actorNetId);
    // The slide above already streams this door's frame change; suppress the redundant
    // OBJECT_DELTA_FRAME so a viewer doesn't snap past the animation.
    objectDeltaNotePresentedFrame(door);
}

// 0x49CCB8
int objectUseDoor(Object* user, Object* door, bool animateOnly)
{
    if (objectIsLocked(door)) {
        const char* sfx = sfxBuildOpenName(door, ScenerySoundEffect::Locked);
        presenter()->sfxPlay(sfx);
    }

    bool scriptOverrides = false;
    bool wasOpenBeforeScript = door->frame != 0;
    if (door->sid != -1) {
        int scriptProcResult = scriptExecProcWithObjects(door->sid, user, door, SCRIPT_PROC_USE);
        if (scriptProcResult == -1) {
            return -1;
        }

        scriptOverrides = scriptProcResult != 0;
    }

    // ►► A SCRIPT THAT MOVED THE DOOR ITSELF HAS ALREADY DONE VANILLA'S WORK. Many door
    // scripts answer use_p_proc with reg_anim_begin / obj_open (or obj_close) /
    // reg_anim_end and no script_overrides (FSBroDor, the San Francisco Brotherhood
    // door). In vanilla that motion is a DEFERRED animation, so the default toggle
    // below still reads the pre-script frame and registers the same motion again; two
    // opens merge into one open door. The headless server runs the script's motion at
    // once, and the toggle then read the NEW frame and undid it: every use opened and
    // closed the door in the same beat, the door "closes and opens repeatedly and won't
    // let me in" (bugs/011). If the script flipped the door, the script's outcome is the
    // vanilla outcome; leave it alone. Server-only: with deferred animations the frame
    // cannot have changed here, so vanilla is byte-identical.
    if (serverLoopActive() && (door->frame != 0) != wasOpenBeforeScript) {
        return 0;
    }

    if (!scriptOverrides) {
        int start;
        int end;
        int step;
        if (door->frame != 0) {
            if (_obj_blocking_at(nullptr, door->tile, door->elevation) != nullptr) {
                MessageListItem messageListItem;
                char* text = getmsg(&gProtoMessageList, &messageListItem, 597);
                presenter()->consoleMessage(text);
                return -1;
            }
            start = 1;
            // TODO: strange logic, check if correct
            end = animateOnly ? -1 : 0;
            step = -1;
        } else {
            if (door->data.scenery.door.openFlags & DOOR_FLAG_OPEN) {
                return -1;
            }

            start = 0;
            // TODO: strange logic, check if correct
            end = animateOnly ? 2 : 1;
            step = 1;
        }

        if (serverLoopActive()) {
            // Headless: the reg_anim completion callbacks below never fire
            // (no animation drives them), so the door's open/closed state
            // would silently never change. Apply the same outcome functions
            // directly — mirrors actionExplode(animate=false) /
            // _combat_apply_attack_results(animated=false). animateOnly keeps
            // its legacy meaning (play the animation only, no logical flip);
            // _check_door_state still re-syncs the frame from openFlags.
            if (!animateOnly) {
                if (door->frame != 0) {
                    _set_door_state_closed(door, door);
                } else {
                    _set_door_state_open(door, door);
                }
            }
            _check_door_state(door, door);
            if (!animateOnly) {
                // Present the door slide to viewers. The open/closed STATE rode
                // objectDelta (flags), but the art FRAME does not, so without this
                // cue the door snaps and critters warp through. step>0 = opening;
                // door->frame is now the settled terminal frame. Base no-op.
                doorPresentSlide(door, step > 0, user != nullptr ? user->netId : 0);
            }
        } else {
            reg_anim_begin(ANIMATION_REQUEST_RESERVED);

            for (int i = start; i != end; i += step) {
                if (i != 0) {
                    if (!animateOnly) {
                        animationRegisterCallback(door, door, (AnimationCallback*)_set_door_state_closed, -1);
                    }

                    const char* sfx = sfxBuildOpenName(door, ScenerySoundEffect::Closed);
                    animationRegisterPlaySoundEffect(door, sfx, -1);

                    animationRegisterAnimateReversed(door, ANIM_STAND, 0);
                } else {
                    if (!animateOnly) {
                        animationRegisterCallback(door, door, (AnimationCallback*)_set_door_state_open, -1);
                    }

                    const char* sfx = sfxBuildOpenName(door, ScenerySoundEffect::Open);
                    animationRegisterPlaySoundEffect(door, sfx, -1);

                    animationRegisterAnimate(door, ANIM_STAND, 0);
                }
            }

            animationRegisterCallbackForced(door, door, (AnimationCallback*)_check_door_state, -1);

            reg_anim_end();
        }
    }

    return 0;
}

// 0x49CE7C
// Callback-pointer export for the server's state-bearing-callback allowlist
// (server_anim.cc). _set_door_state_closed stays static; the server only needs to
// RECOGNISE it, because on the dedicated server an animation callback is never
// invoked by the animation engine — it has to be applied at register time.
void* protoInstanceDoorCloseCallbackPtr()
{
    return (void*)(AnimationCallback*)_set_door_state_closed;
}

int objectUseContainer(Object* critter, Object* item)
{
    if (FrmId(item).objectType() != OBJ_TYPE_ITEM) {
        return -1;
    }

    Proto* itemProto;
    if (protoGetProto(item, &itemProto) == -1) {
        return -1;
    }

    if (itemProto->item.type != ITEM_TYPE_CONTAINER) {
        return -1;
    }

    if (objectIsLocked(item)) {
        const char* sfx = sfxBuildOpenName(item, ScenerySoundEffect::Locked);
        presenter()->sfxPlay(sfx);

        if (critter == gDude) {
            MessageListItem messageListItem;
            // It is locked.
            messageListItem.num = 487;
            if (!messageListGetItem(&gProtoMessageList, &messageListItem)) {
                return -1;
            }

            presenter()->consoleMessage(messageListItem.text);
        }

        return -1;
    }

    bool overriden = false;
    if (item->sid != -1) {
        int scriptProcResult = scriptExecProcWithObjects(item->sid, critter, item, SCRIPT_PROC_USE);
        if (scriptProcResult == -1) {
            return -1;
        }

        overriden = scriptProcResult != 0;
    }

    if (overriden) {
        return -1;
    }

    if (serverLoopActive()) {
        bool opening = (item->frame == 0);
        const char* sfx = sfxBuildOpenName(item, opening ? ScenerySoundEffect::Open : ScenerySoundEffect::Closed);

        // ►►►► DELIBERATE VANILLA DIVERGENCE — THIS IS THE "CAR TRUNK DISAPPEARED" BUG.
        // Vanilla assigns item->frame directly here, bypassing objectSetFrame — which
        // would have REFUSED it (`if (frame >= framesPerDirection) return -1`,
        // object.cc:1555). Most container art has 2 frames (closed/open) so frame 1 is
        // fine. But `cartrunk.frm` has framesPerDirection == 1, so opening the car trunk
        // ONCE sets frame=1, which is out of range, and an out-of-range frame renders
        // NOTHING — the trunk becomes permanently invisible (and unclickable, its rect
        // being derived from art it no longer has). frame is serialized, so the save
        // carries the damage forever. Owner-hit: a visible car with no trunk, surviving
        // reloads and map cycles, while every server-side field looked perfectly healthy.
        //
        // Fix: only advance to the open frame when the art actually HAS one. A 1-frame
        // container just stays on frame 0 — it plays its sound and opens its inventory,
        // it simply has no distinct "open" sprite to show, which is the truth about its
        // art. Same class as [[frame-index-render-gotcha]] (the S5 corpse bug).
        int frameCount = 1;
        CacheEntry* frameArtHandle;
        Art* frameArt = artLock(FrmId(item), &frameArtHandle);
        if (frameArt != nullptr) {
            frameCount = artGetFrameCount(frameArt);
            artUnlock(frameArtHandle);
        }
        // The LAST frame, where vanilla's animation leaves it, and not frame 1: what a
        // click on an open container does depends on it (server_control.cc kInteractLoot),
        // and somebody who joins later sees the lid where everybody else does.
        item->frame = opening ? frameCount - 1 : 0;

        presRecordSectionBegin();
        reg_anim_begin(ANIMATION_REQUEST_RESERVED);
        animationRegisterPlaySoundEffect(item, sfx, 0);
        if (opening) {
            animationRegisterAnimate(item, ANIM_STAND, 0);
        } else {
            animationRegisterAnimateReversed(item, ANIM_STAND, 0);
        }
        reg_anim_end();
        presRecordSectionEnd();
        presenter()->presSeq(presRecordData(), presRecordSize(), presRecordOpCount());
        // The open/close slide above already streams this container's frame change;
        // suppress the redundant OBJECT_DELTA_FRAME (would snap past the animation).
        objectDeltaNotePresentedFrame(item);

        if (critter == gDude) {
            MessageListItem messageListItem;
            messageListItem.num = opening ? 485 : 486; // "You search the ...", "You close the ..."
            if (messageListGetItem(&gProtoMessageList, &messageListItem)) {
                char formattedText[260];
                snprintf(formattedText, sizeof(formattedText), messageListItem.text, objectGetName(item));
                presenter()->consoleMessage(formattedText);
            }
        }
        return 0;
    }

    reg_anim_begin(ANIMATION_REQUEST_RESERVED);

    if (item->frame == 0) {
        const char* sfx = sfxBuildOpenName(item, ScenerySoundEffect::Open);
        animationRegisterPlaySoundEffect(item, sfx, 0);
        animationRegisterAnimate(item, ANIM_STAND, 0);
    } else {
        const char* sfx = sfxBuildOpenName(item, ScenerySoundEffect::Closed);
        animationRegisterPlaySoundEffect(item, sfx, 0);
        animationRegisterAnimateReversed(item, ANIM_STAND, 0);
    }

    reg_anim_end();

    if (critter == gDude) {
        MessageListItem messageListItem;
        messageListItem.num = item->frame != 0
            ? 486 // You search the %s.
            : 485; // You close the %s.
        if (!messageListGetItem(&gProtoMessageList, &messageListItem)) {
            return -1;
        }

        char formattedText[260];
        const char* objectName = objectGetName(item);
        snprintf(formattedText, sizeof(formattedText), messageListItem.text, objectName);
        presenter()->consoleMessage(formattedText);
    }

    return 0;
}

// 0x49D078
int objectUseSkillOn(Object* source, Object* target, Skill skill)
{
    if (objectIsJammed(target)) {
        if (source == gDude) {
            MessageListItem messageListItem;
            messageListItem.num = 2001;
            if (messageListGetItem(&gMiscMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
        }
        return -1;
    }

    Proto* proto;
    if (protoGetProto(target, &proto) == -1) {
        return -1;
    }

    bool scriptOverrides = false;
    if (target->sid != -1) {
        int targetSid = target->sid;
        scriptSetObjects(targetSid, source, target);
        scriptSetActionBeingUsed(targetSid, skill);
        scriptExecProc(targetSid, SCRIPT_PROC_USE_SKILL_ON);

        Script* script;
        if (scriptGetScript(targetSid, &script) == -1) {
            return -1;
        }

        scriptOverrides = script->scriptOverrides;
    }

    if (!scriptOverrides) {
        skillUse(source, target, skill, 0);
    }

    return 0;
}

// 0x49D140
static bool _obj_is_portal(Object* obj)
{
    if (obj == nullptr) {
        return false;
    }

    Proto* proto;
    if (protoGetProto(obj, &proto) == -1) {
        return false;
    }

    return proto->scenery.type == SCENERY_TYPE_DOOR;
}

// 0x49D178
static bool _obj_is_lockable(Object* obj)
{
    Proto* proto;
    const ProtoId protoId = obj;
    if (!protoId.valid()) {
        return false;
    }

    if (protoGetProto(protoId, &proto) == -1) {
        return false;
    }

    switch (protoId.objectType()) {
    case OBJ_TYPE_ITEM:
        if (proto->item.type == ITEM_TYPE_CONTAINER) {
            return true;
        }
        break;
    case OBJ_TYPE_SCENERY:
        if (proto->scenery.type == SCENERY_TYPE_DOOR) {
            return true;
        }
        break;
    default:
        break;
    }

    return false;
}

// 0x49D1C8
bool objectIsLocked(Object* obj)
{
    if (obj == nullptr) {
        return false;
    }

    ObjectData* data = &(obj->data);
    switch (ProtoId(obj).objectType()) {
    case OBJ_TYPE_ITEM:
        return data->flags & CONTAINER_FLAG_LOCKED;
    case OBJ_TYPE_SCENERY:
        return data->scenery.door.openFlags & DOOR_FLAG_LOCKED;
    default:
        return false;
    }
}

// 0x49D20C
int objectLock(Object* object)
{
    switch (ProtoId(object).objectType()) {
    case OBJ_TYPE_ITEM:
        object->data.flags |= CONTAINER_FLAG_LOCKED;
        break;
    case OBJ_TYPE_SCENERY:
        object->data.scenery.door.openFlags |= DOOR_FLAG_LOCKED;
        break;
    default:
        return -1;
    }

    return 0;
}

// 0x49D250
int objectUnlock(Object* object)
{
    switch (ProtoId(object).objectType()) {
    case OBJ_TYPE_ITEM:
        object->data.flags &= ~CONTAINER_FLAG_LOCKED;
        return 0;
    case OBJ_TYPE_SCENERY:
        object->data.scenery.door.openFlags &= ~DOOR_FLAG_LOCKED;
        return 0;
    default:
        return -1;
    }
}

// 0x49D294
bool objectIsOpenable(Object* obj)
{
    const ProtoId protoId = obj;
    if (!protoId.valid()) {
        return false;
    }

    Proto* proto;
    if (protoGetProto(protoId, &proto) == -1) {
        return false;
    }

    bool couldBeOpenable = false;
    switch (protoId.objectType()) {
    case OBJ_TYPE_ITEM:
        if (proto->item.type == ITEM_TYPE_CONTAINER) {
            couldBeOpenable = true;
        }
        break;
    case OBJ_TYPE_SCENERY:
        if (proto->scenery.type == SCENERY_TYPE_DOOR) {
            couldBeOpenable = true;
        }
        break;
    default:
        break;
    }

    if (!couldBeOpenable) {
        return false;
    }

    // Sfall: stricter "openable" check.  In Sfall it is implemented in the obj_is_openable opcode.
    CacheEntry* artHandle;
    Art* art = artLock(FrmId(obj), &artHandle);
    if (art == nullptr) {
        return false;
    }

    bool hasOpenAnimation = artGetFrameCount(art) > 1;
    artUnlock(artHandle);

    return hasOpenAnimation;
}

// 0x49D2E4
int objectIsOpen(Object* object)
{
    return object->frame != 0;
}

// 0x49D2F4
static int objectOpenClose(Object* obj)
{
    if (obj == nullptr) {
        return -1;
    }

    if (!objectIsOpenable(obj)) {
        return -1;
    }

    if (objectIsLocked(obj)) {
        return -1;
    }

    objectUnjamLock(obj);

    if (serverLoopActive()) {
        // Headless: apply the open/close outcome directly instead of via the
        // reg_anim completion callbacks (same decouple as objectUseDoor).
        bool opening = obj->frame == 0; // capture BEFORE the flip
        if (obj->frame != 0) {
            _set_door_state_closed(obj, obj);
        } else {
            _set_door_state_open(obj, obj);
        }
        _check_door_state(obj, obj);
        // Present the slide to viewers (see objectUseDoor). No approaching user here
        // (scripted / bump-open), so actorNetId = 0 → the slide plays on arrival.
        doorPresentSlide(obj, opening, 0);
    } else {
        reg_anim_begin(ANIMATION_REQUEST_RESERVED);

        if (obj->frame != 0) {
            animationRegisterCallbackForced(obj, obj, (AnimationCallback*)_set_door_state_closed, -1);

            const char* sfx = sfxBuildOpenName(obj, ScenerySoundEffect::Closed);
            animationRegisterPlaySoundEffect(obj, sfx, -1);

            animationRegisterAnimateReversed(obj, ANIM_STAND, 0);
        } else {
            animationRegisterCallbackForced(obj, obj, (AnimationCallback*)_set_door_state_open, -1);

            const char* sfx = sfxBuildOpenName(obj, ScenerySoundEffect::Open);
            animationRegisterPlaySoundEffect(obj, sfx, -1);
            animationRegisterAnimate(obj, ANIM_STAND, 0);
        }

        animationRegisterCallbackForced(obj, obj, (AnimationCallback*)_check_door_state, -1);

        reg_anim_end();
    }

    return 0;
}

// 0x49D3D8
// ►► VANILLA'S GUARD READS A FRAME THAT HAS NOT MOVED YET, and that is the whole of
// obj_open/obj_close's semantics. Both test obj->frame, and in vanilla the slide is a
// DEFERRED animation: the frame keeps its pre-run value for the entire script run, so
// whichever of open/close a script calls FIRST on a given door is the one that takes
// effect, and any later reversal in the same run fails its own guard and does nothing.
//
// The headless server applies the slide immediately, so the reversal passed its guard
// and undid the first call. QIPzlTrm, the Enclave puzzle terminal, does exactly this:
// its Term3 branch opens the doors on tiles 19496 and 20510 and then closes those same
// two again. Vanilla leaves them open; we left them shut. Worse, the viewer had already
// begun the open slide and never played the close on top of it, so it drew an open door
// across a hex the server was still blocking with — "it is open but it acts like it's
// closed" (bugs/015).
//
// So on the server, let the FIRST scripted move of a door in a beat stand and ignore a
// reversal that follows it. The ledger is keyed by netId and stamped with both the sim
// clock and the map-load generation, so it clears itself every beat and can never carry
// an entry across a map load or a quickload.
static unsigned int gDoorScriptMoveBeat = 0;
static unsigned int gDoorScriptMoveGeneration = 0;
static std::unordered_map<int, bool> gDoorScriptMoved;

static bool doorScriptMoveClaim(Object* obj)
{
    if (!serverLoopActive() || obj == nullptr || obj->netId == 0) {
        return true; // vanilla, or an object the ledger cannot key: behave as before
    }

    unsigned int beat = simClockNow();
    unsigned int generation = mapGetLoadGeneration();
    if (beat != gDoorScriptMoveBeat || generation != gDoorScriptMoveGeneration) {
        gDoorScriptMoveBeat = beat;
        gDoorScriptMoveGeneration = generation;
        gDoorScriptMoved.clear();
    }

    return gDoorScriptMoved.emplace(obj->netId, true).second;
}

int objectOpen(Object* obj)
{
    if (obj->frame == 0 && doorScriptMoveClaim(obj)) {
        objectOpenClose(obj);
    }

    return 0;
}

// 0x49D3F4
int objectClose(Object* obj)
{
    // Same rule as objectOpen: the first scripted move of this door in the beat wins.
    if (obj->frame != 0 && doorScriptMoveClaim(obj)) {
        objectOpenClose(obj);
    }

    return 0;
}

// 0x49D410
static bool objectIsJammed(Object* obj)
{
    if (!_obj_is_lockable(obj)) {
        return false;
    }

    if (ProtoId(obj).objectType() == OBJ_TYPE_SCENERY) {
        if ((obj->data.scenery.door.openFlags & DOOR_FLAG_JAMMED) != 0) {
            return true;
        }
    } else {
        if ((obj->data.flags & CONTAINER_FLAG_JAMMED) != 0) {
            return true;
        }
    }

    return false;
}

// jam_lock
// 0x49D448
int objectJamLock(Object* obj)
{
    if (!_obj_is_lockable(obj)) {
        return -1;
    }

    ObjectData* data = &(obj->data);
    switch (ProtoId(obj).objectType()) {
    case OBJ_TYPE_ITEM:
        data->flags |= CONTAINER_FLAG_JAMMED;
        break;
    case OBJ_TYPE_SCENERY:
        data->scenery.door.openFlags |= DOOR_FLAG_JAMMED;
        break;
    default:
        break;
    }

    return 0;
}

// 0x49D480
int objectUnjamLock(Object* obj)
{
    if (!_obj_is_lockable(obj)) {
        return -1;
    }

    ObjectData* data = &(obj->data);
    switch (ProtoId(obj).objectType()) {
    case OBJ_TYPE_ITEM:
        data->flags &= ~CONTAINER_FLAG_JAMMED;
        break;
    case OBJ_TYPE_SCENERY:
        data->scenery.door.openFlags &= ~DOOR_FLAG_JAMMED;
        break;
    default:
        break;
    }

    return 0;
}

// 0x49D4B8
int objectUnjamAll()
{
    Object* obj = objectFindFirst();
    while (obj != nullptr) {
        objectUnjamLock(obj);
        obj = objectFindNext();
    }

    return 0;
}

// critter_attempt_placement
// 0x49D4D4
int objectAttemptPlacement(Object* obj, int tile, MapElevation elevation, int radius)
{
    constexpr int maxDist = 7;
    constexpr int maxAttempts = 100;

    if (tile == -1) {
        return -1;
    }

    int newTile = tile;
    if (_obj_blocking_at(nullptr, tile, elevation) != nullptr) {
        // Find a suitable alternative tile where the dude can get to.
        int dist = radius >= 1 ? radius : 1;
        int attempts = 0;
        while (dist < maxDist) {
            attempts++;
            if (attempts >= maxAttempts) {
                break;
            }

            for (Rotation rotation = ROTATION_FIRST; rotation < ROTATION_COUNT; rotation++) {
                newTile = tileGetTileInDirection(tile, rotation, dist);
                if (_obj_blocking_at(nullptr, newTile, elevation) == nullptr
                    && dist > 1
                    && _make_path(gDude, gDude->tile, newTile, nullptr, 0) != 0) {
                    break;
                }
            }

            dist++;
        }

        // If location is too far (or not found at all), find any free adjacent tile, regardless if it's reachable or not.
        if (radius != 1 && dist > radius + 2) {
            for (Rotation rotation = ROTATION_FIRST; rotation < ROTATION_COUNT; rotation++) {
                int candidate = tileGetTileInDirection(tile, rotation, 1);
                if (_obj_blocking_at(nullptr, candidate, elevation) == nullptr) {
                    newTile = candidate;
                    break;
                }
            }
        }
    }

    Rect updatedRect;
    objectShow(obj, &updatedRect);

    Rect temp;
    if (objectSetLocation(obj, newTile, elevation, &temp) != -1) {
        rectUnion(&updatedRect, &temp, &updatedRect);

        if (elevation == gElevation) {
            presenter()->worldInvalidateRect(&updatedRect, elevation);
        }
    }

    return 0;
}

// 0x49D628
int objectAttemptPlacementPartyMember(Object* obj, int tile, MapElevation elevation)
{
    if (obj == nullptr) {
        return -1;
    }

    if (tile == -1) {
        return -1;
    }

    int destinationTile = tile;
    // NOTE: The original (0x49D639) starts the search with the direction after
    // `ROTATION_NE`.
    Rotation rotation = ROTATION_NE;
    if (!wmEvalTileNumForPlacement(tile)) {
        destinationTile = gDude->tile;
        for (int i = 1; i <= 100; i++) {
            // TODO: Check.
            rotation++;
            destinationTile = tileGetTileInDirection(destinationTile, rotation % ROTATION_COUNT, 1);
            if (wmEvalTileNumForPlacement(destinationTile) != 0) {
                break;
            }

            if (tileDistanceBetween(gDude->tile, destinationTile) > 8) {
                destinationTile = tile;
                break;
            }
        }
    }

    objectShow(obj, nullptr);
    objectSetLocation(obj, destinationTile, elevation, nullptr);

    return 0;
}

} // namespace fallout
