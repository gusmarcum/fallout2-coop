#include "scripts.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <unordered_map>
#include <vector>

#include "actions.h"
#include "animation.h"
#include "art.h"
#include "automap.h"
#include "combat.h"
#include "content_config.h"
#include "critter.h"
#include "debug.h"
#include "dialog.h"
#include "elevator.h"
#include "endgame.h"
#include "export.h"
#include "game.h"
#include "game_dialog.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "game_sound.h"
#include "game_vars.h"
#include "input.h"
#include "interpreter_extra.h" // scriptHarmReplay
#include "inventory.h" // stealSessionTarget
#include "map.h"
#include "map_defs.h"
#include "memory.h"
#include "message.h"
#include "object.h"
#include "opcode_trace.h"
#include "party_member.h"
#include "pipboy.h"
#include "platform_compat.h"
#include "presenter.h"
#include "proto.h"
#include "server_script_rules.h" // serverMatchFighterFor
#include "server_players.h" // playerActorIs / playerActorMayTransit
#include "proto_instance.h"
#include "queue.h"
#include "scan_unimplemented.h"
#include "script_request_handler.h"
#include "server_loop.h"
#include "sfall_arrays.h"
#include "sfall_global_scripts.h"
#include "sfall_script_hooks.h"
#include "stat.h"
#include "svga.h"
#include "tile.h"
#include "window.h"
#include "window_manager.h"
#include "window_manager_private.h"
#include "worldmap.h"

namespace fallout {

#define SCRIPT_LIST_EXTENT_SIZE 16

// SFALL: Increase number of message lists for scripted dialogs.
// CE: In Sfall this increase is configurable with `BoostScriptDialogLimit`.
#define SCRIPT_DIALOG_MESSAGE_LIST_CAPACITY 10000

typedef struct ScriptsListEntry {
    char name[16];
    int local_vars_num;
} ScriptsListEntry;

typedef struct ScriptListExtent {
    Script scripts[SCRIPT_LIST_EXTENT_SIZE];
    // Number of scripts in the extent
    int length;
    struct ScriptListExtent* next;
} ScriptListExtent;

typedef struct ScriptList {
    ScriptListExtent* head;
    ScriptListExtent* tail;
    // Number of extents in the script list.
    int length;
    int nextScriptId;
} ScriptList;

static Program* scriptsCreateProgramByName(const char* name);
static void _doBkProcesses();
static void _script_chk_critters();
static void _script_chk_timed_events();
static int scriptsClearPendingRequests();
static int scriptLocateProcs(Script* scr);
static int scriptsLoadScriptsList();
static int scriptsFreeScriptsList();
int scriptsGetFileName(int scriptIndex, char* name, size_t size);
static int _scr_header_load();
static int scriptsHandleElevatorRequest();
static int scriptWrite(Script* scr, File* stream);
static int scriptRead(Script* scr, File* stream);
static int scriptListExtentRead(ScriptListExtent* scriptExtent, int expectedLength, File* stream);
static void scriptListExtentClearRuntimeState(ScriptListExtent* scriptExtent);
static int scriptGetNewId(ScriptType scriptType);
static int scriptsRemoveLocalVars(Script* script);
static int scriptsGetMessageList(int messageListId, MessageList** outMessageList);

// 0x50D6B8 Error_2
static char gScriptsErrorText[] = "Error";

// 0x50D6C0
static char gScriptsEmptyText[] = "";

// Number of lines in scripts.lst
//
// 0x51C6AC num_script_indexes
static int _num_script_indexes = 0;

// 0x51C6B0 scr_find_first_idx
static int gScriptsEnumerationScriptIndex = 0;

// 0x51C6B4 scr_find_first_ptr
static ScriptListExtent* gScriptsEnumerationScriptListExtent = nullptr;

// 0x51C6B8 scr_find_first_elev
static MapElevation gScriptsEnumerationElevation = ELEVATION_FIRST;

// 0x51C6BC scrSpatialsEnabled
static bool gSpatialsEnabled = true;

// 0x51C6C0 scriptlists
static ScriptList gScriptLists[SCRIPT_TYPE_COUNT];

struct ScriptSelfOverride {
    Object* object = nullptr;
    int consumeCount = 1;
};

static std::unordered_map<Program*, DetachedScriptContext> detachedScriptContexts;
static std::unordered_map<Program*, ScriptSelfOverride> scriptSelfOverrides;

// 0x51C710 script_path_base
static const char* gScriptsBasePath = "scripts\\";

// 0x51C714 script_engine_running
static bool gScriptsEnabled = false;

// 0x51C718 script_engine_run_critters
static int gCritterProcessingEnabled = 0;

// 0x51C71C script_engine_game_mode
static int gGameModeEnabled = 0;

// Game time in ticks (1/10 second).
//
// 0x51C720 fallout_game_time
static unsigned int gGameTime = 302400;

// 0x51C724 days_in_month
static const int gGameTimeDaysPerMonth[12] = {
    31, // Jan
    28, // Feb
    31, // Mar
    30, // Apr
    31, // May
    30, // Jun
    31, // Jul
    31, // Aug
    30, // Sep
    31, // Oct
    30, // Nov
    31, // Dec
};

// 0x51C758 procTableStrs
const char* gScriptProcNames[SCRIPT_PROC_COUNT] = {
    "no_p_proc",
    "start",
    "spatial_p_proc",
    "description_p_proc",
    "pickup_p_proc",
    "drop_p_proc",
    "use_p_proc",
    "use_obj_on_p_proc",
    "use_skill_on_p_proc",
    "none_x_bad",
    "none_x_bad",
    "talk_p_proc",
    "critter_p_proc",
    "combat_p_proc",
    "damage_p_proc",
    "map_enter_p_proc",
    "map_exit_p_proc",
    "create_p_proc",
    "destroy_p_proc",
    "none_x_bad",
    "none_x_bad",
    "look_at_p_proc",
    "timed_event_p_proc",
    "map_update_p_proc",
    "push_p_proc",
    "is_dropping_p_proc",
    "combat_is_starting_p_proc",
    "combat_is_over_p_proc",
};

// scripts.lst
//
// 0x51C7C8 scriptListInfo
static ScriptsListEntry* gScriptsListEntries = nullptr;

// 0x51C7CC maxScriptNum
static int gScriptsListEntriesLength = 0;

// 0x51C7D4 cur_id
static int gObjectIdCounter = 4;
static int uniqueObjectIdCounter = OBJECT_ID_UNIQUE_START;

// 0x51C7DC count
static int gCritterProcessingIndex = 0;

// 0x51C7E0 last_time_
static int gLastQueueProcessingTime = 0;

// 0x51C7E4 last_light_time
static int gLastMapUpdateTime = 0;

// 0x51C7E8 scrQueueTestObj
static Object* _scrQueueTestObj = nullptr;

// 0x51C7EC scrQueueTestValue
static int _scrQueueTestValue = 0;

static int scriptQueueRemoveSid = -1;
static int scriptQueueRemoveFixedParam = 0;
static bool scriptQueueRemoveUseFixedParam = false;

// 0x51C7F0 err_str
static char* gErrorString = gScriptsErrorText;

// 0x51C7F4 blank_str
static char* gEmptyString = gScriptsEmptyText;

constexpr int OBJECT_ID_PLAYER = 18000;
// Party member IDs are assigned as (pid & 0xFFFFFF) + OBJECT_ID_PLAYER.
constexpr int OBJECT_ID_PARTY_MEMBER_END = OBJECT_ID_PLAYER + 0x01000000;
constexpr int OBJECT_ID_UNIQUE_END = 0x7FFFFFFF;

// 0x664954 scriptState
static ScriptRequests gScriptsRequests;

// 0x664958 gcsd_requests
static CombatStartData gScriptsRequestedCSD;

// 0x664980 gcsd_copy
static CombatStartData gScriptsCSD;

// 0x6649A8
// WHO is riding. The request arrives from the elevator CONTROL's script, so the
// requester in scriptsRequestElevator's signature is that scenery, not a player —
// and the request is DRAINED on a later beat, by which time the verb's
// ServerActorScope is long gone. So capture the acting player here, while the scope
// still makes gDude mean "whoever pressed the button", and let the server's handler
// read it at drain time. Single-player: this is the dude either way.
static Object* gScriptsRequestedElevatorRider;

static int gScriptsRequestedElevatorType;

// 0x6649AC elevLevel
static int gScriptsRequestedElevatorLevel;

// 0x6649B0 tile_num
static int gScriptsRequestedExplosionTile;

// 0x6649B4 elev
static MapElevation gScriptsRequestedExplosionElevation;

// 0x6649B8 min_dmg
static int gScriptsRequestedExplosionMinDamage;

// 0x6649BC max_dmg
static int gScriptsRequestedExplosionMaxDamage;

// 0x6649C0 dialogTarget
static Object* gScriptsRequestedDialogWith;

// 0x6649C4 lootSource
static Object* gScriptsRequestedLootingBy;

// 0x6649C8 lootTarget
static Object* gScriptsRequestedLootingFrom;

// 0x6649CC stealSource
static Object* gScriptsRequestedStealingBy;

// 0x6649D0 stealTarget
static Object* gScriptsRequestedStealingFrom;

// 0x6649D4 script_dialog_msgs
static MessageList gScriptDialogMessageLists[SCRIPT_DIALOG_MESSAGE_LIST_CAPACITY];

// scr.msg
//
// 0x667724 script_message_file
static MessageList gScrMessageList;

// 0x667748 lasttime
static int gLastBackgroundProcessTime;

// 0x66774C last_is_set
static bool gBackgroundProcessTimeInitialized;

// 0x667750 tempStr1
static char gDebugScriptFileName[20];

static constexpr int startTimeToTicks(int time)
{
    return ((time / 100) * 60 + time % 100) * 600;
}

static constexpr int kDefaultStartTime = 824;
static constexpr int kDefaultStartTimeTicks = startTimeToTicks(kDefaultStartTime);

static int gStartYear;
static int gStartMonth;
static int gStartDay;
static int gStartTimeTicks;

static int gMovieTimerArtimer1;
static int gMovieTimerArtimer2;
static int gMovieTimerArtimer3;
static int gMovieTimerArtimer4;

// Returns game time in ticks (1/10 second).
//
// 0x4A3330 game_time
unsigned int gameTimeGetTime()
{
    return gGameTime;
}

// 0x4A3338
void gameTimeGetDate(int* monthPtr, int* dayPtr, int* yearPtr)
{
    int year = (gGameTime / GAME_TIME_TICKS_PER_DAY + gStartDay) / 365 + gStartYear;
    int month = gStartMonth;
    int day = (gGameTime / GAME_TIME_TICKS_PER_DAY + gStartDay) % 365;

    while (1) {
        int daysInMonth = gGameTimeDaysPerMonth[month];
        if (day < daysInMonth) {
            break;
        }

        month++;
        day -= daysInMonth;

        if (month == 12) {
            year++;
            month = 0;
        }
    }

    if (dayPtr != nullptr) {
        *dayPtr = day + 1;
    }

    if (monthPtr != nullptr) {
        *monthPtr = month + 1;
    }

    if (yearPtr != nullptr) {
        *yearPtr = year;
    }
}

// Returns game hour/minute in military format (hhmm).
//
// Examples:
// - 8:00 A.M. -> 800
// - 3:00 P.M. -> 1500
// - 11:59 P.M. -> 2359
//
// 0x4A33C8 game_time_hour
int gameTimeGetHour()
{
    return 100 * ((gGameTime / 600) / 60 % 24) + (gGameTime / 600) % 60;
}

// Returns time string (h:mm)
//
// 0x4A3420
char* gameTimeGetTimeString()
{
    // 0x66772C
    static char hour_str[7];

    snprintf(hour_str, sizeof(hour_str), "%d:%02d", (gGameTime / 600) / 60 % 24, (gGameTime / 600) % 60);
    return hour_str;
}

// TODO: Make unsigned.
//
// 0x4A347C
void gameTimeSetTime(unsigned int time)
{
    if (time == 0) {
        time = 1;
    }

    gGameTime = time;
}

// 0x4A34CC inc_game_time
void gameTimeAddTicks(int ticks)
{
    gGameTime += ticks;

    bool shouldProcessGameTimeEvent = false;

    unsigned int year = gGameTime / GAME_TIME_TICKS_PER_YEAR;
    if (year >= 13) {
        if (serverDedicatedActive()) {
            // Server survival (MP_PROPOSAL.md Ch 9.2-S2): the sim clock advances
            // every beat, so vanilla's 13-year timeout is reachable on a
            // long-lived dedicated server — and quit=2 would take the whole
            // server down under every connected player. Suppress + log; a
            // freeplay policy hook is banked (OPEN-Q #10).
            //
            // Latched: this branch is re-entered on EVERY tick once the clock
            // passes 13 years (vanilla never had to care — it quit).
            static bool loggedYearLimit = false;
            if (!loggedYearLimit) {
                loggedYearLimit = true;
                debugPrint("server: 13-year game-clock limit reached — vanilla endgame suppressed\n");
            }
        } else {
            endgameSetupDeathEnding(ENDGAME_DEATH_ENDING_REASON_TIMEOUT);
            fprintf(stderr, "f2_server: terminal quit set by the 13-year game-clock ending\n");
            _game_user_wants_to_quit = GAME_QUIT_REQUEST_MAIN_MENU;
        }
    }

    // FIXME: This condition will never be true.
    if (shouldProcessGameTimeEvent) {
        gameTimeEventProcess(nullptr, nullptr);
    }
}

// 0x4A3518 inc_game_time_in_seconds
void gameTimeAddSeconds(int seconds)
{
    // NOTE: Uninline.
    gameTimeAddTicks(seconds * 10);
}

// 0x4A3570 gtime_q_add
int gameTimeScheduleUpdateEvent()
{
    // ticks until midnight
    int delay = 10 * (60 * (60 - (gGameTime / 600) % 60 - 1) + 3600 * (24 - (gGameTime / 600) / 60 % 24 - 1) + 60);
    if (queueAddEvent(delay, nullptr, nullptr, EVENT_TYPE_GAME_TIME) == -1) {
        return -1;
    }

    if (gMapHeader.name[0] != '\0') {
        if (queueAddEvent(600, nullptr, nullptr, EVENT_TYPE_MAP_UPDATE_EVENT) == -1) {
            return -1;
        }
    }

    return 0;
}

// 0x4A3620 gtime_q_process
int gameTimeEventProcess(Object* obj, void* data)
{
    GameMovie movie_index = MOVIE_INVALID;

    debugPrint("\nQUEUE PROCESS: Midnight!");

    if (gameMovieIsPlaying()) {
        return 0;
    }

    objectUnjamAll();

    if (!_gdialogActive()) {
        _scriptsCheckGameEvents(&movie_index, -1);
    }

    // Co-op: radiation is per-actor, so drive the rad check for every player, not
    // just the host.
    int stopProcess = 0;
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* actor = playerActorAt(slot);
        if (actor != nullptr) {
            stopProcess = critterCheckRadiationEvent(actor);
        }
    }

