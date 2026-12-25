#include "queue.h"

#include "actions.h"
#include "critter.h"
#include "display_monitor.h"
#include "game.h"
#include "game_sound.h"
#include "inventory.h"
#include "item.h"
#include "map.h"
#include "memory.h"
#include "message.h"
#include "object.h"
#include "perk.h"
#include "presenter.h"
#include "proto.h"
#include "proto_instance.h"
#include "scripts.h"
#include "server_players.h" // playerActorSlotOf — extras persist via the co-op appendix
#include "sfall_global_scripts.h"

namespace fallout {

typedef struct QueueListNode {
    unsigned int time;
    EventType type;
    Object* owner;
    void* data;
    struct QueueListNode* next;
} QueueListNode;

typedef struct EventTypeDescription {
    QueueEventHandler* handlerProc;
    QueueEventDataFreeProc* freeProc;
    QueueEventDataReadProc* readProc;
    QueueEventDataWriteProc* writeProc;
    bool clearOnMapExit; // unused
    QueueEventHandler* mapExitHandlerProc; // unused
} EventTypeDescription;

static int flareEventProcess(Object* obj, void* data);
static int explosionEventProcess(Object* obj, void* data);
static int explosionExit(Object* obj, void* data);
static int explosionProcess(Object* obj, void* data, bool animate);
static int explosionFailureEventProcess(Object* obj, void* data);

// Last queue list node found during [queueFindFirstEvent] and
// [queueFindNextEvent] calls.
//
// 0x51C690 tmpQNode
static QueueListNode* gLastFoundQueueListNode = nullptr;

// 0x6648C0 queue
static QueueListNode* gQueueListHead;

// 0x51C540 q_func
static EventTypeDescription gEventTypeDescriptions[EVENT_TYPE_COUNT] = {
    // EVENT_TYPE_DRUG
    { drugEffectEventProcess, internal_free, drugEffectEventRead, drugEffectEventWrite, true, drugItemClear },
    // EVENT_TYPE_KNOCKOUT
    { knockoutEventProcess, nullptr, nullptr, nullptr, true, knockoutClear },
    // EVENT_TYPE_WITHDRAWAL
    { withdrawalEventProcess, internal_free, withdrawalEventRead, withdrawalEventWrite, true, withdrawalClear },
    // EVENT_TYPE_SCRIPT
    { scriptEventProcess, internal_free, scriptEventRead, scriptEventWrite, true, nullptr },
    // EVENT_TYPE_GAME_TIME
    { gameTimeEventProcess, nullptr, nullptr, nullptr, true, nullptr },
    // EVENT_TYPE_POISON
    { poisonEventProcess, nullptr, nullptr, nullptr, false, nullptr },
    // EVENT_TYPE_RADIATION
    { radiationEventProcess, internal_free, radiationEventRead, radiationEventWrite, false, nullptr },
    // EVENT_TYPE_FLARE
    { flareEventProcess, nullptr, nullptr, nullptr, true, flareEventProcess },
    // EVENT_TYPE_EXPLOSION
    { explosionEventProcess, internal_free, nullptr, nullptr, true, explosionExit },
    // EVENT_TYPE_ITEM_TRICKLE
    { miscItemTrickleEventProcess, nullptr, nullptr, nullptr, true, miscItemTurnOffFromQueue },
    // EVENT_TYPE_SNEAK
    { sneakEventProcess, nullptr, nullptr, nullptr, true, critterDisableSneak },
    // EVENT_TYPE_EXPLOSION_FAILURE
    { explosionFailureEventProcess, internal_free, nullptr, nullptr, true, explosionExit },
    // EVENT_TYPE_MAP_UPDATE_EVENT
    { mapUpdateEventProcess, nullptr, nullptr, nullptr, true, nullptr },
    // EVENT_TYPE_GSOUND_SFX_EVENT
    { ambientSoundEffectEventProcess, internal_free, nullptr, nullptr, true, nullptr },
};

// 0x4A2320 queue_init
void queueInit()
{
    gQueueListHead = nullptr;
}

// 0x4A2330 queue_reset
int queueExit()
{
    queueClear();
    return 0;
}

// The object a saved event belongs to, found by the id the save recorded. Ids are only
// unique among a map's top-level objects at the moment each one is handed out
// (scriptsNewObjectId), so an item carried in from another map can share its id with
// this map's scenery, and the first match used to win: a charge armed before a save came
// back bound to an invisible blocking hex, which "exploded" for no damage and was then
// destroyed (bugs/031). queueAddEvent flags every owner OBJECT_QUEUED and the flag is
// saved, so a flagged match is preferred over the first one.
static void queueFindEventOwnerIn(Object* obj, int objectId, Object** queued, Object** first)
{
    if (obj->id == objectId) {
        if ((obj->flags & OBJECT_QUEUED) != 0) {
            *queued = obj;
            return;
        }
        if (*first == nullptr) {
            *first = obj;
        }
    }

    Inventory* inventory = &(obj->data.inventory);
    for (int index = 0; index < inventory->length && *queued == nullptr; index++) {
        Object* item = inventory->items[index].item;
        if (item->id == objectId || itemGetType(item) == ITEM_TYPE_CONTAINER) {
            queueFindEventOwnerIn(item, objectId, queued, first);
        }
    }
}

static Object* queueFindEventOwner(int objectId)
{
    Object* queued = nullptr;
    Object* first = nullptr;
    for (Object* obj = objectFindFirst(); obj != nullptr && queued == nullptr; obj = objectFindNext()) {
        queueFindEventOwnerIn(obj, objectId, &queued, &first);
    }
    return queued != nullptr ? queued : first;
}

// 0x4A2338 queue_load
int queueLoad(File* stream)
{
    int count;
    if (fileReadInt32(stream, &count) == -1) {
        return -1;
    }

    QueueListNode* oldListHead = gQueueListHead;
    gQueueListHead = nullptr;

    QueueListNode** nextPtr = &gQueueListHead;

    int rc = 0;
    for (int index = 0; index < count; index += 1) {
        QueueListNode* queueListNode = (QueueListNode*)internal_malloc(sizeof(*queueListNode));
        if (queueListNode == nullptr) {
            rc = -1;
            break;
        }

        if (fileReadUInt32(stream, &(queueListNode->time)) == -1) {
            internal_free(queueListNode);
            rc = -1;
            break;
        }

        if (fileReadInt32Enum<EventType>(stream, &(queueListNode->type)) == -1) {
            internal_free(queueListNode);
            rc = -1;
            break;
        }

        if (queueListNode->type < EVENT_TYPE_FIRST || queueListNode->type >= EVENT_TYPE_COUNT) {
            internal_free(queueListNode);
            rc = -1;
            break;
        }

        int objectId;
        if (fileReadInt32(stream, &objectId) == -1) {
            internal_free(queueListNode);
            rc = -1;
            break;
        }

        Object* obj = objectId != -2 ? queueFindEventOwner(objectId) : nullptr;

        queueListNode->owner = obj;

        EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[queueListNode->type]);
        if (eventTypeDescription->readProc != nullptr) {
            if (eventTypeDescription->readProc(stream, &(queueListNode->data)) == -1) {
                internal_free(queueListNode);
                rc = -1;
                break;
            }
        } else {
            queueListNode->data = nullptr;
        }

        queueListNode->next = nullptr;

        *nextPtr = queueListNode;
        nextPtr = &(queueListNode->next);
    }

