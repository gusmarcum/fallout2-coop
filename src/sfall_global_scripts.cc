#include "sfall_global_scripts.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "animation.h"
#include "critter.h"
#include "db.h"
#include "input.h"
#include "object.h"
#include "platform_compat.h"
#include "scripts.h"
#include "server_loop.h" // serverDedicatedActive
#include "server_players.h"
#include "server_script_rules.h"
#include "sfall_config.h"
#include "sfall_global_vars.h"

namespace fallout {

static constexpr int kGlobalScriptBusyFlags = PROGRAM_FLAG_FATAL_ERROR
    | PROGRAM_FLAG_CHILD_CALL
    | PROGRAM_FLAG_CHILD_SPAWN;

// sfall runs global script procs directly. CE keeps globals outside the normal
// program list, so pending callbacks are resumed here; use a large bounded burst
// to avoid stretching UI callbacks over multiple frames.
static constexpr int kGlobalScriptContinuationBurstSize = 100;

struct GlobalScript {
    Program* program = nullptr;
    int procs[SCRIPT_PROC_COUNT] = { 0 };
    int repeat = 0;
    int count = 0;
    int mode = 0;
    bool once = true;
    // Co-op: the player this script is bound to (-1 = none, it takes the players in turn),
    // and the last one it ran for.
    int playerSlot = -1;
    int lastSlot = -1;
};

struct GlobalScriptTimer {
    Program* program;
    int proc;
    int fixedParam;
};

// The sequence number preserves insertion order when deadlines match.
using GlobalScriptTimers = std::map<std::pair<unsigned int, std::uint64_t>, GlobalScriptTimer>;

struct GlobalScriptsState {
    std::vector<std::string> paths;
    std::vector<GlobalScript> globalScripts;
    GlobalScriptTimers timers;
    GlobalScriptTimers deferredTimers;
    std::uint64_t nextTimerSequence = 0;
    int timerDispatchDepth = 0;
};

static GlobalScriptsState* state = nullptr;

static GlobalScript* sfall_gl_scr_map_program_to_scr(Program* program);

// The name under which a script's player is kept with the sfall globals, so that it is in
// the save. Eight characters, as those names have to be.
static std::string playerSlotKey(const Program* program)
{
    std::uint32_t hash = 2166136261u;
    for (const char* ch = program->name; *ch != '\0'; ch++) {
        hash = (hash ^ static_cast<unsigned char>(tolower(static_cast<unsigned char>(*ch)))) * 16777619u;
    }

    char key[9];
    snprintf(key, sizeof(key), "cp%06x", static_cast<unsigned int>(hash & 0xFFFFFF));
    return key;
}

static bool sfall_gl_scr_is_game_script(const char* fileName)
{
    for (int index = 0; index < scriptsGetListLength(); index++) {
        char gameScriptFileName[100];
        if (scriptsGetFileName(index, gameScriptFileName, sizeof(gameScriptFileName)) == -1) {
            continue;
        }

        if (compat_stricmp(fileName, gameScriptFileName) == 0) {
            return true;
        }
    }

    return false;
}

bool sfall_gl_scr_init()
{
    state = new (std::nothrow) GlobalScriptsState();
    if (state == nullptr) {
        return false;
    }

    // CE: always use "scripts\gl*.int" as global script path
    const char* scriptPath = "scripts\\gl*.int";
    const char* dir = "scripts";
    char** files;
    int filesLength = fileNameListInit(scriptPath, &files);
    if (filesLength != 0) {
        for (int index = 0; index < filesLength; index++) {
            if (sfall_gl_scr_is_game_script(files[index])) {
                continue;
            }

            char path[COMPAT_MAX_PATH];
            snprintf(path, sizeof(path), "%s\\%s", dir, files[index]);
            state->paths.push_back(std::string { path });
        }

        fileNameListFree(&files, 0);
    }

    std::sort(state->paths.begin(), state->paths.end());

    return true;
}

void sfall_gl_scr_reset()
{
    if (state != nullptr) {
        sfall_gl_scr_remove_all();
    }
}

void sfall_gl_scr_exit()
{
    if (state != nullptr) {
        sfall_gl_scr_remove_all();

        delete state;
        state = nullptr;
    }
}

void sfall_gl_scr_exec_start_proc()
{
    for (auto& path : state->paths) {
        Program* program = programCreateByPath(path.c_str());
        if (program != nullptr) {
            scriptDetachedContextRegister(program, DetachedScriptOwnerKind::GlobalScript);

            GlobalScript scr;
            scr.program = program;

            for (ScriptProc action = SCRIPT_PROC_FIRST; action < SCRIPT_PROC_COUNT; action++) {
                scr.procs[action] = programFindProcedure(program, gScriptProcNames[action]);
            }

            int savedSlot;
            if (sfall_gl_vars_fetch(playerSlotKey(program).c_str(), savedSlot)) {
                scr.playerSlot = savedSlot - 1;
            }

            state->globalScripts.push_back(std::move(scr));

            ServerActorScope scope(sfall_gl_scr_player(program));
            programInterpret(program, -1);
        }
    }

    tickersAdd(sfall_gl_scr_process_input);
}

void sfall_gl_scr_remove_all()
{
    tickersRemove(sfall_gl_scr_process_input);

    for (auto& scr : state->globalScripts) {
        scriptDetachedContextUnregister(scr.program);
        programFree(scr.program);
    }

    state->globalScripts.clear();
    state->timers.clear();
    state->deferredTimers.clear();
    state->nextTimerSequence = 0;
}

static bool sfall_gl_scr_can_execute_proc(Program* program, int proc)
{
    // matches check in scriptExecProc()
    return proc != -1 && (program->flags & kGlobalScriptBusyFlags) == 0;
}

// Execute proc if it is found and not "busy".  Returns true if proc was executed
static bool sfall_gl_scr_execute_proc_if_ready(Program* program, int proc)
{
    if (!sfall_gl_scr_can_execute_proc(program, proc)) {
        return false;
    }

    programExecuteProcedure(program, proc);
    return true;
}

std::optional<unsigned int> sfall_gl_scr_next_timer_time()
{
    if (state == nullptr) {
        return std::nullopt;
    }

    for (const auto& [deadline, timer] : state->timers) {
        if (sfall_gl_scr_can_execute_proc(timer.program, timer.proc)) {
            return deadline.first;
        }
    }
    return std::nullopt;
}

void sfall_gl_scr_execute_due_timers(unsigned int now)
{
    if (state == nullptr) {
        return;
    }

    auto& timers = state->timers;
    auto& deferredTimers = state->deferredTimers;
    state->timerDispatchDepth++;
    while (!timers.empty() && timers.begin()->first.first <= now) {
        auto timer = timers.extract(timers.begin());
        const GlobalScriptTimer& event = timer.mapped();
        if (!sfall_gl_scr_can_execute_proc(event.program, event.proc)) {
            // Leave busy scripts for the next queue pass, including during
            // nested queue processing triggered by another callback.
            deferredTimers.insert(std::move(timer));
            continue;
        }

        ScriptContextRef context;
        int previousFixedParam = 0;
        if (scriptContextResolve(event.program, &context) && context.detached != nullptr) {
            previousFixedParam = context.detached->fixedParam;
        }

        scriptDetachedContextSetFixedParam(event.program, event.fixedParam);
        programExecuteProcedure(event.program, event.proc);
        // TODO: If the timed procedure starts a child script or other suspended
        // flow, keep fixedParam until the procedure actually completes.
        scriptDetachedContextSetFixedParam(event.program, previousFixedParam);
    }

    if (--state->timerDispatchDepth == 0) {
        timers.merge(deferredTimers);
    }
}

void sfall_gl_scr_exec_map_update_scripts(ScriptProc proc)
{
    for (auto& scr : state->globalScripts) {
        if (scr.mode == 0 || scr.mode == 3) {
            sfall_gl_scr_execute_proc_if_ready(scr.program, scr.procs[proc]);
        }
    }
}

static void sfall_gl_scr_process_simple(int mode1, int mode2)
{
    for (auto& scr : state->globalScripts) {
        if (scr.repeat != 0 && (scr.mode == mode1 || scr.mode == mode2)) {
            scr.count++;
            if (scr.count >= scr.repeat) {
                if (sfall_gl_scr_execute_proc_if_ready(scr.program, scr.procs[SCRIPT_PROC_START])) {
                    scr.count = 0;
                } else {
                    scr.count = scr.repeat;
                }
            }
        }
    }

    // reg_anim_combat_check flips the global gRegAnimCombatCheck flag in
    // animation.cc. Resetting it only once after the whole loop means one
    // global script can disable the combat check and leak that setting into
    // later global scripts executed in the same tick. Might be better to save/restore.
    animationResetCombatCheck();
}

void sfall_gl_scr_process_main()
{
    sfall_gl_scr_process_simple(0, 3);
}

void sfall_gl_scr_process_input()
{
    // The server's background pump runs this ticker too. It runs these scripts from its
    // own beat instead, with a player to be dude_obj and at the game's rate.
    if (serverDedicatedActive()) {
        return;
    }
    sfall_gl_scr_process_simple(1, 1);
}

void sfall_gl_scr_process_worldmap()
{
    sfall_gl_scr_process_simple(2, 3);
}

static bool playerCanRunScript(int slot)
{
    Object* player = playerActorAt(slot);
    return player != nullptr && playerActorOnline(slot) && !critterIsDead(player);
}

// Whose turn it is to be dude_obj for this script. A script written for one player looks at
// dude_obj's pockets, so with several of them each gets a look in turn. One that changed a
// player's numbers (the Restoration Project's alcohol addiction takes a point of Agility and
// Charisma, and gives them back a week later) waits for that same player instead.
// Null: nobody it could run for now.
static Object* nextPlayerForScript(GlobalScript& scr, bool onWorldmap)
{
    if (scr.playerSlot >= 0 && scr.playerSlot < playerActorCount()) {
        return playerCanRunScript(scr.playerSlot) ? playerActorAt(scr.playerSlot) : nullptr;
    }

    if (onWorldmap) {
        return gDude; // whoever leads the trip
    }

    const int count = playerActorCount();
    for (int step = 1; step <= count; step++) {
        const int slot = (scr.lastSlot + step) % count;
        if (playerCanRunScript(slot)) {
            scr.lastSlot = slot;
            return playerActorAt(slot);
        }
    }
    return nullptr;
}

void sfall_gl_scr_process_server(bool onWorldmap)
{
    // A beat is a tenth of a second and the scripts count frames of a game drawn at about
    // sixty a second.
    constexpr int kFramesPerBeat = 6;

    if (state == nullptr || state->globalScripts.empty()) {
        return;
    }

    const int ownMode = onWorldmap ? 2 : 0;
    for (auto& scr : state->globalScripts) {
        if (scr.repeat == 0 || (scr.mode != ownMode && scr.mode != 1 && scr.mode != 3)) {
            continue;
        }

        scr.count += kFramesPerBeat;
        if (scr.count < scr.repeat) {
            continue;
        }
        scr.count = scr.repeat;

        if (!sfall_gl_scr_can_execute_proc(scr.program, scr.procs[SCRIPT_PROC_START])) {
            continue;
        }

        Object* player = nextPlayerForScript(scr, onWorldmap);
        if (player == nullptr) {
            continue;
        }

        ServerActorScope scope(player);
        programExecuteProcedure(scr.program, scr.procs[SCRIPT_PROC_START]);
        scr.count = 0;
    }

    animationResetCombatCheck();
}

int sfall_gl_scr_count()
{
    return state != nullptr ? static_cast<int>(state->globalScripts.size()) : 0;
}

static GlobalScript* sfall_gl_scr_map_program_to_scr(Program* program)
{
    auto it = std::find_if(state->globalScripts.begin(),
        state->globalScripts.end(),
        [&program](const GlobalScript& scr) {
            return scr.program == program;
        });
    return it != state->globalScripts.end() ? &(*it) : nullptr;
}

Object* sfall_gl_scr_player(Program* program)
{
    const GlobalScript* scr = state != nullptr ? sfall_gl_scr_map_program_to_scr(program) : nullptr;
    return scr != nullptr && scr->playerSlot >= 0 && scr->playerSlot < playerActorCount()
        ? playerActorAt(scr->playerSlot)
        : nullptr;
}

Program* sfall_gl_scr_find(bool (*wanted)(Program* program))
{
    if (state != nullptr) {
        for (const GlobalScript& scr : state->globalScripts) {
            if (scr.program != nullptr && wanted(scr.program)) {
                return scr.program;
            }
        }
    }
    return nullptr;
}

void sfall_gl_scr_set_player(Program* program, Object* player)
{
    // Also with one player in the world: somebody may join later.
    // Et Tu's script changes everybody's (serverScreenChangedForOthers).
    if (state == nullptr || playerActorCount() < 1 || serverScriptIsEtTuMechanics(program)) {
        return;
    }

    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    const int slot = playerActorSlotOf(player);
    if (scr != nullptr && slot >= 0 && scr->playerSlot != slot) {
        scr->playerSlot = slot;
        sfall_gl_vars_store(playerSlotKey(program).c_str(), slot + 1);
    }
}

bool sfall_gl_scr_add_timer_event(Program* program, int delay, int fixedParam)
{
    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr == nullptr) {
        return false;
    }