    queueClearByEventType(EVENT_TYPE_GAME_TIME, nullptr);

    gameTimeScheduleUpdateEvent();

    if (movie_index != MOVIE_INVALID) {
        stopProcess = 1;
    }

    return stopProcess;
}

// 0x4A3690
int _scriptsCheckGameEvents(GameMovie* moviePtr, int window)
{
    GameMovie movie = MOVIE_INVALID;
    GameMovieFlags movieFlags = GameMovieFlags::FadeIn | GameMovieFlags::FadeOut | GameMovieFlags::PauseMusic;
    bool endgame = false;
    bool adjustRep = false;

    bool disableArroyoEvents;
    configGetBool(&gContentConfig, CONTENT_CONFIG_MISC_SECTION, "disable_arroyo_events", &disableArroyoEvents, false);
    if (!disableArroyoEvents) {
        int day = gGameTime / GAME_TIME_TICKS_PER_DAY;

        if (gameGetGlobalVar(GVAR_ENEMY_ARROYO)) {
            movie = MOVIE_AFAILED;
            movieFlags = GameMovieFlags::FadeIn | GameMovieFlags::StopMusic;
            endgame = true;
        } else {
            if (day >= gMovieTimerArtimer4 || gameGetGlobalVar(GVAR_FALLOUT_2) >= 3) {
                movie = MOVIE_ARTIMER4;
                if (!gameMovieIsSeen(MOVIE_ARTIMER4)) {
                    adjustRep = true;
                    wmAreaSetVisibleState(CITY_ARROYO, CITY_STATE_UNKNOWN, true);
                    wmAreaSetVisibleState(CITY_DESTROYED_ARROYO, CITY_STATE_KNOWN, true);
                    wmAreaMarkVisitedState(CITY_DESTROYED_ARROYO, VisitedState::Visited);
                }
            } else if (day >= gMovieTimerArtimer3 && gameGetGlobalVar(GVAR_FALLOUT_2) != 3) {
                adjustRep = true;
                movie = MOVIE_ARTIMER3;
            } else if (day >= gMovieTimerArtimer2 && gameGetGlobalVar(GVAR_FALLOUT_2) != 3) {
                adjustRep = true;
                movie = MOVIE_ARTIMER2;
            } else if (day >= gMovieTimerArtimer1 && gameGetGlobalVar(GVAR_FALLOUT_2) != 3) {
                adjustRep = true;
                movie = MOVIE_ARTIMER1;
            }
        }
    }

    if (movie != MOVIE_INVALID) {
        if (gameMovieIsSeen(movie)) {
            movie = MOVIE_INVALID;
        } else {
            if (window != -1) {
                windowHide(window);
            }

            gameMoviePlay(movie, movieFlags);

            if (window != -1) {
                windowShow(window);
            }

            if (adjustRep) {
                int rep = gameGetGlobalVar(GVAR_TOWN_REP_ARROYO);
                gameSetGlobalVar(GVAR_TOWN_REP_ARROYO, rep - 15);
            }
        }
    }

    if (endgame) {
        fprintf(stderr, "f2_server: terminal quit set by _scriptsCheckGameEvents"
                        " (GVAR_ENEMY_ARROYO — the Arroyo-destroyed ending)\n");
        _game_user_wants_to_quit = GAME_QUIT_REQUEST_MAIN_MENU;
    } else {
        presenter()->worldInvalidate();
    }

    if (moviePtr != nullptr) {
        *moviePtr = movie;
    }

    return 0;
}

// 0x4A382C src_map_q_process
int mapUpdateEventProcess(Object* obj, void* data)
{
    scriptsExecMapUpdateScripts(SCRIPT_PROC_MAP_UPDATE);

    queueClearByEventType(EVENT_TYPE_MAP_UPDATE_EVENT, nullptr);

    if (gMapHeader.name[0] == '\0') {
        return 0;
    }

    if (queueAddEvent(600, nullptr, nullptr, EVENT_TYPE_MAP_UPDATE_EVENT) != -1) {
        return 0;
    }

    return -1;
}

// 0x4A386C new_obj_id
int scriptsNewObjectId()
{
    Object* ptr;

    do {
        gObjectIdCounter++;
        ptr = objectFindFirst();

        while (ptr) {
            if (gObjectIdCounter == ptr->id) {
                break;
            }

            ptr = objectFindNext();
        }
    } while (ptr);

    // SFALL: Skip party members' IDs ((pid & 0xFFFFFF) + 18000). The original
    // only reports picking one; the new object could then share its ID with a
    // party member, and items with IDs in that range don't stack.
    if (gObjectIdCounter >= OBJECT_ID_PLAYER && gObjectIdCounter < OBJECT_ID_PARTY_MEMBER_END) {
        gObjectIdCounter = OBJECT_ID_PARTY_MEMBER_END - 1;
        return scriptsNewObjectId();
    }

    // SFALL: The original increments the counter once more here, returning an
    // ID that wasn't checked against the existing objects.

    return gObjectIdCounter;
}

bool scriptsIsUniqueObjectId(int objectId)
{
    return objectId > OBJECT_ID_UNIQUE_START
        || (objectId >= OBJECT_ID_PLAYER && objectId < OBJECT_ID_PARTY_MEMBER_END);
}

int scriptsNewUniqueObjectId()
{
    if (uniqueObjectIdCounter >= OBJECT_ID_UNIQUE_END) {
        uniqueObjectIdCounter = OBJECT_ID_UNIQUE_START;
    }

    uniqueObjectIdCounter++;
    return uniqueObjectIdCounter;
}

int scriptsGetUniqueObjectIdCounter()
{
    return uniqueObjectIdCounter;
}

void scriptsResetUniqueObjectIdCounter()
{
    uniqueObjectIdCounter = OBJECT_ID_UNIQUE_START;
}

void scriptsRestoreUniqueObjectIdCounter(int savedCounter)
{
    if (savedCounter >= OBJECT_ID_UNIQUE_START && savedCounter <= OBJECT_ID_UNIQUE_END) {
        uniqueObjectIdCounter = savedCounter;
    } else {
        uniqueObjectIdCounter = OBJECT_ID_UNIQUE_START;
    }
}

int scriptsSetUniqueObjectId(Object* object)
{
    if (object == nullptr) {
        return -1;
    }

    if (scriptsIsUniqueObjectId(object->id)) {
        return object->id;
    }

    object->id = scriptsNewUniqueObjectId();
    scriptsSyncObjectId(object);
    return object->id;
}

void scriptsSyncObjectId(Object* object)
{
    if (object == nullptr || object->sid == -1) {
        return;
    }

    Script* script;
    if (scriptGetScript(object->sid, &script) != -1) {
        script->ownerId = object->id;
    }
}

bool scriptIsSavable(const Script* script)
{
    if ((script->flags & SCRIPT_FLAG_NO_SAVE) != SCRIPT_FLAG_NONE) {
        return false;
    }

    if (script->owner != nullptr && !objectIsSavable(script->owner)) {
        return false;
    }

    return true;
}

// 0x4A390C src_find_sid_from_program
int scriptGetSid(Program* program)
{
    for (ScriptType type = SCRIPT_TYPE_FIRST; type < SCRIPT_TYPE_COUNT; type++) {
        ScriptListExtent* extent = gScriptLists[type].head;
        while (extent != nullptr) {
            for (int index = 0; index < extent->length; index++) {
                Script* script = &(extent->scripts[index]);
                if (script->program == program) {
                    return script->sid;
                }
            }
            extent = extent->next;
        }
    }

    return -1;
}

// 0x4A39AC
Object* scriptGetSelf(Program* program)
{
    int sid = scriptGetSid(program);

    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        return nullptr;
    }

    if (script->owner != nullptr) {
        return script->owner;
    }

    if (scriptTypeFromSid(sid) != SCRIPT_TYPE_SPATIAL) {
        return nullptr;
    }

    Object* object;
    objectCreateWithFrmIdProtoId(&object, InterfaceFrameId::ExitGridMarker, ProtoId::Empty());
    objectHide(object, nullptr);
    _obj_toggle_flat(object, nullptr);
    object->sid = sid;

    // NOTE: Redundant, we've already obtained script earlier. Probably
    // inlining.
    Script* spatialScript;
    if (scriptGetScript(sid, &spatialScript) == -1) {
        // FIXME: this is clearly an error, but I guess it's never reached since
        // we've already obtained script for given sid earlier.
        return (Object*)-1;
    }

    object->id = scriptsNewObjectId();
    spatialScript->ownerId = object->id;
    spatialScript->owner = object;

    for (MapElevation elevation = ELEVATION_FIRST; elevation < ELEVATION_COUNT; elevation++) {
        Script* spatialIter = scriptGetFirstSpatialScript(elevation);
        while (spatialIter != nullptr) {
            if (spatialIter == script) {
                objectSetLocation(object, builtTileGetTile(script->sp.built_tile), elevation, nullptr);
                return object;
            }
            spatialIter = scriptGetNextSpatialScript();
        }
    }

    return object;
}

bool scriptDetachedContextRegister(Program* program, DetachedScriptOwnerKind ownerKind)
{
    if (program == nullptr) {
        return false;
    }

    DetachedScriptContext context;
    context.program = program;
    context.ownerKind = ownerKind;
    auto result = detachedScriptContexts.emplace(program, std::move(context));
    assert(result.second);
    return result.second;
}

void scriptDetachedContextUnregister(Program* program)
{
    detachedScriptContexts.erase(program);
    scriptSelfOverrides.erase(program);
}

bool scriptDetachedContextSetFixedParam(Program* program, int fixedParam)
{
    auto it = detachedScriptContexts.find(program);
    if (it == detachedScriptContexts.end()) {
        return false;
    }

    it->second.fixedParam = fixedParam;
    return true;
}

bool scriptContextResolve(Program* program, ScriptContextRef* out)
{
    if (program == nullptr || out == nullptr) {
        return false;
    }

    int sid = scriptGetSid(program);

    Script* script;
    if (scriptGetScript(sid, &script) != -1) {
        out->kind = ScriptContextKind::NormalScript;
        out->script = script;
        out->detached = nullptr;
        return true;
    }

    auto it = detachedScriptContexts.find(program);
    if (it != detachedScriptContexts.end()) {
        out->kind = ScriptContextKind::DetachedProgram;
        out->script = nullptr;
        out->detached = &(it->second);
        return true;
    }

    return false;
}

bool scriptContextSetOverrideSelf(Program* program, Object* object)
{
    if (program == nullptr) {
        return false;
    }

    if (object == nullptr) {
        scriptSelfOverrides.erase(program);
        return true;
    }

    auto it = scriptSelfOverrides.find(program);
    if (it != scriptSelfOverrides.end()) {
        if (it->second.object == object) {
            it->second.consumeCount = 2;
        } else {
            it->second.object = object;
            it->second.consumeCount = 1;
        }
    } else {
        scriptSelfOverrides.emplace(program, ScriptSelfOverride { object, 1 });
    }

    return true;
}

bool scriptContextConsumeOverrideSelf(Program* program, Object** objectPtr)
{
    if (program == nullptr) {
        return false;
    }

    auto it = scriptSelfOverrides.find(program);
    if (it == scriptSelfOverrides.end() || it->second.object == nullptr) {
        return false;
    }

    if (objectPtr != nullptr) {
        *objectPtr = it->second.object;
    }

    it->second.consumeCount--;
    if (it->second.consumeCount <= 0) {
        scriptSelfOverrides.erase(it);
    } else {
        assert(it->second.consumeCount == 1);
    }

    return true;
}

bool scriptContextSetReturnValue(Program* program, int value)
{
    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        return false;
    }

    if (context.kind == ScriptContextKind::NormalScript) {
        context.script->returnValue = value;
    } else {
        context.detached->returnValue = value;
    }

    return true;
}

bool scriptContextTakeReturnValue(Program* program, int* valuePtr)
{
    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        return false;
    }

    if (context.kind == ScriptContextKind::NormalScript) {
        if (valuePtr != nullptr) {
            *valuePtr = context.script->returnValue;
        }
        return true;
    }

    int value = context.detached->returnValue;
    context.detached->returnValue = 0;
    if (valuePtr != nullptr) {
        *valuePtr = value;
    }
    return true;
}

bool scriptContextGetLocalVar(Program* program, int variable, ProgramValue& value)
{
    if (variable < 0) {
        value.opcode = VALUE_TYPE_INT;
        value.integerValue = -1;
        return false;
    }

    Object* overrideSelf = nullptr;
    if (scriptContextConsumeOverrideSelf(program, &overrideSelf)) {
        if (overrideSelf != nullptr && overrideSelf->sid != -1) {
            return scriptGetLocalVar(overrideSelf->sid, variable, value) != -1;
        }
    }

    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        value.opcode = VALUE_TYPE_INT;
        value.integerValue = -1;
        return false;
    }

    if (context.kind == ScriptContextKind::NormalScript) {
        int sid = context.script->sid;
        return scriptGetLocalVar(sid, variable, value) != -1;
    }

    value.opcode = VALUE_TYPE_INT;
    value.integerValue = -1;
    return false;
}