    if (rc == -1) {
        while (gQueueListHead != nullptr) {
            QueueListNode* next = gQueueListHead->next;

            EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[gQueueListHead->type]);
            if (eventTypeDescription->freeProc != nullptr) {
                eventTypeDescription->freeProc(gQueueListHead->data);
            }

            internal_free(gQueueListHead);

            gQueueListHead = next;
        }
    }

    while (oldListHead != nullptr) {
        QueueListNode** queueListNodePtr = &gQueueListHead;
        while (*queueListNodePtr != nullptr) {
            if ((*queueListNodePtr)->time > oldListHead->time) {
                break;
            }

            queueListNodePtr = &((*queueListNodePtr)->next);
        }

        QueueListNode* next = oldListHead->next;
        oldListHead->next = *queueListNodePtr;
        *queueListNodePtr = oldListHead;
        oldListHead = next;
    }

    return rc;
}

// 0x4A24E0 queue_save
// True for an event owned by an EXTRA player actor (registry slot >= 1). Those
// persist ONLY through the co-op appendix (queueSaveEventsForOwner), never the
// global queue section: queueLoad rebinds owners by id inside the save handler
// loop, before the appendix rebuilds the extras, so a global copy would resolve
// to owner==nullptr and either drop the effect (permanent stat penalty) or fire
// on a null critter. Slot 0 (the host / gDude) still rides the global section as
// in vanilla. In single-player there are no extras, so this skips nothing and
// the save stays byte-identical.
static bool queueEventBelongsToExtra(QueueListNode* node)
{
    return node->owner != nullptr && playerActorSlotOf(node->owner) >= 1;
}