    const int proc = scr->procs[SCRIPT_PROC_TIMED];
    if (proc != -1) {
        const unsigned int dueTime = gameTimeGetTime() + static_cast<unsigned int>(delay);
        state->timers.emplace(std::make_pair(dueTime, state->nextTimerSequence++),
            GlobalScriptTimer { program, proc, fixedParam });
    }
    return true;
}

static bool sfall_gl_scr_cancel_timers(Program* program, std::optional<int> fixedParam)
{
    if (sfall_gl_scr_map_program_to_scr(program) == nullptr) {
        return false;
    }

    for (auto* timers : { &state->timers, &state->deferredTimers }) {
        for (auto it = timers->begin(); it != timers->end();) {
            const auto& timer = it->second;
            if (timer.program == program && (!fixedParam || timer.fixedParam == *fixedParam)) {
                it = timers->erase(it);
            } else {
                ++it;
            }
        }
    }
    return true;
}

bool sfall_gl_scr_remove_timer_events(Program* program, int fixedParam)
{
    return sfall_gl_scr_cancel_timers(program, fixedParam);
}

bool sfall_gl_scr_remove_all_timer_events(Program* program)
{
    return sfall_gl_scr_cancel_timers(program, std::nullopt);
}

bool sfall_gl_scr_is_global_script(Program* program)
{
    return state != nullptr && sfall_gl_scr_map_program_to_scr(program) != nullptr;
}

void sfall_gl_scr_set_repeat(Program* program, int frames)
{
    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr != nullptr) {
        scr->repeat = frames;
    }
}

void sfall_gl_scr_set_type(Program* program, int type)
{
    if (type < 0 || type > 3) {
        return;
    }

    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr != nullptr) {
        scr->mode = type;
    }
}

bool sfall_gl_scr_is_loaded(Program* program)
{
    GlobalScript* scr = sfall_gl_scr_map_program_to_scr(program);
    if (scr != nullptr) {
        if (scr->once) {
            scr->once = false;
            return true;
        }

        return false;
    }

    // Not a global script.
    return true;
}

void sfall_gl_scr_update(int burstSize)
{
    int globalScriptBurstSize = std::max(burstSize, kGlobalScriptContinuationBurstSize);
    for (auto& scr : state->globalScripts) {
        programInterpret(scr.program, globalScriptBurstSize);
        programProcessProcedureEvents(scr.program);
    }
}

} // namespace fallout