bool scriptContextSetLocalVar(Program* program, int variable, const ProgramValue& value)
{
    if (variable < 0) {
        return false;
    }

    Object* overrideSelf = nullptr;
    if (scriptContextConsumeOverrideSelf(program, &overrideSelf)) {
        if (overrideSelf != nullptr && overrideSelf->sid != -1) {
            ProgramValue mutableValue = value;
            return scriptSetLocalVar(overrideSelf->sid, variable, mutableValue) != -1;
        }
    }

    ScriptContextRef context;
    if (!scriptContextResolve(program, &context)) {
        return false;
    }

    if (context.kind == ScriptContextKind::NormalScript) {
        int sid = context.script->sid;
        ProgramValue mutableValue = value;
        return scriptSetLocalVar(sid, variable, mutableValue) != -1;
    }

    return false;
}

// 0x4A3B0C scr_set_objs
int scriptSetObjects(int sid, Object* source, Object* target)
{
    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        return -1;
    }

    script->source = source;
    script->target = target;

    return 0;
}

// 0x4A3B34 src_set_ext_param
void scriptSetFixedParam(int sid, int value)
{
    Script* script;
    if (scriptGetScript(sid, &script) != -1) {
        script->fixedParam = value;
    }
}

// 0x4A3B54 scr_set_action_param
int scriptSetActionBeingUsed(int sid, int value)
{
    Script* scr;

    if (scriptGetScript(sid, &scr) == -1) {
        return -1;
    }

    scr->actionBeingUsed = value;

    return 0;
}

// 0x4A3B74 loadProgram
static Program* scriptsCreateProgramByName(const char* name)
{
    char path[COMPAT_MAX_PATH];

    strcpy(path, _cd_path_base);
    strcat(path, gScriptsBasePath);
    strcat(path, name);
    strcat(path, ".int");

    return programCreateByPath(path);
}

// 0x4A3C2C
static void _doBkProcesses()
{
    if (!gBackgroundProcessTimeInitialized) {
        gLastBackgroundProcessTime = _get_bk_time();
        gBackgroundProcessTimeInitialized = 1;
    }

    int currentTime = _get_bk_time();
    if (gScriptsEnabled) {
        gLastBackgroundProcessTime = currentTime;

        // NOTE: There is a loop at 0x4A3C64, consisting of one iteration, going
        // downwards from 1.
        for (int index = 0; index < 1; index++) {
            _updatePrograms();
        }
    }

    scriptWindowUpdateAll();

    if (gScriptsEnabled && gCritterProcessingEnabled) {
        // SFALL: Fix to prevent the execution of critter_p_proc and game events
        // when playing movies.
        if (!_gdialogActive() && !gameMovieIsPlaying()) {
            _script_chk_critters();
            _script_chk_timed_events();
        }
    }
}

// 0x4A3CA0
void (*gScriptsAfterCritterHeartbeat)(int sid) = nullptr;

static void _script_chk_critters()
{
    // F2_TRACE_AGGRO: out-of-combat aggro cadence. This is a ROUND-ROBIN — one
    // critter's critter_p_proc per background tick — and it is skipped wholesale
    // while any player is in dialog or in combat. In co-op both are global, so a
    // suppressed tick means NO wild critter perceives ANY player this beat. The
    // fire line reports the cycle length (scriptsCount) = the dilution factor
    // that decides how often a given ant gets to poll perception at all.
    if (getenv("F2_TRACE_AGGRO") != nullptr && (_gdialogActive() || isInCombat())) {
        fprintf(stderr, "[aggro] heartbeat SUPPRESSED: gdialog=%d inCombat=%d (no critter perceives players this tick)\n",
            _gdialogActive() ? 1 : 0, isInCombat() ? 1 : 0);
    }

    if (!_gdialogActive() && !isInCombat()) {
        ScriptList* scriptList;
        ScriptListExtent* scriptListExtent;

        int scriptsCount = 0;

        scriptList = &(gScriptLists[SCRIPT_TYPE_CRITTER]);
        scriptListExtent = scriptList->head;
        while (scriptListExtent != nullptr) {
            scriptsCount += scriptListExtent->length;
            scriptListExtent = scriptListExtent->next;
        }

        gCritterProcessingIndex += 1;
        if (gCritterProcessingIndex >= scriptsCount) {
            gCritterProcessingIndex = 0;
        }

        if (gCritterProcessingIndex < scriptsCount) {
            ScriptProc proc = isInCombat() ? SCRIPT_PROC_COMBAT : SCRIPT_PROC_CRITTER;
            int extentIndex = gCritterProcessingIndex / SCRIPT_LIST_EXTENT_SIZE;
            int scriptIndex = gCritterProcessingIndex % SCRIPT_LIST_EXTENT_SIZE;

            scriptList = &(gScriptLists[SCRIPT_TYPE_CRITTER]);
            scriptListExtent = scriptList->head;
            while (scriptListExtent != nullptr && extentIndex != 0) {
                extentIndex -= 1;
                scriptListExtent = scriptListExtent->next;
            }

            if (scriptListExtent != nullptr) {
                Script* script = &(scriptListExtent->scripts[scriptIndex]);
                if (getenv("F2_TRACE_AGGRO") != nullptr) {
                    fprintf(stderr, "[aggro] heartbeat tick: firing sid=%d (%d/%d critters this cycle)\n",
                        script->sid, gCritterProcessingIndex, scriptsCount);
                }
                int sid = script->sid;
                // Whoever is having their pockets picked stands still for it, on a server
                // that goes on for everybody else (inventory.h, stealSessionOpen).
                if (script->owner == nullptr || script->owner != stealSessionTarget()) {
                    scriptExecProc(sid, proc);
                    if (gScriptsAfterCritterHeartbeat != nullptr) {
                        gScriptsAfterCritterHeartbeat(sid);
                    }
                }
            }
        }
    }
}

// TODO: Check.
//
// 0x4A3D84
static void _script_chk_timed_events()
{
    int currentTime = _get_bk_time();

    bool shouldProcessQueue = false;
    if (!isInCombat()) {
        shouldProcessQueue = true;
    }

    if (gameGetState() != GameState::DialogActive) {
        if (getTicksBetween(currentTime, gLastMapUpdateTime) >= 30000) {
            gLastMapUpdateTime = currentTime;
            scriptsExecMapUpdateScripts(SCRIPT_PROC_MAP_UPDATE);
        }
    } else {
        shouldProcessQueue = false;
    }

    if (getTicksBetween(currentTime, gLastQueueProcessingTime) >= 100) {
        gLastQueueProcessingTime = currentTime;
        if (!isInCombat()) {
            gGameTime += 1;
        }
        shouldProcessQueue = true;
    }

    if (shouldProcessQueue) {
        while (!queueIsEmpty()) {
            if (gameTimeGetTime() < queueGetNextEventTime()) {
                break;
            }

            queueProcessEvents();
        }
    }
}

// 0x4A3E30
void _scrSetQueueTestVals(Object* obj, int value)
{
    _scrQueueTestObj = obj;
    _scrQueueTestValue = value;
}

// 0x4A3E3C
int _scrQueueRemoveFixed(Object* obj, void* data)
{
    ScriptEvent* scriptEvent = (ScriptEvent*)data;
    return obj == _scrQueueTestObj && scriptEvent->fixedParam == _scrQueueTestValue;
}

static int scriptQueueRemoveBySid(Object* /*obj*/, void* data)
{
    ScriptEvent* scriptEvent = (ScriptEvent*)data;
    if (scriptEvent->sid != scriptQueueRemoveSid) {
        return 0;
    }

    if (scriptQueueRemoveUseFixedParam && scriptEvent->fixedParam != scriptQueueRemoveFixedParam) {
        return 0;
    }

    return 1;
}

// 0x4A3E60
int scriptAddTimerEvent(int sid, int delay, int param)
{
    ScriptEvent* scriptEvent = (ScriptEvent*)internal_malloc(sizeof(*scriptEvent));
    if (scriptEvent == nullptr) {
        return -1;
    }

    scriptEvent->sid = sid;
    scriptEvent->fixedParam = param;

    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        internal_free(scriptEvent);
        return -1;
    }

    if (queueAddEvent(delay, script->owner, scriptEvent, EVENT_TYPE_SCRIPT) == -1) {
        internal_free(scriptEvent);
        return -1;
    }

    return 0;
}

int scriptRemoveTimerEvents(int sid, int fixedParam)
{
    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        return -1;
    }
    (void)script;

    scriptQueueRemoveSid = sid;
    scriptQueueRemoveFixedParam = fixedParam;
    scriptQueueRemoveUseFixedParam = true;
    queueClearByEventType(EVENT_TYPE_SCRIPT, scriptQueueRemoveBySid);
    scriptQueueRemoveSid = -1;
    scriptQueueRemoveUseFixedParam = false;

    return 0;
}

int scriptRemoveAllTimerEvents(int sid)
{
    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        return -1;
    }
    (void)script;

    scriptQueueRemoveSid = sid;
    scriptQueueRemoveUseFixedParam = false;
    queueClearByEventType(EVENT_TYPE_SCRIPT, scriptQueueRemoveBySid);
    scriptQueueRemoveSid = -1;

    return 0;
}

// 0x4A3EDC
int scriptEventWrite(File* stream, void* data)
{
    ScriptEvent* scriptEvent = (ScriptEvent*)data;

    if (fileWriteInt32(stream, scriptEvent->sid) == -1) return -1;
    if (fileWriteInt32(stream, scriptEvent->fixedParam) == -1) return -1;

    return 0;
}

// 0x4A3F04
int scriptEventRead(File* stream, void** dataPtr)
{
    ScriptEvent* scriptEvent = (ScriptEvent*)internal_malloc(sizeof(*scriptEvent));
    if (scriptEvent == nullptr) {
        return -1;
    }

    if (fileReadInt32(stream, &(scriptEvent->sid)) == -1) goto err;
    if (fileReadInt32(stream, &(scriptEvent->fixedParam)) == -1) goto err;

    *dataPtr = scriptEvent;

    return 0;

err:

    // there is a memory leak in original code, free is not called
    internal_free(scriptEvent);

    return -1;
}

// 0x4A3F4C
int scriptEventProcess(Object* obj, void* data)
{
    ScriptEvent* scriptEvent = (ScriptEvent*)data;

    Script* script;
    if (scriptGetScript(scriptEvent->sid, &script) == -1) {
        return 0;
    }

    script->fixedParam = scriptEvent->fixedParam;

    // A boxing match runs on timers, and all of them mean the player in the ring.
    Program* program = script->program;
    // A scene one player's answer started goes on with that player.
    int sid = scriptEvent->sid;
    int fixedParam = scriptEvent->fixedParam;
    Object* actor = serverSceneTimerBegin(sid, fixedParam);
    Object* fighter = serverMatchFighterFor(program);
    ServerActorScope scope(fighter != nullptr ? fighter : actor);
    // A scene of an extra player that runs on the player script runs on it as their own.
    Object* first = playerActorAt(0);
    ServerPlayerScript own(first != nullptr && sid == first->sid ? actor : nullptr);

    scriptExecProc(sid, SCRIPT_PROC_TIMED);
    serverSceneTimerEnd();
    serverMatchTimerRan(program, fixedParam);

    return 0;
}

// 0x4A3F80
static int scriptsClearPendingRequests()
{
    gScriptsRequests = SCRIPT_REQUEST_NONE;
    return 0;
}

// NOTE: Inlined.
//
// 0x4A3F90
int _scripts_clear_combat_requests(Script* script)
{
    if ((gScriptsRequests & SCRIPT_REQUEST_COMBAT) != SCRIPT_REQUEST_NONE && gScriptsRequestedCSD.attacker == script->owner) {
        gScriptsRequests &= ~(SCRIPT_REQUEST_COMBAT_LOCKED | SCRIPT_REQUEST_COMBAT);
    }
    return 0;
}

static int scriptsHandleElevatorRequest()
{
    int map = static_cast<int>(gMapHeader.index);
    int elevation = gScriptsRequestedElevatorLevel;
    int tile = -1;

    if (scriptRequestHandler()->elevatorSelect(gScriptsRequestedElevatorType, &map, &elevation, &tile) == -1) {
        return -1;
    }

    if (tile == -1) {
        return -1;
    }

    scriptRequestHandler()->automapSave();

    // The ride itself is elevatorRideApply (elevator_data.cc, f2_core): the
    // dedicated server has no picker screen and drives the same function from
    // its own wire verb, so both paths have to be the same code.
    elevatorRideApply(scriptsRequestedElevatorRider(), map, elevation, tile);

    return 0;
}

// 0x4A3FB4
int scriptsHandleRequests()
{
    if (gScriptsRequests == SCRIPT_REQUEST_NONE) {
        return 0;
    }

    if ((gScriptsRequests & SCRIPT_REQUEST_COMBAT) != SCRIPT_REQUEST_NONE) {
        if (!_action_explode_running()) {
            // entering combat
            gScriptsRequests &= ~(SCRIPT_REQUEST_COMBAT_LOCKED | SCRIPT_REQUEST_COMBAT);
            memcpy(&gScriptsCSD, &gScriptsRequestedCSD, sizeof(gScriptsCSD));

            if ((gScriptsRequests & SCRIPT_REQUEST_COMBAT_NO_DATA) != SCRIPT_REQUEST_NONE) {
                gScriptsRequests &= ~SCRIPT_REQUEST_COMBAT_NO_DATA;
                _combat(nullptr);
            } else {
                _combat(&gScriptsCSD);
                memset(&gScriptsCSD, 0, sizeof(gScriptsCSD));
            }
        }
    }

    if ((gScriptsRequests & SCRIPT_REQUEST_TOWN_MAP) != SCRIPT_REQUEST_NONE) {
        gScriptsRequests &= ~SCRIPT_REQUEST_TOWN_MAP;
        scriptRequestHandler()->townMap();
    }

    if ((gScriptsRequests & SCRIPT_REQUEST_WORLD_MAP) != SCRIPT_REQUEST_NONE) {
        gScriptsRequests &= ~SCRIPT_REQUEST_WORLD_MAP;
        scriptRequestHandler()->worldMap();
    }

    if ((gScriptsRequests & SCRIPT_REQUEST_ELEVATOR) != SCRIPT_REQUEST_NONE) {
        gScriptsRequests &= ~SCRIPT_REQUEST_ELEVATOR;
        scriptsHandleElevatorRequest();
    }

    if ((gScriptsRequests & SCRIPT_REQUEST_EXPLOSION) != SCRIPT_REQUEST_NONE) {
        gScriptsRequests &= ~SCRIPT_REQUEST_EXPLOSION;
        actionExplode(gScriptsRequestedExplosionTile, gScriptsRequestedExplosionElevation, gScriptsRequestedExplosionMinDamage, gScriptsRequestedExplosionMaxDamage, nullptr, 1);
    }

    if ((gScriptsRequests & SCRIPT_REQUEST_DIALOG) != SCRIPT_REQUEST_NONE) {
        gScriptsRequests &= ~SCRIPT_REQUEST_DIALOG;
        scriptRequestHandler()->dialogEnter(gScriptsRequestedDialogWith);
    }

    scriptsHandlePendingEndgameSlideshow();

    if ((gScriptsRequests & SCRIPT_REQUEST_LOOTING) != SCRIPT_REQUEST_NONE) {
        gScriptsRequests &= ~SCRIPT_REQUEST_LOOTING;
        scriptRequestHandler()->looting(gScriptsRequestedLootingBy, gScriptsRequestedLootingFrom);
    }

    if ((gScriptsRequests & SCRIPT_REQUEST_STEALING) != SCRIPT_REQUEST_NONE) {
        gScriptsRequests &= ~SCRIPT_REQUEST_STEALING;
        scriptRequestHandler()->stealing(gScriptsRequestedStealingBy, gScriptsRequestedStealingFrom);
    }

    DeleteAllTempArrays();

    return 0;
}