int queueSave(File* stream)
{
    QueueListNode* queueListNode;

    int count = 0;

    queueListNode = gQueueListHead;
    while (queueListNode != nullptr) {
        if (!queueEventBelongsToExtra(queueListNode)) {
            count += 1;
        }
        queueListNode = queueListNode->next;
    }

    if (fileWriteInt32(stream, count) == -1) {
        return -1;
    }

    queueListNode = gQueueListHead;
    while (queueListNode != nullptr) {
        if (queueEventBelongsToExtra(queueListNode)) {
            queueListNode = queueListNode->next;
            continue;
        }
        Object* object = queueListNode->owner;
        int objectId = object != nullptr ? object->id : -2;

        if (fileWriteUInt32(stream, queueListNode->time) == -1) {
            return -1;
        }

        if (fileWriteInt32(stream, queueListNode->type) == -1) {
            return -1;
        }

        if (fileWriteInt32(stream, objectId) == -1) {
            return -1;
        }

        EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[queueListNode->type]);
        if (eventTypeDescription->writeProc != nullptr) {
            if (eventTypeDescription->writeProc(stream, queueListNode->data) == -1) {
                return -1;
            }
        }

        queueListNode = queueListNode->next;
    }

    return 0;
}

int queueSaveEventsForOwner(File* stream, Object* owner)
{
    int count = 0;
    for (QueueListNode* node = gQueueListHead; node != nullptr; node = node->next) {
        if (node->owner == owner) {
            count += 1;
        }
    }

    if (fileWriteInt32(stream, count) == -1) {
        return -1;
    }

    unsigned int now = gameTimeGetTime();
    for (QueueListNode* node = gQueueListHead; node != nullptr; node = node->next) {
        if (node->owner != owner) {
            continue;
        }

        // Store the REMAINING delay, not the absolute fire time, so the effect
        // resumes correctly relative to game time on reload. An already-due event
        // clamps to 0 and fires on the first tick after the re-add.
        int delay = (int)(node->time - now);
        if (delay < 0) {
            delay = 0;
        }

        if (fileWriteInt32(stream, delay) == -1) {
            return -1;
        }

        if (fileWriteInt32(stream, node->type) == -1) {
            return -1;
        }

        EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[node->type]);
        if (eventTypeDescription->writeProc != nullptr) {
            if (eventTypeDescription->writeProc(stream, node->data) == -1) {
                return -1;
            }
        }
    }

    return count;
}

int queueLoadEventsForOwner(File* stream, Object* owner)
{
    int count;
    if (fileReadInt32(stream, &count) == -1) {
        return -1;
    }

    if (count < 0) {
        return -1;
    }

    for (int index = 0; index < count; index += 1) {
        int delay;
        if (fileReadInt32(stream, &delay) == -1) {
            return -1;
        }

        int type;
        if (fileReadInt32(stream, &type) == -1) {
            return -1;
        }

        if (type < 0 || type >= EVENT_TYPE_COUNT) {
            return -1;
        }

        EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[type]);
        void* data = nullptr;
        if (eventTypeDescription->readProc != nullptr) {
            if (eventTypeDescription->readProc(stream, &data) == -1) {
                return -1;
            }
        }

        // queueAddEvent takes ownership of `data`; free it ourselves only if the
        // add fails (it never frees on failure).
        if (queueAddEvent(delay, owner, data, static_cast<EventType>(type)) == -1) {
            if (data != nullptr && eventTypeDescription->freeProc != nullptr) {
                eventTypeDescription->freeProc(data);
            }
            return -1;
        }
    }

    return 0;
}