bool scriptsHandlePendingEndgameSlideshow()
{
    if ((gScriptsRequests & SCRIPT_REQUEST_ENDGAME) == SCRIPT_REQUEST_NONE) {
        return false;
    }

    gScriptsRequests &= ~SCRIPT_REQUEST_ENDGAME;
    scriptRequestHandler()->endgame();
    return true;
}

// 0x4A43A0
int _scripts_check_state_in_combat()
{
    if ((gScriptsRequests & SCRIPT_REQUEST_ELEVATOR) != SCRIPT_REQUEST_NONE) {
        scriptsHandleElevatorRequest();
    }

    if ((gScriptsRequests & SCRIPT_REQUEST_LOOTING) != SCRIPT_REQUEST_NONE) {
        scriptRequestHandler()->looting(gScriptsRequestedLootingBy, gScriptsRequestedLootingFrom);
    }

    // NOTE: Uninline.
    scriptsClearPendingRequests();

    return 0;
}

// 0x4A457C
int scriptsRequestCombat(CombatStartData* combat)
{
    if ((gScriptsRequests & SCRIPT_REQUEST_COMBAT_LOCKED) != SCRIPT_REQUEST_NONE) {
        return -1;
    }

    if (combat) {
        memcpy(&gScriptsRequestedCSD, combat, sizeof(gScriptsRequestedCSD));
    } else {
        gScriptsRequests |= SCRIPT_REQUEST_COMBAT_NO_DATA;
    }

    gScriptsRequests |= SCRIPT_REQUEST_COMBAT;

    return 0;
}

// Likely related to random encounter, ala scriptsRequestRandomEncounter RELEASE
//
// 0x4A45D4
void _scripts_request_combat_locked(CombatStartData* combat)
{
    if (combat != nullptr) {
        memcpy(&gScriptsRequestedCSD, combat, sizeof(gScriptsRequestedCSD));
    } else {
        gScriptsRequests |= SCRIPT_REQUEST_COMBAT_NO_DATA;
    }

    gScriptsRequests |= (SCRIPT_REQUEST_COMBAT_LOCKED | SCRIPT_REQUEST_COMBAT);
}

// 0x4A461C
void scripts_request_townmap()
{
    if (isInCombat()) {
        _game_user_wants_to_quit = GAME_QUIT_REQUEST_END_COMBAT;
    }

    gScriptsRequests |= SCRIPT_REQUEST_TOWN_MAP;
}

// request_world_map()
// 0x4A4644
void scriptsRequestWorldMap()
{
    if (isInCombat()) {
        _game_user_wants_to_quit = GAME_QUIT_REQUEST_END_COMBAT;
    }

    gScriptsRequests |= SCRIPT_REQUEST_WORLD_MAP;
}

// scripts_request_elevator
// 0x4A466C
int scriptsRequestElevator(Object* obj, int elevatorType)
{
    int elevatorLevel = gElevation;

    int tile = obj->tile;
    if (tile == -1) {
        debugPrint("\nError: scripts_request_elevator! Bad tile num");
        return -1;
    }

    // In the following code we are looking for an elevator. 5 tiles in each direction
    tile = tile - (HEX_GRID_WIDTH * 5) - 5; // left upper corner

    Object* elevator;
    for (int y = -5; y < 5; y++) {
        for (int x = -5; x < 5; x++) {
            elevator = objectFindFirstAtElevation(obj->elevation);
            while (elevator != nullptr) {
                if (tile == elevator->tile && ProtoId(elevator) == SceneryProtoTypeId::ElevatorStub) {
                    break;
                }

                elevator = objectFindNextAtElevation();
            }

            if (elevator != nullptr) {
                break;
            }

            tile += 1;
        }

        if (elevator != nullptr) {
            break;
        }

        tile += HEX_GRID_WIDTH - 10;
    }

    if (elevator != nullptr) {
        elevatorType = elevator->data.scenery.elevator.type;
        elevatorLevel = elevator->data.scenery.elevator.level;
    }

    if (elevatorType == -1) {
        return -1;
    }

    gScriptsRequests |= SCRIPT_REQUEST_ELEVATOR;
    gScriptsRequestedElevatorType = elevatorType;
    gScriptsRequestedElevatorLevel = elevatorLevel;
    gScriptsRequestedElevatorRider = gDude;

    return 0;
}

Object* scriptsRequestedElevatorRider()
{
    return gScriptsRequestedElevatorRider != nullptr ? gScriptsRequestedElevatorRider : gDude;
}

// 0x4A4730
int scriptsRequestExplosion(int tile, MapElevation elevation, int minDamage, int maxDamage)
{
    gScriptsRequests |= SCRIPT_REQUEST_EXPLOSION;
    gScriptsRequestedExplosionTile = tile;
    gScriptsRequestedExplosionElevation = elevation;
    gScriptsRequestedExplosionMinDamage = minDamage;
    gScriptsRequestedExplosionMaxDamage = maxDamage;
    return 0;
}

// 0x4A4754
void scriptsRequestDialog(Object* obj)
{
    gScriptsRequestedDialogWith = obj;
    gScriptsRequests |= SCRIPT_REQUEST_DIALOG;
}

// 0x4A4770
void scriptsRequestEndgame()
{
    gScriptsRequests |= SCRIPT_REQUEST_ENDGAME;
}

// 0x4A477C
int scriptsRequestLooting(Object* looter, Object* container)
{
    gScriptsRequestedLootingBy = looter;
    gScriptsRequestedLootingFrom = container;
    gScriptsRequests |= SCRIPT_REQUEST_LOOTING;
    return 0;
}

// 0x4A479C
int scriptsRequestStealing(Object* thief, Object* target)
{
    gScriptsRequestedStealingBy = thief;
    gScriptsRequestedStealingFrom = target;
    gScriptsRequests |= SCRIPT_REQUEST_STEALING;
    return 0;
}

// NOTE: Inlined.
void _script_make_path(char* path)
{
    strcpy(path, _cd_path_base);
    strcat(path, gScriptsBasePath);
}

// 0x4A4810 exec_script_proc
int scriptExecProc(int sid, ScriptProc proc)
{
    assert(proc >= SCRIPT_PROC_FIRST && proc < SCRIPT_PROC_COUNT);

    if (!gScriptsEnabled) {
        return -1;
    }

    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        return -1;
    }

    script->scriptOverrides = 0;

    bool programLoaded = false;
    if ((script->flags & SCRIPT_FLAG_LOADED) == SCRIPT_FLAG_NONE) {
        clock();

        char name[16];
        if (scriptsGetFileName(script->index & 0xFFFFFF, name, sizeof(name)) == -1) {
            return -1;
        }

        char* pch = strchr(name, '.');
        if (pch != nullptr) {
            *pch = '\0';
        }

        script->program = scriptsCreateProgramByName(name);
        if (script->program == nullptr) {
            debugPrint("\nError: exec_script_proc: script load failed!");
            return -1;
        }

        programLoaded = true;
        script->flags |= SCRIPT_FLAG_LOADED;
    }

    Program* program = script->program;
    if (program == nullptr) {
        return -1;
    }

    if ((program->flags & (PROGRAM_FLAG_FATAL_ERROR | PROGRAM_FLAG_CHILD_CALL | PROGRAM_FLAG_CHILD_SPAWN)) != 0) {
        return 0;
    }

    if (script->target == nullptr) {
        script->target = script->owner;
    }

    script->flags |= SCRIPT_FLAG_EXECUTED;

    if (programLoaded) {
        scriptLocateProcs(script);

        script->action = 0;
        // NOTE: Uninline.
        runProgram(program);
        programInterpret(program, -1);

        // Some objects destroy themselves in their start procedure, which runs when the script is initialized above.
        // In that case, the script is in an invalid state to run the proc beelow.
        if ((program->flags & (PROGRAM_FLAG_FATAL_ERROR | PROGRAM_FLAG_CHILD_CALL | PROGRAM_FLAG_CHILD_SPAWN)) != 0) {
            return 0;
        }
    }

    // CE: Fix for the start procedure not being called correctly if the required standard script procedure is missing.
    // TODO: vanilla cached this before interpreting the program
    int procedureIndex = script->procs[proc];
    if (procedureIndex == 0) {
        // Fixme: hook receives `proc` which is wrong in this context
        procedureIndex = script->procs[SCRIPT_PROC_START];
        if (procedureIndex == 0) {
            procedureIndex = -1;
        }
    }

    if (procedureIndex == -1) {
        Script* executedScript;
        if (scriptGetScript(sid, &executedScript) != -1) {
            executedScript->source = nullptr;
        }

        return -1;
    }

    script->action = proc;

    Object* self = script->owner;
    Object* source = script->source;
    Object* target = script->target;
    int fixedParam = script->fixedParam;

    // HOOK_STDPROCEDURE
    if (scriptHooks_StdProcedure(proc, self, source, target, fixedParam, false)) {
        script->action = 0;
        script->source = nullptr;
        return -1;
    }

    // The player a map script's danger finds by itself. The others come first, while its
    // counters still say what they say to that one.
    Object* harmed = sid == gMapSid && serverDedicatedActive() && playerActorCount() > 1
            && (proc == SCRIPT_PROC_MAP_ENTER || proc == SCRIPT_PROC_MAP_UPDATE || proc == SCRIPT_PROC_TIMED)
        ? scriptContextDude(program)
        : nullptr;

    for (int slot = 0; harmed != nullptr && slot < playerActorCount(); slot++) {
        Object* player = playerActorAt(slot);
        if (player != nullptr && player != harmed && playerActorOnline(slot) && !critterIsDead(player)) {
            scriptHarmReplay(program, procedureIndex, player);
        }
    }

    programExecuteProcedure(program, procedureIndex);

    Script* executedScript;
    if (scriptGetScript(sid, &executedScript) == -1) {
        // if the script was removed during execution, it (and the object) might be gone, so we shouldn't try to clean up
        // or call HOOK_STDPROCEDURE_END
        return 0;
    }

    // HOOK_STDPROCEDURE_END
    scriptHooks_StdProcedure(proc, self, source, target, fixedParam, true);

    if (scriptGetScript(sid, &executedScript) == -1) {
        return 0;
    }

    executedScript->source = nullptr;
    executedScript->action = 0;

    return 0;
}

// Locate built-in procs for given script.
//
// 0x4A49D0
static int scriptLocateProcs(Script* script)
{
    for (ScriptProc proc = SCRIPT_PROC_FIRST; proc < SCRIPT_PROC_COUNT; proc++) {
        int index = programFindProcedure(script->program, gScriptProcNames[proc]);
        if (index == -1) {
            index = SCRIPT_PROC_NO_PROC;
        }
        script->procs[proc] = index;
    }

    return 0;
}

// 0x4A4A08
bool scriptHasProc(int sid, ScriptProc proc)
{
    Script* scr;

    if (scriptGetScript(sid, &scr) == -1) {
        return 0;
    }

    return scr->procs[proc] != SCRIPT_PROC_NO_PROC;
}

// 0x4A4D50
static int scriptsLoadScriptsList()
{
    char path[COMPAT_MAX_PATH];
    _script_make_path(path);
    strcat(path, "scripts.lst");

    File* stream = fileOpen(path, "rt");
    if (stream == nullptr) {
        return -1;
    }

    char string[260];
    while (fileReadString(string, 260, stream)) {
        gScriptsListEntriesLength++;

        ScriptsListEntry* entries = (ScriptsListEntry*)internal_realloc(gScriptsListEntries, sizeof(*entries) * gScriptsListEntriesLength);
        if (entries == nullptr) {
            return -1;
        }

        gScriptsListEntries = entries;

        ScriptsListEntry* entry = &(entries[gScriptsListEntriesLength - 1]);
        memset(entry, 0, sizeof(*entry));

        char* substr = strstr(string, ".int");
        if (substr != nullptr) {
            int length = substr - string;
            if (length > 13) {
                return -1;
            }

            strncpy(entry->name, string, 13);
            entry->name[length] = '\0';
        }

        if (strstr(string, "#") != nullptr) {
            substr = strstr(string, "local_vars=");
            if (substr != nullptr) {
                entry->local_vars_num = atoi(substr + 11);
            }
        }
    }

    fileClose(stream);

    return 0;
}

// NOTE: Inlined.
//
// 0x4A4EFC
static int scriptsFreeScriptsList()
{
    if (gScriptsListEntries != nullptr) {
        internal_free(gScriptsListEntries);
        gScriptsListEntries = nullptr;
    }

    gScriptsListEntriesLength = 0;

    return 0;
}

// 0x4A4F28
int _scr_find_str_run_info(int scriptIndex, int* /*unused*/, int sid)
{
    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        return -1;
    }

    script->localVarsCount = gScriptsListEntries[scriptIndex].local_vars_num;

    return 0;
}

// 0x4A4F68
int scriptsGetFileName(int scriptIndex, char* name, size_t size)
{
    if (!scriptsIsValidScriptIndex(scriptIndex) || gScriptsListEntries[scriptIndex].name[0] == '\0') {
        if (size != 0) {
            name[0] = '\0';
        }
        return -1;
    }

    snprintf(name, size, "%s.int", gScriptsListEntries[scriptIndex].name);
    return 0;
}

int scriptsGetListLength()
{
    return gScriptsListEntriesLength;
}

bool scriptsIsValidScriptIndex(int scriptIndex)
{
    return scriptIndex >= 0 && scriptIndex < gScriptsListEntriesLength;
}

// F2_TRACE_LVAR=1: name every script that allocates a local-var block, and where
// in the array it landed. A script only allocates when its localVarsOffset is -1,
// i.e. it was freshly scriptAdd'ed rather than restored with an offset from a
// save -- so on a LOAD this prints exactly the scripts that are being
// re-instantiated instead of adopted, which is what makes the array grow.
// fprintf, not debugPrint: neither f2_server nor the probe registers a debug proc.
void scriptTraceLvarAlloc(const char* how, Script* script)
{
    if (getenv("F2_TRACE_LVAR") == nullptr) {
        return;
    }

    char name[64] = "(unknown)";
    if (script->index != -1) {
        scriptsGetFileName(script->index & 0xFFFFFF, name, sizeof(name));
    }

    fprintf(stderr, "f2-trace: lvar alloc %-4s sid=0x%08X script=%-16s count=%d offset=%d total=%d\n",
        how, script->sid, name, script->localVarsCount,
        script->localVarsOffset, gMapLocalVarsLength);
}

// scr_set_dude_script
// 0x4A4F90
int scriptsSetDudeScript()
{
    if (scriptsClearDudeScript() == -1) {
        return -1;
    }

    if (gDude == nullptr) {
        debugPrint("Error in scr_set_dude_script: obj_dude uninitialized!");
        return -1;
    }

    Proto* proto;
    if (protoGetProto(CritterProtoTypeId::Dude, &proto) == -1) {
        debugPrint("Error in scr_set_dude_script: can't find obj_dude proto!");
        return -1;
    }

    proto->critter.sid = 0x4000000;

    objectSetScriptFromProto(gDude, &(gDude->sid));

    Script* script;
    if (scriptGetScript(gDude->sid, &script) == -1) {
        debugPrint("Error in scr_set_dude_script: can't find obj_dude script!");
        return -1;
    }

    script->flags |= (SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);

    return 0;
}

// scr_clear_dude_script
// 0x4A5044
int scriptsClearDudeScript()
{
    if (gDude == nullptr) {
        debugPrint("\nError in scr_clear_dude_script: obj_dude uninitialized!");
        return -1;
    }

    if (gDude->sid != -1) {
        Script* script;
        if (scriptGetScript(gDude->sid, &script) != -1) {
            script->flags &= ~(SCRIPT_FLAG_NO_SAVE | SCRIPT_FLAG_NO_REMOVE);
        }

        scriptRemove(gDude->sid);

        gDude->sid = -1;
    }

    return 0;
}

// scr_init
// 0x4A50A8
int scriptsInit()
{
    if (!messageListInit(&gScrMessageList)) {
        return -1;
    }

    for (int index = 0; index < SCRIPT_DIALOG_MESSAGE_LIST_CAPACITY; index++) {
        if (!messageListInit(&(gScriptDialogMessageLists[index]))) {
            return -1;
        }
    }

    _scr_remove_all();
    _interpretOutputFunc(_win_debug);
    interpreterRegisterOpcodeHandlers();

    // Tap the interpreter's hook seam (opcode_trace.h) once the handler table is
    // built. A pure consumer of the public API — no tracing logic lives in the
    // interpreter — and it installs nothing unless F2_TRACE_OPCODE is set.
    opcodeTraceInstall();
    _scr_header_load();

    // NOTE: Uninline.
    scriptsClearPendingRequests();

    _partyMemberClear();

    if (scriptsLoadScriptsList() == -1) {
        return -1;
    }

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_SCRIPT, &gScrMessageList);

    configGetIntBase(&gContentConfig, CONTENT_CONFIG_START_SECTION, "year", &gStartYear, 2241, 10);
    configGetIntBase(&gContentConfig, CONTENT_CONFIG_START_SECTION, "month", &gStartMonth, 6, 10);
    configGetIntBase(&gContentConfig, CONTENT_CONFIG_START_SECTION, "day", &gStartDay, 24, 10);
    int startTime;
    configGetIntBase(&gContentConfig, CONTENT_CONFIG_START_SECTION, "time", &startTime, kDefaultStartTime, 10);
    int startTimeHour = startTime / 100;
    int startTimeMinute = startTime % 100;
    if (startTimeHour < 0 || startTimeHour > 23 || startTimeMinute < 0 || startTimeMinute > 59) {
        gStartTimeTicks = kDefaultStartTimeTicks;
    } else {
        gStartTimeTicks = startTimeToTicks(startTime);
    }

    configGetInt(&gContentConfig, CONTENT_CONFIG_MOVIES_SECTION, "artimer1", &gMovieTimerArtimer1, 90);
    configGetInt(&gContentConfig, CONTENT_CONFIG_MOVIES_SECTION, "artimer2", &gMovieTimerArtimer2, 180);
    configGetInt(&gContentConfig, CONTENT_CONFIG_MOVIES_SECTION, "artimer3", &gMovieTimerArtimer3, 270);
    configGetInt(&gContentConfig, CONTENT_CONFIG_MOVIES_SECTION, "artimer4", &gMovieTimerArtimer4, 360);

    checkScriptsOpcodes();

    return 0;
}

// 0x4A5120
int _scr_reset()
{
    _scr_remove_all();

    // NOTE: Uninline.
    scriptsClearPendingRequests();

    _partyMemberClear();

    return 0;
}

// 0x4A5138
int _scr_game_init()
{
    int i;
    char path[COMPAT_MAX_PATH];

    if (!messageListInit(&gScrMessageList)) {
        debugPrint("\nError initing script message file!");
        return -1;
    }

    for (i = 0; i < SCRIPT_DIALOG_MESSAGE_LIST_CAPACITY; i++) {
        if (!messageListInit(&(gScriptDialogMessageLists[i]))) {
            debugPrint("\nERROR IN SCRIPT_DIALOG_MSGS!");
            return -1;
        }
    }

    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "script.msg");
    if (!messageListLoad(&gScrMessageList, path)) {
        debugPrint("\nError loading script message file!");
        return -1;
    }

    gScriptsEnabled = true;
    gGameModeEnabled = 1;
    gGameTime = 1;
    scriptsResetUniqueObjectIdCounter();
    gameTimeSetTime(gStartTimeTicks);
    tickersAdd(_doBkProcesses);

    if (scriptsSetDudeScript() == -1) {
        return -1;
    }

    gSpatialsEnabled = true;

    // NOTE: Uninline.
    scriptsClearPendingRequests();

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_SCRIPT, &gScrMessageList);

    return 0;
}

// 0x4A5240
int scriptsReset()
{
    debugPrint("\nScripts: [Game Reset]");
    _scr_game_exit();
    _scr_game_init();
    _partyMemberClear();
    _scr_remove_all_force();
    return scriptsSetDudeScript();
}

// 0x4A5274
int scriptsExit()
{
    gScriptsEnabled = false;
    gCritterProcessingEnabled = 0;

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_SCRIPT, nullptr);
    if (!messageListFree(&gScrMessageList)) {
        debugPrint("\nError exiting script message file!");
        return -1;
    }

    _scr_remove_all();
    _scr_remove_all_force();
    _interpretClose();
    programListFree();

    // NOTE: Uninline.
    scriptsClearPendingRequests();

    // NOTE: Uninline.
    scriptsFreeScriptsList();

    return 0;
}

// scr_message_free
// 0x4A52F4
int _scr_message_free()
{
    for (int index = 0; index < SCRIPT_DIALOG_MESSAGE_LIST_CAPACITY; index++) {
        MessageList* messageList = &(gScriptDialogMessageLists[index]);
        if (messageList->entries_num != 0) {
            if (!messageListFree(messageList)) {
                debugPrint("\nERROR in scr_message_free!");
                return -1;
            }

            if (!messageListInit(messageList)) {
                debugPrint("\nERROR in scr_message_free!");
                return -1;
            }
        }
    }

    return 0;
}

// 0x4A535C
int _scr_game_exit()
{
    gGameModeEnabled = 0;
    gScriptsEnabled = false;
    gCritterProcessingEnabled = 0;
    _scr_message_free();
    _scr_remove_all();
    programListFree();
    tickersRemove(_doBkProcesses);
    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_SCRIPT, nullptr);
    messageListFree(&gScrMessageList);
    if (scriptsClearDudeScript() == -1) {
        return -1;
    }

    // NOTE: Uninline.
    scriptsClearPendingRequests();

    return 0;
}

// scr_enable
// 0x4A53A8
int scriptsEnable()
{
    if (!gGameModeEnabled) {
        return -1;
    }

    gCritterProcessingEnabled = 1;
    gScriptsEnabled = true;
    return 0;
}

// scr_disable
// 0x4A53D0
int scriptsDisable()
{
    gScriptsEnabled = false;
    return 0;
}

bool scriptsAreEnabled()
{
    return gScriptsEnabled;
}

// 0x4A53E0
void _scr_enable_critters()
{
    gCritterProcessingEnabled = 1;
}

// 0x4A53F0
void _scr_disable_critters()
{
    gCritterProcessingEnabled = 0;
}

// 0x4A5400
int scriptsSaveGameGlobalVars(File* stream)
{
    return fileWriteInt32List(stream, gGameGlobalVars, gGameGlobalVarsLength);
}

// 0x4A5424
int scriptsLoadGameGlobalVars(File* stream)
{
    return fileReadInt32List(stream, gGameGlobalVars, gGameGlobalVarsLength);
}

// NOTE: For unknown reason save game files contains two identical sets of game
// global variables (saved with [scriptsSaveGameGlobalVars]). The first set is
// read with [scriptsLoadGameGlobalVars], the second set is simply thrown away
// using this function.
//
// 0x4A5448
int scriptsSkipGameGlobalVars(File* stream)
{
    int* vars = (int*)internal_malloc(sizeof(*vars) * gGameGlobalVarsLength);
    if (vars == nullptr) {
        return -1;
    }

    if (fileReadInt32List(stream, vars, gGameGlobalVarsLength) == -1) {
        // FIXME: Leaks vars.
        return -1;
    }

    internal_free(vars);

    return 0;
}

// 0x4A5490
static int _scr_header_load()
{
    _num_script_indexes = 0;

    char path[COMPAT_MAX_PATH];
    _script_make_path(path);
    strcat(path, "scripts.lst");

    File* stream = fileOpen(path, "rt");
    if (stream == nullptr) {
        return -1;
    }

    while (1) {
        int ch = fileReadChar(stream);
        if (ch == -1) {
            break;
        }

        if (ch == '\n') {
            _num_script_indexes++;
        }
    }

    _num_script_indexes++;

    fileClose(stream);

    for (ScriptType scriptType = SCRIPT_TYPE_FIRST; scriptType < SCRIPT_TYPE_COUNT; scriptType++) {
        ScriptList* scriptList = &(gScriptLists[scriptType]);
        scriptList->head = nullptr;
        scriptList->tail = nullptr;
        scriptList->length = 0;
        scriptList->nextScriptId = 0;
    }

    return 0;
}

// 0x4A5590
static int scriptWrite(Script* scr, File* stream)
{
    if (fileWriteInt32(stream, scr->sid) == -1) return -1;
    if (fileWriteInt32(stream, scr->field_4) == -1) return -1;

    switch (scriptTypeFromSid(scr->sid)) {
    case SCRIPT_TYPE_SPATIAL:
        if (fileWriteInt32(stream, scr->sp.built_tile) == -1) return -1;
        if (fileWriteInt32(stream, scr->sp.radius) == -1) return -1;
        break;
    case SCRIPT_TYPE_TIMED:
        if (fileWriteInt32(stream, scr->tm.time) == -1) return -1;
        break;
    default:
        break;
    }

    if (fileWriteUInt32Enum<ScriptFlags>(stream, scr->flags) == -1) return -1;
    if (fileWriteInt32(stream, scr->index) == -1) return -1;
    // NOTE: Original code writes `scr->program` pointer which is meaningless.
    if (fileWriteInt32(stream, 0) == -1) return -1;
    if (fileWriteInt32(stream, scr->ownerId) == -1) return -1;
    if (fileWriteInt32(stream, scr->localVarsOffset) == -1) return -1;
    if (fileWriteInt32(stream, scr->localVarsCount) == -1) return -1;
    if (fileWriteInt32(stream, scr->returnValue) == -1) return -1;
    if (fileWriteInt32(stream, scr->action) == -1) return -1;
    if (fileWriteInt32(stream, scr->fixedParam) == -1) return -1;
    if (fileWriteInt32(stream, scr->actionBeingUsed) == -1) return -1;
    if (fileWriteInt32(stream, scr->scriptOverrides) == -1) return -1;
    if (fileWriteInt32(stream, scr->field_48) == -1) return -1;
    if (fileWriteInt32(stream, scr->howMuch) == -1) return -1;
    if (fileWriteInt32(stream, scr->field_50) == -1) return -1;

    return 0;
}

// 0x4A5768
int scriptSaveAll(File* stream)
{
    for (ScriptType scriptType = SCRIPT_TYPE_FIRST; scriptType < SCRIPT_TYPE_COUNT; scriptType++) {
        ScriptList* scriptList = &(gScriptLists[scriptType]);

        std::vector<Script*> savableScripts;

        ScriptListExtent* scriptExtent = scriptList->head;
        while (scriptExtent != nullptr) {
            for (int index = 0; index < scriptExtent->length; index++) {
                Script* script = &(scriptExtent->scripts[index]);
                if (scriptIsSavable(script)) {
                    savableScripts.push_back(script);
                }
            }
            scriptExtent = scriptExtent->next;
        }

        int scriptCount = static_cast<int>(savableScripts.size());
        if (fileWriteInt32(stream, scriptCount) == -1) {
            return -1;
        }

        int totalSaved = 0;
        while (totalSaved < scriptCount) {
            int remaining = scriptCount - totalSaved;
            int currentExtentLength = (remaining > SCRIPT_LIST_EXTENT_SIZE) ? SCRIPT_LIST_EXTENT_SIZE : remaining;

            // Write 16 scripts (SCRIPT_LIST_EXTENT_SIZE).
            // If we ran out of valid scripts, we pad it with the last valid one
            // (original code behavior when writing an incomplete tail extent).
            for (int i = 0; i < SCRIPT_LIST_EXTENT_SIZE; i++) {
                int scriptIndex = totalSaved + i;

                if (scriptIndex >= scriptCount) {
                    scriptIndex = scriptCount - 1;
                }

                if (scriptWrite(savableScripts[scriptIndex], stream) == -1) {
                    return -1;
                }
            }

            if (fileWriteInt32(stream, currentExtentLength) == -1) {
                return -1;
            }

            if (fileWriteInt32(stream, 0) == -1) {
                return -1;
            }

            totalSaved += currentExtentLength;
        }
    }

    return 0;
}