// 0x4A258C queue_add
int queueAddEvent(int delay, Object* obj, void* data, EventType eventType)
{
    QueueListNode* newQueueListNode = (QueueListNode*)internal_malloc(sizeof(QueueListNode));
    if (newQueueListNode == nullptr) {
        return -1;
    }

    newQueueListNode->time = gameTimeGetTime() + delay;
    newQueueListNode->type = eventType;
    newQueueListNode->owner = obj;
    newQueueListNode->data = data;

    if (obj != nullptr) {
        obj->flags |= OBJECT_QUEUED;
    }

    QueueListNode** queueListNodePtr = &gQueueListHead;

    while (*queueListNodePtr != nullptr) {
        if (newQueueListNode->time < (*queueListNodePtr)->time) {
            break;
        }

        queueListNodePtr = &((*queueListNodePtr)->next);
    }

    newQueueListNode->next = *queueListNodePtr;
    *queueListNodePtr = newQueueListNode;

    return 0;
}

// 0x4A25F4 queue_remove
int queueRemoveEvents(Object* owner)
{
    QueueListNode* queueListNode = gQueueListHead;
    QueueListNode** queueListNodePtr = &gQueueListHead;

    while (queueListNode) {
        if (queueListNode->owner == owner) {
            QueueListNode* temp = queueListNode;

            queueListNode = queueListNode->next;
            *queueListNodePtr = queueListNode;

            EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[temp->type]);
            if (eventTypeDescription->freeProc != nullptr) {
                eventTypeDescription->freeProc(temp->data);
            }

            internal_free(temp);
        } else {
            queueListNodePtr = &(queueListNode->next);
            queueListNode = queueListNode->next;
        }
    }

    return 0;
}

// 0x4A264C queue_remove_this
int queueRemoveEventsByType(Object* owner, EventType eventType)
{
    QueueListNode* queueListNode = gQueueListHead;
    QueueListNode** queueListNodePtr = &gQueueListHead;

    while (queueListNode) {
        if (queueListNode->owner == owner && queueListNode->type == eventType) {
            QueueListNode* temp = queueListNode;

            queueListNode = queueListNode->next;
            *queueListNodePtr = queueListNode;

            EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[temp->type]);
            if (eventTypeDescription->freeProc != nullptr) {
                eventTypeDescription->freeProc(temp->data);
            }

            internal_free(temp);
        } else {
            queueListNodePtr = &(queueListNode->next);
            queueListNode = queueListNode->next;
        }
    }

    return 0;
}

// Returns true if there is at least one event of given type scheduled.
//
// 0x4A26A8 queue_find
bool queueHasEvent(Object* owner, EventType eventType)
{
    QueueListNode* queueListEvent = gQueueListHead;
    while (queueListEvent != nullptr) {
        if (owner == queueListEvent->owner && eventType == queueListEvent->type) {
            return true;
        }

        queueListEvent = queueListEvent->next;
    }

    return false;
}

// 0x4A26D0 queue_process
int queueProcessEvents(EventType* interruption)
{
    if (interruption != nullptr) {
        *interruption = EVENT_TYPE_COUNT;
    }

    // Legacy migration must still see the first expiring withdrawal event.
    itemInitializePlayerAddictions();
    unsigned int time = gameTimeGetTime();
    sfall_gl_scr_execute_due_timers(time);
    // TODO: this is 0 or 1, but in some cases -1. Probably needs to be bool.
    int stopProcess = 0;

    while (gQueueListHead != nullptr) {
        QueueListNode* queueListNode = gQueueListHead;
        if (time < queueListNode->time || stopProcess != 0) {
            break;
        }

        gQueueListHead = queueListNode->next;

        EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[queueListNode->type]);
        stopProcess = eventTypeDescription->handlerProc(queueListNode->owner, queueListNode->data);
        if (stopProcess != 0 && interruption != nullptr) {
            *interruption = queueListNode->type;
        }

        if (eventTypeDescription->freeProc != nullptr) {
            eventTypeDescription->freeProc(queueListNode->data);
        }

        internal_free(queueListNode);
    }

    return stopProcess;
}