// 0x4A5A1C
static int scriptRead(Script* scr, File* stream)
{
    int prg;

    if (fileReadInt32(stream, &(scr->sid)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->field_4)) == -1) return -1;

    switch (scriptTypeFromSid(scr->sid)) {
    case SCRIPT_TYPE_SPATIAL:
        if (fileReadInt32(stream, &(scr->sp.built_tile)) == -1) return -1;
        if (fileReadInt32(stream, &(scr->sp.radius)) == -1) return -1;
        break;
    case SCRIPT_TYPE_TIMED:
        if (fileReadInt32(stream, &(scr->tm.time)) == -1) return -1;
        break;
    default:
        break;
    }

    if (fileReadUInt32Enum<ScriptFlags>(stream, &(scr->flags)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->index)) == -1) return -1;
    if (fileReadInt32(stream, &(prg)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->ownerId)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->localVarsOffset)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->localVarsCount)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->returnValue)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->action)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->fixedParam)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->actionBeingUsed)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->scriptOverrides)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->field_48)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->howMuch)) == -1) return -1;
    if (fileReadInt32(stream, &(scr->field_50)) == -1) return -1;

    scr->program = nullptr;
    scr->owner = nullptr;
    scr->source = nullptr;
    scr->target = nullptr;

    for (ScriptProc index = SCRIPT_PROC_FIRST; index < SCRIPT_PROC_COUNT; index++) {
        scr->procs[index] = 0;
    }

    if (!(gMapHeader.flags & MAP_HEADER_SAVED)) {
        scr->localVarsCount = 0;
    }

    scr->overriddenSelf = nullptr;

    return 0;
}

// 0x4A5BE8
static int scriptListExtentRead(ScriptListExtent* scriptExtent, int expectedLength, File* stream)
{
    for (int index = 0; index < SCRIPT_LIST_EXTENT_SIZE; index++) {
        Script* scr = &(scriptExtent->scripts[index]);
        if (scriptRead(scr, stream) != 0) {
            return -1;
        }
    }

    if (fileReadInt32(stream, &(scriptExtent->length)) != 0) {
        return -1;
    }

    if (scriptExtent->length != expectedLength) {
        // Recover the legacy writer's overlong final extent only when every
        // surplus record explicitly carries NO_SAVE. Other corruption fails.
        bool recoverable = expectedLength > 0
            && scriptExtent->length > expectedLength
            && scriptExtent->length <= SCRIPT_LIST_EXTENT_SIZE;
        if (recoverable) {
            for (int index = expectedLength; index < scriptExtent->length; index++) {
                if ((scriptExtent->scripts[index].flags & SCRIPT_FLAG_NO_SAVE) == SCRIPT_FLAG_NONE) {
                    recoverable = false;
                    break;
                }
            }
        }
        if (!recoverable) {
            debugPrint("\nError loading scripts: invalid extent length %d (expected %d).\n",
                scriptExtent->length,
                expectedLength);
            return -1;
        }
        debugPrint("\nRecovered legacy script extent length %d -> %d (NO_SAVE records only).\n",
            scriptExtent->length, expectedLength);
        scriptExtent->length = expectedLength;
    }

    int next;
    if (fileReadInt32(stream, &(next)) != 0) {
        return -1;
    }

    return 0;
}

static void scriptListExtentClearRuntimeState(ScriptListExtent* scriptExtent)
{
    for (int scriptIndex = 0; scriptIndex < scriptExtent->length; scriptIndex++) {
        Script* script = &(scriptExtent->scripts[scriptIndex]);
        script->owner = nullptr;
        script->source = nullptr;
        script->target = nullptr;
        scriptSelfOverrides.erase(script->program);
        script->program = nullptr;
        script->flags &= ~SCRIPT_FLAG_LOADED;
    }
}

static void scriptListsFreeAll()
{
    for (ScriptType index = SCRIPT_TYPE_FIRST; index < SCRIPT_TYPE_COUNT; index++) {
        ScriptList* scriptList = &(gScriptLists[index]);
        ScriptListExtent* current = scriptList->head;

        while (current != nullptr) {
            ScriptListExtent* next = current->next;
            internal_free(current);
            current = next;
        }

        scriptList->head = nullptr;
        scriptList->tail = nullptr;
        scriptList->length = 0;
        scriptList->nextScriptId = 0;
    }

    gScriptsEnumerationScriptIndex = 0;
    gScriptsEnumerationScriptListExtent = nullptr;
    gScriptsEnumerationElevation = ELEVATION_FIRST;
    scriptSelfOverrides.clear();
}

// 0x4A5C50
int scriptLoadAll(File* stream)
{
    scriptListsFreeAll();

    for (ScriptType index = SCRIPT_TYPE_FIRST; index < SCRIPT_TYPE_COUNT; index++) {
        ScriptList* scriptList = &(gScriptLists[index]);

        int scriptsCount = 0;
        if (fileReadInt32(stream, &scriptsCount) == -1) {
            goto cleanup;
        }

        if (scriptsCount < 0) {
            debugPrint("\nError loading scripts: invalid script count %d.\n", scriptsCount);
            goto cleanup;
        }

        if (scriptsCount != 0) {
            scriptList->length = scriptsCount / SCRIPT_LIST_EXTENT_SIZE;

            if (scriptsCount % SCRIPT_LIST_EXTENT_SIZE != 0) {
                scriptList->length++;
            }

            int remainingScripts = scriptsCount;
            ScriptListExtent* prevExtent = nullptr;
            for (int extentIndex = 0; extentIndex < scriptList->length; extentIndex++) {
                ScriptListExtent* extent = (ScriptListExtent*)internal_malloc(sizeof(*extent));
                if (extent == nullptr) {
                    goto cleanup;
                }

                extent->next = nullptr;

                if (prevExtent != nullptr) {
                    prevExtent->next = extent;
                } else {
                    scriptList->head = extent;
                }
                scriptList->tail = extent;

                int expectedLength = std::min(remainingScripts, SCRIPT_LIST_EXTENT_SIZE);
                if (scriptListExtentRead(extent, expectedLength, stream) != 0) {
                    goto cleanup;
                }

                scriptListExtentClearRuntimeState(extent);

                prevExtent = extent;
                remainingScripts -= expectedLength;
            }
        } else {
            scriptList->head = nullptr;
            scriptList->tail = nullptr;
            scriptList->length = 0;
        }
    }

    return 0;

cleanup:
    scriptListsFreeAll();
    return -1;
}

// scr_ptr
// 0x4A5E34
int scriptGetScript(int sid, Script** scriptPtr)
{
    *scriptPtr = nullptr;

    if (sid == -1) {
        return -1;
    }

    if (sid == 0xCCCCCCCC) {
        debugPrint("\nERROR: scr_ptr called with UN-SET id #!!!!");
        return -1;
    }

    // Bounds-check the script type BEFORE indexing the fixed gScriptLists array.
    // SID_TYPE is the top byte of a sid, and a sid reaches here from wire/blob-loaded
    // objects (objectLoadAll during a rebaseline) — a trust boundary. A corrupt or
    // out-of-range type byte would otherwise read gScriptLists out of bounds (ASAN:
    // global-buffer-overflow). Fail the lookup instead; the caller drops the object's
    // sid and logs "Error connecting object to script", which is the existing graceful
    // path. Valid sids always have an in-range type, so this never fires in SP/golden.
    ScriptType scriptType = scriptTypeFromSid(sid);
    if (scriptType < 0 || scriptType >= SCRIPT_TYPE_COUNT) {
        return -1;
    }

    ScriptList* scriptList = &(gScriptLists[scriptType]);
    ScriptListExtent* scriptListExtent = scriptList->head;

    while (scriptListExtent != nullptr) {
        for (int index = 0; index < scriptListExtent->length; index++) {
            Script* script = &(scriptListExtent->scripts[index]);
            if (script->sid == sid) {
                *scriptPtr = script;
                return 0;
            }
        }
        scriptListExtent = scriptListExtent->next;
    }

    return -1;
}

// 0x4A5ED8
static int scriptGetNewId(ScriptType scriptType)
{
    int scriptId = gScriptLists[scriptType].nextScriptId++;
    int sidPrefix = scriptType << 24;

    while (scriptId < 32000) {
        Script* script;
        if (scriptGetScript(sidPrefix | scriptId, &script) == -1) {
            break;
        }
        scriptId++;
    }

    return scriptId;
}

// 0x4A5F28
int scriptAdd(int* sidPtr, ScriptType scriptType)
{
    ScriptList* scriptList = &(gScriptLists[scriptType]);
    ScriptListExtent* scriptListExtent = scriptList->tail;
    if (scriptList->head != nullptr) {
        // There is at least one extent available, which means tail is also set.
        if (scriptListExtent->length == SCRIPT_LIST_EXTENT_SIZE) {
            ScriptListExtent* newExtent = scriptListExtent->next = (ScriptListExtent*)internal_malloc(sizeof(*newExtent));
            if (newExtent == nullptr) {
                return -1;
            }

            newExtent->length = 0;
            newExtent->next = nullptr;

            scriptList->tail = newExtent;
            scriptList->length++;

            scriptListExtent = newExtent;
        }
    } else {
        // Script head
        scriptListExtent = (ScriptListExtent*)internal_malloc(sizeof(ScriptListExtent));
        if (scriptListExtent == nullptr) {
            return -1;
        }

        scriptListExtent->length = 0;
        scriptListExtent->next = nullptr;

        scriptList->head = scriptListExtent;
        scriptList->tail = scriptListExtent;
        scriptList->length = 1;
    }

    int sid = scriptGetNewId(scriptType) | (scriptType << 24);

    *sidPtr = sid;

    Script* scr = &(scriptListExtent->scripts[scriptListExtent->length]);
    scr->sid = sid;
    scr->sp.built_tile = -1;
    scr->sp.radius = -1;
    scr->flags = SCRIPT_FLAG_NONE;
    scr->index = -1;
    scr->program = nullptr;
    scr->localVarsOffset = -1;
    scr->localVarsCount = 0;
    scr->returnValue = 0;
    scr->action = 0;
    scr->fixedParam = 0;
    scr->owner = nullptr;
    scr->source = nullptr;
    scr->target = nullptr;
    scr->actionBeingUsed = -1;
    scr->scriptOverrides = 0;
    scr->field_48 = 0;
    scr->howMuch = 0;
    scr->field_50 = 0;

    for (ScriptProc index = SCRIPT_PROC_FIRST; index < SCRIPT_PROC_COUNT; index++) {
        scr->procs[index] = SCRIPT_PROC_NO_PROC;
    }

    scr->overriddenSelf = nullptr;

    scriptListExtent->length++;

    return 0;
}

Object* scriptCreateSpatial(int scriptIndex, int tile, MapElevation elevation, int radius)
{
    if (!scriptsIsValidScriptIndex(scriptIndex) || !hexGridTileIsValid(tile) || !elevationIsValid(elevation)) {
        return nullptr;
    }

    int sid;
    if (scriptAdd(&sid, SCRIPT_TYPE_SPATIAL) == -1) {
        return nullptr;
    }

    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        scriptRemove(sid);
        return nullptr;
    }

    script->index = scriptIndex;
    script->sp.built_tile = builtTileCreate(tile, elevation);
    script->sp.radius = radius;
    _scr_find_str_run_info(scriptIndex & 0xFFFFFF, &(script->field_50), sid);

    scriptExecProc(sid, SCRIPT_PROC_START);

    if (scriptGetScript(sid, &script) == -1) {
        return nullptr;
    }

    if (script->program == nullptr) {
        scriptRemove(sid);
        return nullptr;
    }

    Object* obj = scriptGetSelf(script->program);
    if (obj != nullptr) {
        obj->scriptIndex = scriptIndex;
    }

    return obj;
}

int scriptGetSpatialRadius(Object* obj)
{
    if (obj == nullptr || obj->sid == -1) {
        return 0;
    }

    Script* script;
    if (scriptGetScript(obj->sid, &script) == -1 || scriptTypeFromSid(script->sid) != SCRIPT_TYPE_SPATIAL) {
        return 0;
    }

    return script->sp.radius;
}

// scr_remove_local_vars
// 0x4A60D4
static int scriptsRemoveLocalVars(Script* script)
{
    if (script == nullptr) {
        return -1;
    }

    if (getenv("F2_TRACE_LVAR") != nullptr) {
        fprintf(stderr, "f2-trace: lvar FREE     sid=0x%08X count=%d offset=%d total=%d%s\n",
            script->sid, script->localVarsCount, script->localVarsOffset, gMapLocalVarsLength,
            (script->localVarsCount == 0 || script->localVarsOffset < 0) ? "   <-- FREES NOTHING" : "");
    }

    if (script->localVarsCount != 0) {
        int oldMapLocalVarsCount = gMapLocalVarsLength;
        if (oldMapLocalVarsCount > 0 && script->localVarsOffset >= 0) {
            gMapLocalVarsLength -= script->localVarsCount;

            if (oldMapLocalVarsCount - script->localVarsCount != script->localVarsOffset && script->localVarsOffset != -1) {
                memmove(gMapLocalVars + script->localVarsOffset,
                    gMapLocalVars + (script->localVarsOffset + script->localVarsCount),
                    sizeof(*gMapLocalVars) * (oldMapLocalVarsCount - script->localVarsCount - script->localVarsOffset));

                gMapLocalVars = (int*)internal_realloc(gMapLocalVars, sizeof(*gMapLocalVars) * gMapLocalVarsLength);
                if (gMapLocalVars == nullptr) {
                    debugPrint("\nError in mem_realloc in scr_remove_local_vars!\n");
                }

                for (ScriptType index = SCRIPT_TYPE_FIRST; index < SCRIPT_TYPE_COUNT; index++) {
                    ScriptList* scriptList = &(gScriptLists[index]);
                    ScriptListExtent* extent = scriptList->head;
                    while (extent != nullptr) {
                        for (int index = 0; index < extent->length; index++) {
                            Script* other = &(extent->scripts[index]);
                            if (other->localVarsOffset > script->localVarsOffset) {
                                other->localVarsOffset -= script->localVarsCount;
                            }
                        }
                        extent = extent->next;
                    }
                }
            }
        }
    }

    return 0;
}

// scr_remove
// 0x4A61D4
int scriptRemove(int sid)
{
    if (sid == -1) {
        return -1;
    }

    ScriptList* scriptList = &(gScriptLists[scriptTypeFromSid(sid)]);

    ScriptListExtent* scriptListExtent = scriptList->head;
    int index;
    while (scriptListExtent != nullptr) {
        for (index = 0; index < scriptListExtent->length; index++) {
            Script* script = &(scriptListExtent->scripts[index]);
            if (script->sid == sid) {
                break;
            }
        }

        if (index < scriptListExtent->length) {
            break;
        }

        scriptListExtent = scriptListExtent->next;
    }

    if (scriptListExtent == nullptr) {
        return -1;
    }

    Script* script = &(scriptListExtent->scripts[index]);
    scriptSelfOverrides.erase(script->program);
    if ((script->flags & SCRIPT_FLAG_NO_SPATIAL) != 0) {
        if (script->program != nullptr) {
            script->program = nullptr;
        }
    }

    if ((script->flags & SCRIPT_FLAG_NO_REMOVE) == 0) {
        // NOTE: Uninline.
        _scripts_clear_combat_requests(script);

        if (scriptsRemoveLocalVars(script) == -1) {
            debugPrint("\nERROR Removing local vars on scr_remove!!\n");
        }

        if (queueRemoveEventsByType(script->owner, EVENT_TYPE_SCRIPT) == -1) {
            debugPrint("\nERROR Removing Timed Events on scr_remove!!\n");
        }

        if (scriptListExtent == scriptList->tail && index + 1 == scriptListExtent->length) {
            // Removing last script in tail extent
            scriptListExtent->length -= 1;

            if (scriptListExtent->length == 0) {
                scriptList->length--;
                internal_free(scriptListExtent);

                if (scriptList->length != 0) {
                    ScriptListExtent* previousTailExtent = scriptList->head;
                    while (scriptList->tail != previousTailExtent->next) {
                        previousTailExtent = previousTailExtent->next;
                    }
                    previousTailExtent->next = nullptr;
                    scriptList->tail = previousTailExtent;
                } else {
                    scriptList->head = nullptr;
                    scriptList->tail = nullptr;
                }
            }
        } else {
            // Relocate last script from tail extent into this script's slot.
            memcpy(&(scriptListExtent->scripts[index]), &(scriptList->tail->scripts[scriptList->tail->length - 1]), sizeof(Script));

            // Decrement number of scripts in tail extent.
            scriptList->tail->length -= 1;

            // Check to see if this extent became empty.
            if (scriptList->tail->length == 0) {
                scriptList->length -= 1;

                // Find previous extent that is about to become a new tail for
                // this script list.
                ScriptListExtent* prev = scriptList->head;
                while (prev->next != scriptList->tail) {
                    prev = prev->next;
                }
                prev->next = nullptr;

                internal_free(scriptList->tail);
                scriptList->tail = prev;
            }
        }
    }

    return 0;
}

// 0x4A63E0
int _scr_remove_all()
{
    queueClearByEventType(EVENT_TYPE_SCRIPT, nullptr);
    _scr_message_free();

    for (ScriptType scriptType = SCRIPT_TYPE_FIRST; scriptType < SCRIPT_TYPE_COUNT; scriptType++) {
        ScriptList* scriptList = &(gScriptLists[scriptType]);

        ScriptListExtent* scriptListExtent = scriptList->head;
        while (scriptListExtent != nullptr) {
            int index = 0;
            while (scriptListExtent != nullptr && index < scriptListExtent->length) {
                Script* script = &(scriptListExtent->scripts[index]);

                if ((script->flags & SCRIPT_FLAG_NO_REMOVE) != 0) {
                    index++;
                } else {
                    if (index == 0 && scriptListExtent->length == 1) {
                        scriptListExtent = scriptListExtent->next;
                        scriptRemove(script->sid);
                    } else {
                        scriptRemove(script->sid);
                    }
                }
            }

            if (scriptListExtent != nullptr) {
                scriptListExtent = scriptListExtent->next;
            }
        }
    }

    gScriptsEnumerationScriptIndex = 0;
    gScriptsEnumerationScriptListExtent = nullptr;
    gScriptsEnumerationElevation = ELEVATION_FIRST;
    gMapSid = -1;

    programListFree();

    // ►► THE SURVIVORS' PROGRAMS ARE GONE TOO, AND VANILLA NEVER SAYS SO. The loop
    // above deliberately keeps every SCRIPT_FLAG_0x10 script (the dude script and each
    // party member) — but programListFree() just freed EVERY Program, theirs included.
    // Each survivor is left holding a dangling `program` plus SCRIPT_FLAG_0x01, which
    // means "already loaded", so scriptExecProc skips the reload and dereferences freed
    // memory. Vanilla gets away with it because a mapLoad always follows and clears
    // both fields on the way back in (scriptLoadAll for map scripts,
    // _partyMemberRecoverLoad / scriptsSetDudeScript for the survivors) — so in the
    // vanilla ordering these two lines are a no-op.
    //
    // We have callers that can exit with no load behind them (a cancelled worldmap
    // trip), where the same state is a use-after-free that presents as a SIGSEGV inside
    // siglongjmp — see the note at wmTransitionSuspendScripts for the full chain. Say
    // it here as well as avoiding it there: after this function no Program exists, so
    // no Script may go on pointing at one.
    //
    // ►► NULL THE POINTER, LEAVE SCRIPT_FLAG_0x01 ALONE — deliberately, and it is the
    // whole difference between a safety net and a behaviour change. scriptExecProc
    // reloads a script whose 0x01 is clear and runs its start proc; clearing it here
    // would make every orphaned survivor re-enter the interpreter at a moment vanilla
    // never did, which is new script execution (and new RNG / gvar traffic) on the
    // single-player path too. With the flag left set, the very next line of
    // scriptExecProc — `if (program == nullptr) return -1;` — turns the survivor into
    // a no-op until something legitimately re-initialises it, and every real re-init
    // path (scriptLoadAll, _partyMemberRecoverLoad, a fresh scriptAdd) already clears
    // pointer and flag together. Nothing that worked stops working; what stops is
    // reading freed memory.
    for (int scriptType = 0; scriptType < SCRIPT_TYPE_COUNT; scriptType++) {
        ScriptList* scriptList = &(gScriptLists[scriptType]);
        for (ScriptListExtent* extent = scriptList->head; extent != nullptr; extent = extent->next) {
            for (int index = 0; index < extent->length; index++) {
                extent->scripts[index].program = nullptr;
            }
        }
    }

    _exportClearAllVariables();

    return 0;
}

// 0x4A64A8
int _scr_remove_all_force()
{
    queueClearByEventType(EVENT_TYPE_SCRIPT, nullptr);
    _scr_message_free();

    scriptSelfOverrides.clear();

    for (ScriptType type = SCRIPT_TYPE_FIRST; type < SCRIPT_TYPE_COUNT; type++) {
        ScriptList* scriptList = &(gScriptLists[type]);
        ScriptListExtent* extent = scriptList->head;
        while (extent != nullptr) {
            ScriptListExtent* next = extent->next;
            internal_free(extent);
            extent = next;
        }

        scriptList->head = nullptr;
        scriptList->tail = nullptr;
        scriptList->length = 0;
    }

    gScriptsEnumerationScriptIndex = 0;
    gScriptsEnumerationScriptListExtent = nullptr;
    gScriptsEnumerationElevation = ELEVATION_FIRST;
    gMapSid = -1;
    programListFree();
    _exportClearAllVariables();

    return 0;
}

// 0x4A6524
Script* scriptGetFirstSpatialScript(MapElevation elevation)
{
    gScriptsEnumerationElevation = elevation;
    gScriptsEnumerationScriptIndex = 0;
    gScriptsEnumerationScriptListExtent = gScriptLists[SCRIPT_TYPE_SPATIAL].head;

    if (gScriptsEnumerationScriptListExtent == nullptr) {
        return nullptr;
    }

    Script* script = &(gScriptsEnumerationScriptListExtent->scripts[0]);
    if ((script->flags & SCRIPT_FLAG_NO_SPATIAL) != 0 || builtTileGetElevation(script->sp.built_tile) != elevation) {
        script = scriptGetNextSpatialScript();
    }

    return script;
}

// 0x4A6564
Script* scriptGetNextSpatialScript()
{
    ScriptListExtent* scriptListExtent = gScriptsEnumerationScriptListExtent;
    int scriptIndex = gScriptsEnumerationScriptIndex;

    if (scriptListExtent == nullptr) {
        return nullptr;
    }

    for (;;) {
        scriptIndex++;

        if (scriptIndex == SCRIPT_LIST_EXTENT_SIZE) {
            scriptListExtent = scriptListExtent->next;
            scriptIndex = 0;
        } else if (scriptIndex >= scriptListExtent->length) {
            scriptListExtent = nullptr;
        }

        if (scriptListExtent == nullptr) {
            break;
        }

        Script* script = &(scriptListExtent->scripts[scriptIndex]);
        if ((script->flags & SCRIPT_FLAG_NO_SPATIAL) == 0 && builtTileGetElevation(script->sp.built_tile) == gScriptsEnumerationElevation) {
            break;
        }
    }

    Script* script;
    if (scriptListExtent != nullptr) {
        script = &(scriptListExtent->scripts[scriptIndex]);
    } else {
        script = nullptr;
    }

    gScriptsEnumerationScriptIndex = scriptIndex;
    gScriptsEnumerationScriptListExtent = scriptListExtent;

    return script;
}

// 0x4A65F0
void _scr_spatials_enable()
{
    gSpatialsEnabled = true;
}

// 0x4A6600
void _scr_spatials_disable()
{
    gSpatialsEnabled = false;
}

// 0x4A6610
bool scriptsExecSpatialProc(Object* object, int tile, MapElevation elevation)
{
    if (object == gGameMouseBouncingCursor) {
        return false;
    }

    if (object == gGameMouseHexCursor) {
        return false;
    }

    if ((object->flags & OBJECT_HIDDEN) != OBJECT_NONE || (object->flags & OBJECT_FLAT) != OBJECT_NONE) {
        return false;
    }

    if (tile < 10) {
        return false;
    }

    if (!gSpatialsEnabled) {
        return false;
    }

    gSpatialsEnabled = false;

    // Exit grids are spatial scripts, so this is where "who stepped on it" is
    // known — the only place it is. An extra player still RUNS the procs (traps
    // must hurt everyone); only the travel is denied (MP_PROPOSAL Ch 14.2). Asked
    // as a policy question, never as a slot test.
    bool suppressTransition = playerActorIs(object) && !playerActorMayTransit(object);
    if (suppressTransition) {
        mapSetTransitionSuppressed(true);
    }

    // ...and it is also the one passive dispatch point where the acting player
    // IS known, so the procs run scoped to whoever stepped: a trap damages the
    // player who tripped it, not the host (MP_PROPOSAL Ch 10.4 O2). A non-player
    // stepper passes nullptr, which makes the scope a no-op and leaves the
    // enclosing context alone.
    //
    // ⚠ SERVER ONLY, and not merely for tidiness: the scope's destructor restores
    // gDude to slot 0, and on an EXTRA's viewer slot 0 is the HOST's actor while
    // gDude is that client's own role (rebindLocalActor) — engaging there would
    // hand the viewer the host's body. Nothing is lost off-server: at one actor
    // the scope is the identity.
    ServerActorScope spatialScope(serverDedicatedActive() && playerActorIs(object) ? object : nullptr);

    int builtTile = builtTileCreate(tile, elevation);

    std::vector<int> spatialScriptIds;
    for (Script* script = scriptGetFirstSpatialScript(elevation); script != nullptr; script = scriptGetNextSpatialScript()) {
        if (builtTile != script->sp.built_tile) {
            if (script->sp.radius == 0) {
                continue;
            }

            int distance = tileDistanceBetween(builtTileGetTile(script->sp.built_tile), tile);
            if (distance > script->sp.radius) {
                continue;
            }
        }

        // F2_TRACE_SPATIAL: the only observable a spatial proc has from outside.
        // Off unless the env var is set.
        if (getenv("F2_TRACE_SPATIAL") != nullptr) {
            fprintf(stderr, "[spatial] FIRE sid=%d obj=%p tile=%d elev=%d radius=%d\n",
                script->sid, (void*)object, tile, static_cast<int>(elevation), script->sp.radius);
        }
        spatialScriptIds.push_back(script->sid);
    }

    for (int sid : spatialScriptIds) {
        // NOTE: Uninline.
        if (scriptSetObjects(sid, object, nullptr) == -1) {
            continue;
        }
        scriptExecProc(sid, SCRIPT_PROC_SPATIAL);
    }

    if (suppressTransition) {
        mapSetTransitionSuppressed(false);
    }

    gSpatialsEnabled = true;

    return true;
}

// scr_load_all_scripts
// 0x4A677C
int scriptsExecStartProc()
{
    std::vector<int> sidList;
    for (ScriptType scriptListIndex = SCRIPT_TYPE_FIRST; scriptListIndex < SCRIPT_TYPE_COUNT; scriptListIndex++) {
        ScriptList* scriptList = &(gScriptLists[scriptListIndex]);
        ScriptListExtent* extent = scriptList->head;
        while (extent != nullptr) {
            for (int scriptIndex = 0; scriptIndex < extent->length; scriptIndex++) {
                Script* script = &(extent->scripts[scriptIndex]);
                sidList.push_back(script->sid);
            }
            extent = extent->next;
        }
    }

    for (int sid : sidList) {
        Script* script;
        if (scriptGetScript(sid, &script) == -1) {
            continue;
        }

        scriptExecProc(sid, SCRIPT_PROC_START);
    }

    return 0;
}