// 0x4A2748 queue_clear
void queueClear()
{
    QueueListNode* queueListNode = gQueueListHead;
    while (queueListNode != nullptr) {
        QueueListNode* next = queueListNode->next;

        EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[queueListNode->type]);
        if (eventTypeDescription->freeProc != nullptr) {
            eventTypeDescription->freeProc(queueListNode->data);
        }

        internal_free(queueListNode);

        queueListNode = next;
    }

    gQueueListHead = nullptr;
}

// 0x4A2790 queue_clear_type
void queueClearByEventType(EventType eventType, QueueEventHandler* fn, Object* owner)
{
    QueueListNode** ptr = &gQueueListHead;
    QueueListNode* curr = *ptr;

    while (curr != nullptr) {
        if (eventType == curr->type && (owner == nullptr || curr->owner == owner)) {
            QueueListNode* tmp = curr;

            *ptr = curr->next;
            curr = *ptr;

            if (fn != nullptr && fn(tmp->owner, tmp->data) != 1) {
                *ptr = tmp;
                ptr = &(tmp->next);
            } else {
                EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[tmp->type]);
                if (eventTypeDescription->freeProc != nullptr) {
                    eventTypeDescription->freeProc(tmp->data);
                }

                internal_free(tmp);

                // SFALL: Re-read next event since `fn` handler can change it.
                // This fixes crash when leaving the map while waiting for
                // someone to die of a super stimpak overdose.
                curr = *ptr;
            }
        } else {
            ptr = &(curr->next);
            curr = *ptr;
        }
    }
}

// 0x4A2808 queue_next_time
unsigned int queueGetNextEventTime()
{
    const auto scriptTimerTime = sfall_gl_scr_next_timer_time();
    if (scriptTimerTime && (gQueueListHead == nullptr || *scriptTimerTime < gQueueListHead->time)) {
        return *scriptTimerTime;
    }

    if (gQueueListHead == nullptr) {
        return 0;
    }

    return gQueueListHead->time;
}

// 0x4A281C queue_destroy
static int flareEventProcess(Object* obj, void* data)
{
    Object* holder = objectGetOwner(obj);
    bool wasHeld = (obj->flags & OBJECT_IN_ANY_HAND) != OBJECT_NONE;

    objectDestroy(obj);

    // CE: Restore the holder's light once the burnt-out flare has left their hand.
    if (wasHeld && holder != nullptr) {
        critterRestoreLightWithoutFlare(holder);
    }

    return 1;
}

// 0x4A2828 queue_explode
static int explosionEventProcess(Object* obj, void* data)
{
    return explosionProcess(obj, data, true);
}

// 0x4A2830 queue_explode_exit
static int explosionExit(Object* obj, void* data)
{
    return explosionProcess(obj, data, false);
}

// 0x4A2834
static int explosionProcess(Object* explosive, void* data, bool animate)
{
    int tile;
    MapElevation elevation;

    Object* owner = objectGetOwner(explosive);
    if (owner) {
        tile = owner->tile;
        elevation = owner->elevation;
    } else {
        tile = explosive->tile;
        elevation = explosive->elevation;
    }

    // Initialize BOTH: explosiveGetDamage leaves them untouched (and returns false)
    // for a pid it does not recognize, and a detonating explosive carries its ARMED
    // pid. Feeding uninitialized stack into the blast is the upstream UB that made a
    // bomb do "2 million" one run and 18 the next. 0/0 is a harmless dud, never garbage.
    int maxDamage = 0;
    int minDamage = 0;

    // SFALL
    explosiveGetDamage(explosive, &minDamage, &maxDamage);

    // Co-op: the blame, the perk and the experience are the arming player's. This runs
    // outside any actor's scope, where gDude is the host.
    int slot = data != nullptr ? *(int*)data : -1;
    ServerActorScope scope(slot >= 0 && playerActorOnline(slot) ? playerActorAt(slot) : nullptr);

    // FIXME: I guess this is a little bit wrong, dude can never be null, I
    // guess it needs to check if owner is dude.
    if (gDude != nullptr) {
        if (perkHasRank(gDude, PERK_DEMOLITION_EXPERT)) {
            maxDamage += perkGetDemolitionExpertBonus();
            minDamage += perkGetDemolitionExpertBonus();
        }
    }

    fprintf(stderr, "[explode] pid=%d holder=%s net=%d -> tile=%d elev=%d dmg=%d-%d\n",
        explosive->pid, owner != nullptr ? objectGetName(owner) : "(ground)",
        owner != nullptr ? owner->netId : explosive->netId, tile, elevation, minDamage, maxDamage);

    if (actionExplode(tile, elevation, minDamage, maxDamage, gDude, animate) == -2) {
        int* armedBy = (int*)internal_malloc(sizeof(*armedBy));
        if (armedBy != nullptr) {
            *armedBy = slot;
        }
        queueAddEvent(50, explosive, armedBy, EVENT_TYPE_EXPLOSION);
    } else {
        objectDestroy(explosive);
    }

    return 1;
}

// 0x4A28E4 queue_premature
static int explosionFailureEventProcess(Object* obj, void* data)
{
    MessageListItem msg;

    // Due to your inept handling, the explosive detonates prematurely.
    msg.num = 4000;
    if (messageListGetItem(&gMiscMessageList, &msg)) {
        presenter()->consoleMessage(msg.text);
    }

    return explosionProcess(obj, data, true);
}

// SFALL: Resolve pending explosives without animation before exit scripts can
// advance time and process their timers.
void queueClearMapExitExplosions()
{
    queueClearByEventType(EVENT_TYPE_EXPLOSION, explosionExit);
    queueClearByEventType(EVENT_TYPE_EXPLOSION_FAILURE, explosionExit);
}

// 0x4A2920 queue_leaving_map
void _queue_leaving_map()
{
    for (EventType eventType = EVENT_TYPE_FIRST; eventType < EVENT_TYPE_COUNT; eventType++) {
        EventTypeDescription* eventTypeDescription = &(gEventTypeDescriptions[eventType]);
        if (eventTypeDescription->clearOnMapExit) {
            queueClearByEventType(eventType, eventTypeDescription->mapExitHandlerProc);
        }
    }
}

// 0x4A294C queue_is_empty
bool queueIsEmpty()
{
    return gQueueListHead == nullptr && !sfall_gl_scr_next_timer_time().has_value();
}

// 0x4A295C queue_find_first
void* queueFindFirstEvent(Object* owner, EventType eventType)
{
    QueueListNode* queueListNode = gQueueListHead;
    while (queueListNode != nullptr) {
        if (owner == queueListNode->owner && eventType == queueListNode->type) {
            gLastFoundQueueListNode = queueListNode;
            return queueListNode->data;
        }
        queueListNode = queueListNode->next;
    }

    gLastFoundQueueListNode = nullptr;
    return nullptr;
}

// 0x4A2994 queue_find_next
void* queueFindNextEvent(Object* owner, EventType eventType)
{
    if (gLastFoundQueueListNode != nullptr) {
        QueueListNode* queueListNode = gLastFoundQueueListNode->next;
        while (queueListNode != nullptr) {
            if (owner == queueListNode->owner && eventType == queueListNode->type) {
                gLastFoundQueueListNode = queueListNode;
                return queueListNode->data;
            }
            queueListNode = queueListNode->next;
        }
    }

    gLastFoundQueueListNode = nullptr;

    return nullptr;
}

// The data of every event of [eventType], in the queue order (the order of
// `queueSave` and `queueLoad`).
std::vector<void*> queueGetEventsData(EventType eventType)
{
    std::vector<void*> data;
    for (QueueListNode* queueListNode = gQueueListHead; queueListNode != nullptr; queueListNode = queueListNode->next) {
        // Same subset as queueSave writes: the callers pair this list with the
        // global save section by position.
        if (queueListNode->type == eventType && !queueEventBelongsToExtra(queueListNode)) {
            data.push_back(queueListNode->data);
        }
    }
    return data;
}

} // namespace fallout