// 0x4A67DC
void scriptsExecMapEnterProc()
{
    scriptsExecMapUpdateScripts(SCRIPT_PROC_MAP_ENTER);
}

// 0x4A67E4
void scriptsExecMapUpdateProc()
{
    scriptsExecMapUpdateScripts(SCRIPT_PROC_MAP_UPDATE);
}

// The light of the floors the others are on (GitHub issue 37). A map's script sets the light
// for the floor of the one player it knows, going by the hour or not as the floor needs, so
// it is asked again as each player on another floor. Asked only: the rest of what a map
// update does (New Reno's shows and hides the companions by floor) must not run for a
// player it was not called for, so the script is stopped right after its light and put
// back as it was.
static void scriptsLightOtherFloors()
{
    constexpr int kSetLightLevel = 0x80E9;

    Script* script;
    if (!serverDedicatedActive() || playerActorCount() < 2 || gMapSid == -1 || gDude == nullptr
        || scriptGetScript(gMapSid, &script) == -1 || script->program == nullptr
        || script->procs[SCRIPT_PROC_MAP_UPDATE] <= 0) {
        return;
    }

    bool lit[ELEVATION_COUNT] = {};
    if (elevationIsValid(gDude->elevation)) {
        lit[gDude->elevation] = true;
    }
    for (int slot = 0; slot < playerActorCount(); slot++) {
        Object* player = playerActorAt(slot);
        if (player == nullptr || !playerActorOnline(slot) || !elevationIsValid(player->elevation) || lit[player->elevation]) {
            continue;
        }
        lit[player->elevation] = true;
        ServerActorScope scope(player);
        programPeekProcedure(script->program, script->procs[SCRIPT_PROC_MAP_UPDATE], kSetLightLevel);
    }
}

// scr_exec_map_update_scripts
// 0x4A67EC
void scriptsExecMapUpdateScripts(ScriptProc proc)
{
    // A map script's line is nobody's own, even when one player's action got us here.
    PlayerInteractionNameScope unnamed(nullptr);

    // SFALL: Run global scripts.
    sfall_gl_scr_exec_map_update_scripts(proc);

    gSpatialsEnabled = false;

    int fixedParam = 0;
    if (proc == SCRIPT_PROC_MAP_ENTER) {
        fixedParam = (gMapHeader.flags & MAP_HEADER_SAVED) == MAP_HEADER_NONE;
    } else {
        scriptExecProc(gMapSid, proc);
        if (proc == SCRIPT_PROC_MAP_UPDATE) {
            scriptsLightOtherFloors();
        }
    }

    int sidListCapacity = 0;
    for (ScriptType scriptType = SCRIPT_TYPE_FIRST; scriptType < SCRIPT_TYPE_COUNT; scriptType++) {
        ScriptList* scriptList = &(gScriptLists[scriptType]);
        ScriptListExtent* scriptListExtent = scriptList->head;
        while (scriptListExtent != nullptr) {
            sidListCapacity += scriptListExtent->length;
            scriptListExtent = scriptListExtent->next;
        }
    }

    if (sidListCapacity == 0) {
        return;
    }

    int* sidList = (int*)internal_malloc(sizeof(*sidList) * sidListCapacity);
    if (sidList == nullptr) {
        debugPrint("\nError: scr_exec_map_update_scripts: Out of memory for sidList!");
        return;
    }

    int sidListLength = 0;
    for (ScriptType scriptType = SCRIPT_TYPE_FIRST; scriptType < SCRIPT_TYPE_COUNT; scriptType++) {
        ScriptList* scriptList = &(gScriptLists[scriptType]);
        ScriptListExtent* scriptListExtent = scriptList->head;
        while (scriptListExtent != nullptr) {
            for (int scriptIndex = 0; scriptIndex < scriptListExtent->length; scriptIndex++) {
                Script* script = &(scriptListExtent->scripts[scriptIndex]);
                if (script->sid != gMapSid && script->procs[proc] > 0) {
                    sidList[sidListLength++] = script->sid;
                }
            }
            scriptListExtent = scriptListExtent->next;
        }
    }

    if (proc == SCRIPT_PROC_MAP_ENTER) {
        for (int index = 0; index < sidListLength; index++) {
            scriptSetFixedParam(sidList[index], fixedParam);
            scriptExecProc(sidList[index], proc);
        }
    } else {
        for (int index = 0; index < sidListLength; index++) {
            scriptExecProc(sidList[index], proc);
        }
    }

    internal_free(sidList);

    gSpatialsEnabled = true;
}

// 0x4A69A0
void scriptsExecMapExitProc()
{
    scriptsExecMapUpdateScripts(SCRIPT_PROC_MAP_EXIT);
}

// 0x4A6B64
static int scriptsGetMessageList(int messageListId, MessageList** messageListPtr)
{
    if (messageListId == -1) {
        return -1;
    }

    int messageListIndex = messageListId - 1;
    MessageList* messageList = &(gScriptDialogMessageLists[messageListIndex]);
    if (messageList->entries_num == 0) {
        char scriptName[20];
        scriptName[0] = '\0';
        scriptsGetFileName(messageListIndex & 0xFFFFFF, scriptName, sizeof(scriptName));

        char* pch = strrchr(scriptName, '.');
        if (pch != nullptr) {
            *pch = '\0';
        }

        char path[COMPAT_MAX_PATH];
        snprintf(path, sizeof(path), "dialog\\%s.msg", scriptName);

        if (!messageListLoad(messageList, path)) {
            debugPrint("\nError loading script dialog message file!");
            return -1;
        }

        if (!messageListFilterBadwords(messageList)) {
            debugPrint("\nError filtering script dialog message file!");
            return -1;
        }

        // SFALL: Gender-specific words.
        Gender gender = static_cast<Gender>(critterGetStat(gDude, STAT_GENDER));
        messageListFilterGenderWords(messageList, gender);
    }

    *messageListPtr = messageList;

    return 0;
}

// 0x4A6C50
char* _scr_get_msg_str(int messageListId, int messageId)
{
    return _scr_get_msg_str_speech(messageListId, messageId, 0);
}

// message_str
// 0x4A6C5C
char* _scr_get_msg_str_speech(int messageListId, int messageId, int shouldStartSpeech, Object* speaker)
{
    if (messageListId == 0 && messageId == 0) {
        return gEmptyString;
    }

    if (messageListId == -1 && messageId == -1) {
        return gEmptyString;
    }

    if (messageListId == -2 && messageId == -2) {
        MessageListItem messageListItem;
        return getmsg(&gProtoMessageList, &messageListItem, 650);
    }

    MessageList* messageList;
    if (scriptsGetMessageList(messageListId, &messageList) == -1) {
        debugPrint("\nERROR: message_str: can't find message file: List: %d!", messageListId);
        return nullptr;
    }

    // This used to silence any speech call made outside dialogue (float_msg,
    // combat, timed events...) just because there was no head fid set. But a
    // head fid only matters for lip-sync, not for whether we should play
    // audio at all, so below it only picks how the line is played.

    MessageListItem messageListItem;
    messageListItem.num = messageId;
    if (!messageListGetItem(messageList, &messageListItem)) {
        debugPrint("\nError: can't find message: List: %d, Num: %d!", messageListId, messageId);
        return gErrorString;
    }

    // Resting runs queued script events while time passes, so NPCs fire
    // floats back to back. Show the text, but don't voice or bleep them.
    if (shouldStartSpeech && !pipboyIsResting()) {
        if (messageListItem.audio != nullptr && messageListItem.audio[0] != '\0') {
            if (_gdialogActive() && (messageListItem.flags & 0x01) == 0) {
                strncpy(gDialogPendingAudio, messageListItem.audio, 15);
                gDialogPendingAudio[15] = '\0';
            }

            if (messageListItem.flags & 0x01) {
                soundPlayFile("censor");
            } else if (gameDialogWindowActive() && gGameDialogHeadFrmId.valid()) {
                gameDialogStartLips(messageListItem.audio);
            } else if (gameDialogWindowActive()) {
                // Dialogue without a talking head, so just play the line
                // without lip-sync instead of dropping it.
                speechLoad(messageListItem.audio, GameSoundReadLimitMode::LimitAfter, GameSoundStorageType::Stream, GameSoundLoopingMode::NoLoop);
            } else {
                // Outside dialogue (float_msg barks, timed events...), so use
                // the float channels and let lines from different speakers
                // overlap. float_msg hides the text of a speaker on another
                // elevation, so don't voice it either: it would be heard
                // from upstairs with no text on screen.
                if (speaker == nullptr || speaker->elevation == gElevation) {
                    floatSoundPlay(messageListItem.audio, speaker);
                }
            }
        }
    }

    return messageListItem.text;
}

// 0x4A6D64
int scriptGetLocalVar(int sid, int variable, ProgramValue& value)
{
    if (scriptTypeFromSid(sid) == SCRIPT_TYPE_SYSTEM) {
        debugPrint("\nError! System scripts/Map scripts not allowed local_vars! ");

        gDebugScriptFileName[0] = '\0';
        scriptsGetFileName(scriptIdFromSid(sid), gDebugScriptFileName, sizeof(gDebugScriptFileName));

        debugPrint(":%s\n", gDebugScriptFileName);

        value.opcode = VALUE_TYPE_INT;
        value.integerValue = -1;
        return -1;
    }

    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        value.opcode = VALUE_TYPE_INT;
        value.integerValue = -1;
        return -1;
    }

    if (script->localVarsCount == 0) {
        // NOTE: Uninline.
        _scr_find_str_run_info(script->index, &(script->field_50), sid);
    }

    if (script->localVarsCount > 0) {
        if (script->localVarsOffset == -1) {
            script->localVarsOffset = mapAllocLocalVars(script->localVarsCount);
            scriptTraceLvarAlloc("get", script);
        }

        if (mapGetLocalVar(script->localVarsOffset + variable, value) == -1) {
            value.opcode = VALUE_TYPE_INT;
            value.integerValue = -1;
            return -1;
        }
    }

    return 0;
}

// 0x4A6E58
int scriptSetLocalVar(int sid, int variable, ProgramValue& value)
{
    Script* script;
    if (scriptGetScript(sid, &script) == -1) {
        return -1;
    }

    if (script->localVarsCount == 0) {
        // NOTE: Uninline.
        _scr_find_str_run_info(script->index, &(script->field_50), sid);
    }

    if (script->localVarsCount <= 0) {
        return -1;
    }

    if (script->localVarsOffset == -1) {
        script->localVarsOffset = mapAllocLocalVars(script->localVarsCount);
        scriptTraceLvarAlloc("set", script);
    }

    mapSetLocalVar(script->localVarsOffset + variable, value);

    return 0;
}

// Performs combat script and returns true if default action has been overriden
// by script.
//
// 0x4A6EFC
bool _scr_end_combat()
{
    if (gMapSid == 0 || gMapSid == -1) {
        return false;
    }

    int team = _combat_player_knocked_out_by();
    if (team == -1) {
        return false;
    }

    scriptSetFixedParam(gMapSid, team);

    scriptExecProc(gMapSid, SCRIPT_PROC_COMBAT);

    bool success = false;

    Script* after;
    if (scriptGetScript(gMapSid, &after) != -1) {
        if (after->scriptOverrides != 0) {
            success = true;
        }
    }

    return success;
}

// 0x4A6F70
int _scr_explode_scenery(Object* explosionSource, int tile, int radius, MapElevation elevation)
{
    int scriptExtentsCount = gScriptLists[SCRIPT_TYPE_SPATIAL].length + gScriptLists[SCRIPT_TYPE_ITEM].length;
    if (scriptExtentsCount == 0) {
        return 0;
    }

    int* scriptIds = (int*)internal_malloc(sizeof(*scriptIds) * scriptExtentsCount * SCRIPT_LIST_EXTENT_SIZE);
    if (scriptIds == nullptr) {
        return -1;
    }

    ScriptListExtent* extent;
    int scriptsCount = 0;

    gSpatialsEnabled = false;

    extent = gScriptLists[SCRIPT_TYPE_ITEM].head;
    while (extent != nullptr) {
        for (int index = 0; index < extent->length; index++) {
            Script* script = &(extent->scripts[index]);
            if (script->procs[SCRIPT_PROC_DAMAGE] <= 0 && script->program == nullptr) {
                scriptExecProc(script->sid, SCRIPT_PROC_START);
            }

            if (script->procs[SCRIPT_PROC_DAMAGE] > 0) {
                Object* self = script->owner;
                if (self != nullptr) {
                    if (self->elevation == elevation && tileDistanceBetween(self->tile, tile) <= radius) {
                        scriptIds[scriptsCount] = script->sid;
                        scriptsCount += 1;
                    }
                }
            }
        }
        extent = extent->next;
    }

    extent = gScriptLists[SCRIPT_TYPE_SPATIAL].head;
    while (extent != nullptr) {
        for (int index = 0; index < extent->length; index++) {
            Script* script = &(extent->scripts[index]);
            if (script->procs[SCRIPT_PROC_DAMAGE] <= 0 && script->program == nullptr) {
                scriptExecProc(script->sid, SCRIPT_PROC_START);
            }

            if (script->procs[SCRIPT_PROC_DAMAGE] > 0
                && builtTileGetElevation(script->sp.built_tile) == elevation
                && tileDistanceBetween(builtTileGetTile(script->sp.built_tile), tile) <= radius) {
                scriptIds[scriptsCount] = script->sid;
                scriptsCount += 1;
            }
        }
        extent = extent->next;
    }

    for (int index = 0; index < scriptsCount; index++) {
        int sid = scriptIds[index];

        scriptSetFixedParam(sid, 20);
        scriptSetObjects(sid, nullptr, explosionSource);
        scriptExecProc(sid, SCRIPT_PROC_DAMAGE);
    }

    // TODO: Redundant, we already know `scriptIds` is not NULL.
    if (scriptIds != nullptr) {
        internal_free(scriptIds);
    }

    gSpatialsEnabled = true;

    return 0;
}

} // namespace fallout
