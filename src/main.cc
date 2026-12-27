#include "main.h"

#include <algorithm>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <chrono>
#include <thread>

#include <algorithm>
#include <vector>

#include "actions.h"
#include "skilldex.h"
#include "animation.h"
#include "art.h"
#include "wire_defs.h" // kCoopRelease
#include "coop_data.h"
#include "automap.h" // automapShow — the Motion Sensor opens OUR automap
#include "autorun.h"
#include "barter_intent.h"
#include "character_editor.h" // characterEditorShow — the creation screen, reused for co-op joins
#include "character_selector.h"
#include "character_transaction.h"
#include "client_present.h"
#include "client_dialog.h"
#include "client_barter.h"
#include "client_trade.h" // player-to-player trade: session windows + finalize
#include "server_players.h" // playerActorIs — a dead player body is revived, not looted
#include "client_steal.h" // viewer half of a server-owned steal session
#include "client_net.h"
#include "client_say.h"
#include "combat.h" // _combat_attack_this + combatSetViewerAttackHook (§3.b crosshair attack)
#include "color.h"
#include "combat_intent.h"
#include "command.h"
#include "content_config.h"
#include "coop_menu.h"
#include "credits.h"
#include "critter.h"
#include "display_monitor.h" // death / revive prompts
#include "game_ui.h" // gameUiEnable — the input-lock watchdog (bugs/016)
#include "msg_channel.h" // kMsgChannelSystem — the watchdog's release notice (bugs/025)
#include "cycle.h"
#include "db.h"
#include "dbox.h" // showDialogBox — vanilla pipboy-in-combat refusal
#include "debug.h"
#include "dialog_intent.h"
#include "draw.h"
#include "elevator.h" // elevatorPickLevel — the co-op elevator panel
#include "endgame.h"
#include "game.h"
#include "game_dialog.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "game_sound.h"
#include "game_speed.h"
#include "input.h"
#include "input_replay.h"
#include "interface.h" // weapon-slot hit-mode cycle / hand swap (viewer attack UX)
#include "inventory.h" // inventoryOpen — viewer inventory screen (player-UI Slice 3)
#include "item.h"
#include "kb.h"
#include "loadsave.h"
#include "loot_highlight.h"
#include "mainmenu.h"
#include "map.h"
#include "mouse.h"
#include "object.h"
#include "palette.h"
#include "party_member.h"
#include "perk.h"
#include "pipboy.h"
#include "platform_compat.h"
#include "preferences.h"
#include "proto.h"
#include "proto_instance.h"
#include "random.h"
#include "scheduler.h"
#include "scripts.h"
#include "server_loop.h"
#include "settings.h"
#include "sim_clock.h"
#include "skill.h"
#include "sfall_config.h"
#include "sfall_callbacks.h"
#include "sfall_global_scripts.h"
#include "stat.h"
#include "state_dump.h"
#include "svga.h"
#include "text_font.h"
#include "tile.h"
#include "trait.h"
#include "window.h"
#include "window_manager.h"
#include "window_manager_private.h"
#include "word_wrap.h"
#include "worldmap.h"
#include "worldmap_ui.h"

namespace fallout {

static bool falloutInit(int argc, char** argv);
static int main_reset_system();
static void main_exit_system();
static int _main_load_new(char* fname);
static int main_loadgame_new();
static void main_unload_new();
static void mainParseCommandLineArguments(int argc, char** argv);
static bool mainTryParseDevLoadGameSlot(const char* value, int* slotPtr);
static void mainHandleDevEndgameRequests();
static void mainRequestDevEndgameIfNeeded();
static void mainRunDevEndgameMovieIfNeeded();
static void mainLoop();
static void mainRunGameLoopAndCleanup();
static void showDeath();
static int mainHeadlessProbe();
static int mainClientViewer(const char* connectSpec);
static void _main_death_voiceover_callback();
static int _mainDeathGrabTextFile(const char* fileName, char* dest);
static int _mainDeathWordWrap(char* text, int width, short* beginnings, short* count);

// VIEWER FADE WATCHDOG. The tick at which the server's fade-out took our screen to
// black, or 0 for "not faded out by the wire". The main loop refuses to leave the
// screen black longer than this — see the fade block in mainClientViewer for why
// that bound is not optional.
//
// The ceiling is generous on purpose: a legitimate script sequence can hold a fade
// across a time skip and a map-update proc, so this must not clip a working fade in
// normal play. It is a brick-preventer, not a pacing knob.
static constexpr unsigned int kViewerFadeBlackMaxMs = 6000;
// A scripted input lock held longer than this with no release is treated as leaked
// (bugs/016). Generous: a real cutscene legitimately holds the controls for a while.
static constexpr unsigned int kViewerUiLockMaxMs = 15000;
static unsigned int gViewerFadeBlackSinceMs = 0;

// PARTY WIPE: how long the viewer waits for the combat presentation to finish
// showing the last hit before it plays the death screen over it, and how long it
// waits afterwards for the server's reload to rebuild the world before fading
// back in on its own.
static constexpr unsigned int kViewerWipePresentationMaxMs = 4000;
static constexpr unsigned int kViewerWipeReloadMaxMs = 30000;
// A worldmap trip that ends in a map load: how long the viewer holds on black for the
// new snapshot before giving up and showing whatever it has (bugs/021). A load plus a
// snapshot is one to three seconds on a LAN; this bound only matters if the server
// failed the load, and then the old map is the honest thing to show.
static constexpr unsigned int kViewerMapChangeHoldMaxMs = 15000;
static unsigned int gViewerWipeSinceMs = 0;
// Same grace period, for the ending: let the blow that won the game finish drawing
// before the slide show takes the screen.
static unsigned int gViewerEndgameSinceMs = 0;

// 0x5194C8 mainMap
static char _mainMap[] = "artemple.map";

// 0x5194D8 main_game_paused
static int _main_game_paused = 0;

// 0x5194E8 main_show_death_scene
static bool _main_show_death_scene = false;

// 0x614838 main_death_voiceover_done
static bool _main_death_voiceover_done;

static int commandLineDevLoadGameSlot = -1;
static bool commandLineDevEndgame = false;
static bool commandLineDevEndgameMovie = false;

// 0x48099C
int falloutMain(int argc, char** argv)
{
    coopMenuDecide(argc, argv);

    if (!autorunMutexCreate()) {
        return 1;
    }

    if (!falloutInit(argc, argv)) {
        return 1;
    }

    mainParseCommandLineArguments(argc, argv);

    // Phase 0 headless probe (REWRITE_PLAN.md): boot straight into a map,
    // tick the simulation, dump canonical state, exit. Bypasses movies,
    // main menu and character selector entirely.
    if (getenv("F2_HEADLESS_PROBE") != nullptr) {
        int probeRc = mainHeadlessProbe();
        main_exit_system();
        autorunMutexClose();
        return probeRc;
    }

    // STEP-4 live viewer (CLIENT_JOIN_DESIGN.md §A/§E): F2_CLIENT_CONNECT=host:port
    // connects to a running f2_server, receives the binary join snapshot, becomes
    // present on the server's map, and renders the live wire stream as a read-only
    // viewer. Bypasses the menu/character selector like the headless probe.
    if (const char* connectSpec = getenv("F2_CLIENT_CONNECT")) {
        int viewerRc = mainClientViewer(connectSpec);
        main_exit_system();
        autorunMutexClose();
        return viewerRc;
    }

    // SFALL: Allow to skip intro movies
    int skipOpeningMovies = settings.ui.skip_opening_movies;
    // The co-op menu opens at once: it is what people start every time.
    if (skipOpeningMovies < 1 && !coopMenuActive()) {
        gameMoviePlay(MOVIE_IPLOGO, GameMovieFlags::FadeIn);
        gameMoviePlay(MOVIE_INTRO, GameMovieFlags::None);
        gameMoviePlay(MOVIE_CREDITS, GameMovieFlags::None);
    } else {
        // If the splash is shown but opening movies are skipped, fade it out
        // before the main menu starts its normal fade-in.
        paletteFadeTo(gPaletteBlack);
    }

    coopMenuInit();
    if (mainMenuWindowInit() == 0) {
        bool done = false;
        while (!done) {
            keyboardReset();
            if (!backgoundSoundIsPlaying()) {
                const char* track = gameSoundGetMusicOverride("main_menu_music", "07desert");
                // The co-op menu has music to go with its own picture. A mod that keeps its
                // picture or picks its own menu music keeps that music too.
                bool coopTrack = coopMenuPictureName() != nullptr && compat_stricmp(track, "07desert") == 0;
                if (!coopTrack || _gsound_background_play_level_music("21sf", GameSoundReadLimitMode::LimitBefore) != 0) {
                    _gsound_background_play_level_music(track, GameSoundReadLimitMode::LimitBefore);
                }
            }
            mainMenuWindowUnhide(true);

            mouseShowCursor();
            int devLoadGameSlot = commandLineDevLoadGameSlot;
            MainMenuOption mainMenuRc;
            if (devLoadGameSlot != -1) {
                commandLineDevLoadGameSlot = -1;
                mainMenuRc = MainMenuOption::LoadGame;
            } else {
                mainMenuRc = mainMenuWindowHandleEvents();
            }
            mouseHideCursor();

            switch (mainMenuRc) {
            case MainMenuOption::Intro:
                mainMenuWindowHide(true);
                gameMoviePlay(MOVIE_INTRO, GameMovieFlags::StopMusic);
                gameMoviePlay(MOVIE_CREDITS, GameMovieFlags::None);
                break;
            case MainMenuOption::NewGame: {
                mainMenuBeginSubscreen();
                if (characterSelectorOpen() == 2) {
                    mainMenuFinishSubscreen();

                    gameMoviePlay(MOVIE_ELDER, GameMovieFlags::StopMusic);
                    randomSeedPrerandom(-1);

                    // SFALL: Call "before start" event
                    sfallOnBeforeGameStart();

                    // SFALL: Override starting map.
                    char* mapName = nullptr;
                    configGetString(&gContentConfig, CONTENT_CONFIG_START_SECTION, "map", &mapName, nullptr);

                    char* mapNameCopy = compat_strdup(mapName != nullptr ? mapName : _mainMap);
                    _main_load_new(mapNameCopy);
                    free(mapNameCopy);

                    // SFALL: AfterNewGameStartHook.
                    sfall_gl_scr_exec_start_proc();
                    // SFALL: Call "after loading" event
                    sfallOnAfterNewGame();
                    sfallOnAfterGameStarted();
                    gGameLoaded = true;

                    mainRunGameLoopAndCleanup();
                    mainMenuWindowInit();
                } else {
                    mainMenuCancelSubscreen();
                }
                break;
            }
            case MainMenuOption::LoadGame: {
                mainMenuBeginSubscreen();

                // NOTE: Uninline.
                main_loadgame_new();

                if (devLoadGameSlot != -1) {
                    lsgDevSetLoadGameSlot(devLoadGameSlot);
                }
                int loadGameRc = lsgLoadGame(LoadSaveMode::FromMainMenu);
                if (loadGameRc == -1) {
                    debugPrint("\n ** Error running LoadGame()! **\n");
                }

                if (loadGameRc > 0) {
                    mainMenuFinishSubscreen();
                    mainRunGameLoopAndCleanup();
                    mainMenuWindowInit();
                } else {
                    main_unload_new();
                    mainMenuCancelSubscreen();
                    if (loadGameRc < 0) {
                        main_reset_system();
                    }
                }
                break;
            }
            case MainMenuOption::HostGame:
                coopMenuHost();
                break;
            case MainMenuOption::JoinGame:
                coopMenuJoin();
                break;
            case MainMenuOption::Timeout:
                debugPrint("Main menu timed-out\n");
                // FALLTHROUGH
            case MainMenuOption::ScreenSaver:
                if (coopMenuActive()) {
                    break; // it has no Intro, and friends may be playing
                }
                mainMenuWindowHide(true);
                gameMoviePlay(MOVIE_INTRO, GameMovieFlags::PauseMusic);
                break;
            case MainMenuOption::Options: {
                if (coopMenuActive()) {
                    coopMenuOptions();
                    break;
                }
                mainMenuBeginSubscreen();
                doPreferences(true);
                mainMenuCancelSubscreen();
                break;
            }
            case MainMenuOption::Credits:
                mainMenuWindowHide(true);
                creditsOpen("credits.txt", InterfaceFrameId::Invalid, false);
                break;
            case MainMenuOption::Quotes:
                // NOTE: There is a strange cmp at 0x480C50. Both operands are
                // zero, set before the loop and do not modify afterwards. For
                // clarity this condition is omitted.
                mainMenuWindowHide(true);
                creditsOpen("quotes.txt", InterfaceFrameId::Invalid, true);
                break;
            case MainMenuOption::Exit:
            case MainMenuOption::Invalid:
                if (coopMenuActive() && !coopMenuMayExit()) {
                    _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;
                    break;
                }
                done = true;
                mainMenuWindowHide(true);
                mainMenuWindowFree();
                backgroundSoundDelete();
                break;
            case MainMenuOption::SelfRun:
                break;
            }
        }
    }

    coopMenuExit();

    // NOTE: Uninline.
    main_exit_system();

    autorunMutexClose();

    return 0;
}

// 0x480CC0
static bool falloutInit(int argc, char** argv)
{
    // set flag to 1 to initialize _screen_buffer for WINDOW_TRANSPARENT
    if (gameInitWithOptions("FALLOUT II", false, 0, WINDOW_MANAGER_INIT_FLAG_BUFFERED, argc, argv) == -1) {
        return false;
    }

    return true;
}

static void mainParseCommandLineArguments(int argc, char** argv)
{
    const char* devLoadGamePrefix = "--dev-load-game=";
    size_t devLoadGamePrefixLength = strlen(devLoadGamePrefix);

    for (int arg = 1; arg < argc; arg += 1) {
        if (strncmp(argv[arg], devLoadGamePrefix, devLoadGamePrefixLength) == 0) {
            int slot;
            if (mainTryParseDevLoadGameSlot(argv[arg] + devLoadGamePrefixLength, &slot)) {
                commandLineDevLoadGameSlot = slot;
            } else {
                debugPrint("MAIN: invalid --dev-load-game value '%s'\n", argv[arg] + devLoadGamePrefixLength);
            }
        } else if (strcmp(argv[arg], "--dev-endgame") == 0) {
            commandLineDevEndgame = true;
        } else if (strcmp(argv[arg], "--dev-endgame-movie") == 0) {
            commandLineDevEndgameMovie = true;
        }
    }
}

static bool mainTryParseDevLoadGameSlot(const char* value, int* slotPtr)
{
    if (value == nullptr || slotPtr == nullptr) {
        return false;
    }

    char* end = nullptr;
    long slotNumber = strtol(value, &end, 10);
    if (end == value || *end != '\0' || slotNumber < 1 || slotNumber > lsgGetTotalSlotCount()) {
        return false;
    }

    *slotPtr = static_cast<int>(slotNumber - 1);
    return true;
}

static void mainHandleDevEndgameRequests()
{
    if (commandLineDevEndgame && commandLineDevEndgameMovie) {
        commandLineDevEndgame = false;
        commandLineDevEndgameMovie = false;
        endgamePlaySlideshow();
        endgamePlayMovie();
        return;
    }

    mainRequestDevEndgameIfNeeded();
    mainRunDevEndgameMovieIfNeeded();
}

static void mainRequestDevEndgameIfNeeded()
{
    if (!commandLineDevEndgame) {
        return;
    }

    commandLineDevEndgame = false;
    scriptsRequestEndgame();
}

static void mainRunDevEndgameMovieIfNeeded()
{
    if (!commandLineDevEndgameMovie) {
        return;
    }

    commandLineDevEndgameMovie = false;
    endgamePlayMovie();
}

// NOTE: Inlined.
//
// 0x480D0C
static int main_reset_system()
{
    gameReset();

    return 1;
}

// NOTE: Inlined.
//
// 0x480D18
static void main_exit_system()
{
    backgroundSoundDelete();

    gameExit();
}

// 0x480D4C
static int _main_load_new(char* mapFileName)
{
    gameSpeedReset();
    _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;
    _main_show_death_scene = 0;
    gDude->flags &= ~OBJECT_FLAT;
    objectShow(gDude, nullptr);
    mouseHideCursor();

    int win = windowCreate(0, 0, screenGetWidth(), screenGetHeight(), COLOR_BLACK, WINDOW_MODAL | WINDOW_MOVE_ON_TOP);
    windowRefresh(win);

    colorPaletteLoad("color.pal");
    paletteFadeTo(_cmap);
    mapInit();
    gameMouseSetCursor(MOUSE_CURSOR_NONE);
    mouseShowCursor();
    mapLoadByName(mapFileName);

    // SFALL: Fix the starting position of the player's marker on the world map
    // when starting a new game with a custom starting map.
    City areaIdx;
    if (wmMatchAreaContainingMapIdx(gMapHeader.index, &areaIdx) == 0) {
        if (wmStartWorldPosIsConfigured()) {
            wmSetPartyCurArea(areaIdx);
            wmClearPartyWalking();
        } else {
            wmTeleportToArea(areaIdx);
        }
    }

    wmMapMusicStart();
    paletteFadeTo(gPaletteWhite);
    windowDestroy(win);
    colorPaletteLoad("color.pal");
    paletteFadeTo(_cmap);
    return 0;
}

// NOTE: Inlined.
//
// 0x480DF8
static int main_loadgame_new()
{
    _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;
    _main_show_death_scene = 0;

    gDude->flags &= ~OBJECT_FLAT;

    objectShow(gDude, nullptr);
    mouseHideCursor();

    mapInit();

    gameMouseSetCursor(MOUSE_CURSOR_NONE);
    mouseShowCursor();

    return 0;
}

// 0x480E34
static void main_unload_new()
{
    objectHide(gDude, nullptr);
    mapExit();
}

// 0x480E48
static void mainLoop()
{
    bool cursorWasHidden = cursorIsHidden();
    if (cursorWasHidden) {
        mouseShowCursor();
    }

    _main_game_paused = 0;

    scriptsEnable();

    while (_game_user_wants_to_quit == GAME_QUIT_REQUEST_NONE) {
        int keyCode = inputGetInput();

        // SFALL: MainLoopHook.
        sfall_gl_scr_process_main();

        gameHandleKey(keyCode, false);

        // LALT toggles the yellow highlight-lootables overlay (corpses,
        // containers, ground items). Polled here so it works in solo and as the
        // co-op viewer (both drive this loop).
        lootHighlightUpdate();

        scriptsHandleRequests();

        mapHandleTransition();

        if (_main_game_paused != 0) {
            _main_game_paused = 0;
        }

        if ((gDude->data.critter.combat.results & (DAM_DEAD | DAM_KNOCKED_OUT)) != 0) {
            endgameSetupDeathEnding(ENDGAME_DEATH_ENDING_REASON_DEATH);
            _main_show_death_scene = 1;
            _game_user_wants_to_quit = GAME_QUIT_REQUEST_MAIN_MENU;
        }

        renderFpsCounter();
        scheduler.finishUpdate();
    }

    scriptsDisable();

    if (cursorWasHidden) {
        mouseHideCursor();
    }
}

static void mainRunGameLoopAndCleanup()
{
    mainHandleDevEndgameRequests();
    mainLoop();
    paletteFadeTo(gPaletteWhite);

    // NOTE: Uninline.
    main_unload_new();

    // NOTE: Uninline.
    main_reset_system();

    if (_main_show_death_scene != 0) {
        showDeath();
        _main_show_death_scene = 0;
    }
}

// Phase 0 probe: new game with a premade character on a given map, N sim
// iterations of the same pump mainLoop() uses (minus input/render), then a
// canonical state dump. Controlled via env vars:
//   F2_PROBE_MAP   map file name (default "artemple.map")
//   F2_PROBE_TICKS loop iterations (default 100)
//   F2_PROBE_DUMP  dump file path (default "state_dump.txt")
//   F2_PROBE_SEED  RNG seed (default 1337)
static int mainHeadlessProbe()
{
    // Mark the whole probe run headless so modal UI drivers (e.g. the pipboy
    // rest loop) skip window/render/real-time pacing on BOTH the legacy
    // F2_PROBE_ACTIONS pump and the F2_SERVER_LOOP path.
    headlessProbeSetActive(true);

    const char* mapName = getenv("F2_PROBE_MAP");
    if (mapName == nullptr) {
        mapName = "artemple.map";
    }

    const char* ticksValue = getenv("F2_PROBE_TICKS");
    int ticks = ticksValue != nullptr ? atoi(ticksValue) : 100;

    const char* dumpPath = getenv("F2_PROBE_DUMP");
    if (dumpPath == nullptr) {
        dumpPath = "state_dump.txt";
    }

    const char* seedValue = getenv("F2_PROBE_SEED");
    int seed = seedValue != nullptr ? atoi(seedValue) : 1337;

    // Same dude setup the character selector performs on "Take".
    char gcdPath[COMPAT_MAX_PATH];
    strcpy(gcdPath, "premade\\combat.gcd");
    if (_proto_dude_init(gcdPath) == -1) {
        debugPrint("headless-probe: dude init failed\n");
        return 1;
    }

    randomSeedPrerandom(seed);

    char* mapNameCopy = compat_strdup(mapName);
    _main_load_new(mapNameCopy);
    free(mapNameCopy);

    debugPrint("headless-probe: map '%s' loaded, running %d ticks (pump iteration %u)\n",
        mapName, ticks, inputReplayGetIteration());

    // F2_PROBE_AGGRO=N: make the N critters nearest to the dude hostile and
    // request combat — a deterministic combat fixture exercising turn order,
    // AI, to-hit, damage and death without any UI-coordinate scripting.
    // Dude turns must be ended by the input trace (SPACE key events).
    const char* aggroValue = getenv("F2_PROBE_AGGRO");
    if (aggroValue != nullptr) {
        probeApplyAggro(atoi(aggroValue));
    }

    // F2_PROBE_LISTMAPS=1: print the worldmap's map index -> file name table
    // and exit (helper for authoring golden cases).
    if (getenv("F2_PROBE_LISTMAPS") != nullptr) {
        char mapName16[32];
        for (int mapIdx = 0; mapIdx < wmMapMaxCount(); mapIdx++) {
            if (wmMapIdxToName(static_cast<Map>(mapIdx), mapName16, sizeof(mapName16)) == 0) {
                debugPrint("headless-probe: map %d = %s\n", mapIdx, mapName16);
            }
        }
        return 0;
    }

    // F2_PROBE_ACTIONS="tick:action:arg,..." — invoke core entry points at
    // scheduled loop iterations so golden traces cover sim paths that have
    // no UI-free trigger (coverage-before-conversion rule, WORKLIST_P1.md).
    // Actions: xp:N, rad:N, poison:N, drug:PID, hurt:N, useskill:SKILL,
    // useskillon:SKILL (use skill on nearest wounded critter),
    // usedoor:0, give:PID, drop:PID, usedrug:PID, useitem:PID, unload:PID,
    // wmtravel:XXXXYYYY (worldmap travel to destX*10000+destY),
    // rest:N (rest N game minutes), restopt:N (rest-menu option N).
    struct ProbeAction {
        int tick;
        char name[16];
        int arg;
        // Optional 4th field (tick:name:arg:arg2). Barter verbs use it as the
        // item quantity; -1 means "unspecified" (the drain moves a full stack).
        int arg2;
    };
    std::vector<ProbeAction> probeActions;

    const char* actionsValue = getenv("F2_PROBE_ACTIONS");
    if (actionsValue != nullptr) {
        char* copy = compat_strdup(actionsValue);
        for (char* token = strtok(copy, ","); token != nullptr; token = strtok(nullptr, ",")) {
            ProbeAction action;
            action.arg2 = -1;
            if (sscanf(token, "%d:%15[^:]:%d:%d", &(action.tick), action.name, &(action.arg), &(action.arg2)) >= 3) {
                probeActions.push_back(action);
            } else {
                debugPrint("headless-probe: bad action '%s'\n", token);
            }
        }
        free(copy);
    }

    scriptsEnable();

    // Apply the probe actions scheduled for tick `i` by calling core entry
    // points directly (no key/mouse events). Shared by the legacy pump loop and
    // the server loop, where it IS the intent-drain step (SERVER_LOOP_DESIGN.md
    // §4: F2_PROBE_ACTIONS is the tick-indexed intent queue v0).
    auto applyProbeActions = [&](int i) {
        for (const ProbeAction& action : probeActions) {
            if (action.tick == i) {
                // Reify the scheduled action as a Command and dispatch it
                // through the unified handler (command.{h,cc}) — the single
                // choke point that later becomes the network command reader.
                Command command;
                command.tick = i;
                strncpy(command.name, action.name, sizeof(command.name));
                command.arg = action.arg;
                command.arg2 = action.arg2;
                commandDispatch(command);
            }
        }
    };

    // STEP-4 join-snapshot round-trip modes (CLIENT_JOIN_DESIGN.md build slice
    // S1). Both short-circuit the tick loop — they exercise the blob save/load
    // pipeline, not the sim — and dump with netid= (state_dump gate) so the
    // harness can assert the §C walk reproduces IDENTICAL netIds on both sides.
    if (const char* blobOut = getenv("F2_SERVER_BLOB_OUT")) {
        // Producer ("server truth"): the map is loaded; number the syncable set
        // (§C), then serialize [map body][dude] and dump the resulting state.
        objectAssignAllNetIds();
        File* stream = fileOpen(blobOut, "wb");
        if (stream == nullptr || mapSaveToStream(stream) == -1) {
            debugPrint("headless-probe: blob write to '%s' FAILED\n", blobOut);
            if (stream != nullptr) {
                fileClose(stream);
            }
            return 1;
        }
        fileClose(stream);
        if (!stateDumpWrite(dumpPath)) {
            return 1;
        }
        main_unload_new();
        return 0;
    }
    if (const char* blobIn = getenv("F2_CLIENT_BLOB_IN")) {
        // Loader ("client"): drop the throwaway probe map and become present on
        // the blob's map. Null the current map name so the inner mapLoad's
        // _map_save_in_game early-returns (no .SAV write / exit procs on the
        // probe map — B4). S4: adopt the server clock before load so map-enter
        // procs read it, not the client's.
        if (const char* blobTime = getenv("F2_CLIENT_BLOB_TIME")) {
            gameTimeSetTime((unsigned int)strtoul(blobTime, nullptr, 10));
        }
        gMapHeader.name[0] = '\0';
        File* stream = fileOpen(blobIn, "rb");
        if (stream == nullptr) {
            debugPrint("headless-probe: blob open '%s' FAILED\n", blobIn);
            return 1;
        }
        mapSetViewerLoad(true); // §E: no map-enter procs — the viewer is a puppet
        int loadRc = mapLoad(stream);
        mapSetViewerLoad(false);
        if (loadRc == -1) {
            debugPrint("headless-probe: blob map load FAILED\n");
            fileClose(stream); // mapLoad does not close on error (err: label)
            return 1;
        }
        // Stream is positioned exactly at the dude blob (mapLoad reads only the
        // map body; the caller owns the handle — map.cc:602). Apply the dude and
        // repoint gDude (B1). _obj_load_dude closes the stream on its OWN error
        // paths, so only close here on success.
        if (_obj_load_dude(stream) == -1) {
            debugPrint("headless-probe: dude blob load FAILED\n");
            return 1;
        }
        fileClose(stream);
        // The saved-bit blob skips mapLoad's first-run _map_fix_critter_combat_data;
        // run it so dangling whoHitMe back-pointers are nulled (matches the
        // producer, whose first-run load nulled them). No active combat on a
        // fresh join → every whoHitMeCid is -1 → all nulled.
        _map_fix_critter_combat_data();
        objectAssignAllNetIds(); // §C: reproduce the walk → identical netIds
        scriptsDisable();        // S1: the viewer is a puppet, sim stays frozen
        if (!stateDumpWrite(dumpPath)) {
            return 1;
        }
        main_unload_new();
        return 0;
    }

    if (const char* streamIn = getenv("F2_CLIENT_STREAM_IN")) {
        // S2 headless joining client (CLIENT_JOIN_DESIGN.md §D): decode a captured
        // F2NS wire — load the blob, apply the live event stream — then dump the
        // reconstructed state. The blob-load path already dumps with netid=.
        if (!clientApplyStreamFile(streamIn)) {
            debugPrint("headless-probe: stream apply from '%s' FAILED\n", streamIn);
            return 1;
        }
        if (!stateDumpWrite(dumpPath)) {
            return 1;
        }
        main_unload_new();
        return 0;
    }

    // F2_SERVER_LOOP=1: run the fixed-timestep server loop
    // (SERVER_LOOP_DESIGN.md) instead of the legacy frame-driven pump. The
    // server loop installs the sim clock + InstantAnimationScheduler +
    // NullPresenter + movie guard + combat auto-end-turn as one interlocked
    // whole; state dumps legitimately shift (game_time / queue timestamps / RNG
    // cadence) and are re-blessed against the semantic-diff gate. The legacy
    // path stays the default and is byte-identical to before.
    if (getenv("F2_SERVER_SERVE") != nullptr) {
        // P5-A serverServe() smoke: the same interlocked server loop as
        // F2_SERVER_LOOP, but driven by the OPEN-ENDED serve loop instead of a
        // fixed tick count. The command queue (applyProbeActions) is fed
        // identically; the stop condition stands in for a real server's
        // "shutdown command / no clients": keep serving until the game requests
        // quit (e.g. the endgame verb sets _game_user_wants_to_quit), with
        // `ticks` retained as a hard safety cap so a headless run can't hang.
        // For any non-quitting case this drains the same beats as serverRun, so
        // its dump matches the F2_SERVER_LOOP golden; the endgame case shuts
        // down early on the quit signal — the server-shaped path's smoke test.
        serverServe(applyProbeActions, [&](int tick) {
            if (_game_user_wants_to_quit != 0) {
                return false;
            }
            return tick + 1 < ticks;
        });
    } else if (getenv("F2_SERVER_LOOP") != nullptr) {
        serverRun(ticks, applyProbeActions);
    } else {
        for (int i = 0; i < ticks; i++) {
            applyProbeActions(i);

            // mainLoop() pump minus rendering. gameHandleKey also dispatches
            // mouse events (event code -2) — required for replayed clicks.
            int keyCode = inputGetInput();
            gameHandleKey(keyCode, false);
            scriptsHandleRequests();
            mapHandleTransition();
        }
    }
    scriptsDisable();

    if (!stateDumpWrite(dumpPath)) {
        debugPrint("headless-probe: state dump to '%s' FAILED\n", dumpPath);
        return 1;
    }
    debugPrint("headless-probe: state dumped to '%s'\n", dumpPath);

    // NOTE: Uninline.
    main_unload_new();

    return 0;
}

// ── Loot open-on-approach (loot slice) ──────────────────────────────────────
// Opening a container/corpse is a two-step on the wire: (1) send the `loot` verb so
// the SERVER walks the dude adjacent (authoritative), (2) once the viewer sees the
// dude arrive (it has the mirror + positions), open the loot modal LOCALLY. The
// modal reads the mirrored container inventory and its take/put reroute to wire
// verbs. No new wire event is needed — the client polls arrival itself. netId==0 =
// no pending loot.
static int gViewerPendingLootNetId = 0;
static unsigned int gViewerPendingLootSince = 0;
// A little longer than the server's approach cap (kInteractionBeatsCap ~15 s): if the
// dude can't path to the target, drop the pending open rather than wait forever.
static const unsigned int kViewerLootApproachTimeoutMs = 16000;

static void viewerArmPendingLoot(ClientConnection& conn, int netId)
{
    // One request per click: a second click on the same container while the first
    // request is still on its way must not send it again (a double click in a fight was
    // charged twice). "On its way" is a second, not the whole approach: a request the
    // server refuses (not this player's turn, too few action points) is never granted,
    // and for the sixteen seconds the pending open lives the player could not ask again.
    if (gViewerPendingLootNetId == netId && getTicksSince(gViewerPendingLootSince) < 1000) {
        return;
    }
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "loot %d", netId);
    conn.sendLine(cmd);
    gViewerPendingLootNetId = netId;
    gViewerPendingLootSince = getTicks();
}

// Called once per viewer-loop iteration. When the dude reaches the pending loot
// target, open the (blocking) loot modal; the service ticker keeps the wire pumping
// inside it and force-closes on combat entry / rebaseline (kLoot is in the modal
// mask). Drops the pending open on timeout, a vanished target, or combat.
static void viewerPollPendingLoot(ClientConnection& conn)
{
    // ►► THE SERVER'S ANSWER OUTRANKS OUR GUESS. It fires the loot interaction (on
    // arrival, or immediately when the dude is already adjacent) and now says so with
    // an addressed grant; that is the authoritative "the container is open".
    // A server grant confirms authoritative arrival, but this actor's combat
    // replay may still be walking there. Wait before consuming the grant, so
    // the loot screen opens only after the approach has been shown.
    if (conn.inCombat() && gDude != nullptr
        && (animationIsBusyIgnoringFidgets(gDude) || clientAnimActiveFor(gDude))) {
        return;
    }
    int granted = conn.takeLootGrant();
    if (granted != 0) {
        gViewerPendingLootNetId = granted;
    }
    if (gViewerPendingLootNetId == 0) {
        return;
    }
    Object* container = objectFindByNetId(gViewerPendingLootNetId);
    if (container == nullptr || gDude == nullptr || container->elevation != gDude->elevation) {
        // ►► NOT SILENTLY. These three bail-outs (gone / wrong floor / timeout) used to
        // drop the pending open without a word, so "I clicked and no screen appeared"
        // had four indistinguishable causes and no way to tell them apart.
        if (getenv("F2_TRACE_EVENTS") != nullptr) {
            fprintf(stderr, "[loot-drop] net=%d reason=%s\n", gViewerPendingLootNetId,
                container == nullptr ? "no such object in the mirror"
                    : gDude == nullptr ? "no dude"
                                       : "different elevation");
        }
        gViewerPendingLootNetId = 0;
        return;
    }
    // Adjacency alone can open once before the grant, then again on its arrival.
    if (granted != 0) {
        gViewerPendingLootNetId = 0;
        // The client's belief at the moment it decides to open the screen, to be read
        // against the server's "not adjacent" line (server_control.cc). If the tiles
        // here disagree with the server's, the mirror is wrong and the sprite is drawn
        // somewhere the object is not; if they AGREE, the desync is elsewhere and the
        // glide/offset theory is dead. Also prints the sub-tile pixel offset, since a
        // stale glide offset moves the SPRITE without moving obj->tile — the case where
        // the tiles match yet the body still looks misplaced.
        if (getenv("F2_TRACE_EVENTS") != nullptr) {
            fprintf(stderr,
                "[loot-open] net=%d dude tile=%d elev=%d off=%d/%d |"
                " target tile=%d elev=%d off=%d/%d | dist=%d\n",
                container->netId, gDude->tile, gDude->elevation, gDude->x, gDude->y,
                container->tile, container->elevation, container->x, container->y,
                objectGetDistanceBetween(gDude, container));
        }
        // In combat the server already opened the container authoritatively and
        // charged the 3 AP for it (server_control.cc kInteractLoot), so this
        // screen is sanctioned and must survive the service ticker's combat
        // force-ESC — otherwise looting mid-fight would cost AP and show nothing.
        bool inCombat = conn.inCombat();
        if (inCombat) {
            conn.setCombatModalOpen(true);
        }
        inventoryOpenLooting(gDude, container);
        if (inCombat) {
            conn.setCombatModalOpen(false);
        }
        // Reap items the reconcile unlinked but deferred freeing while the modal could
        // still hold them (same lifetime safety as the 'I' inventory screen). A blob
        // buffered while the modal was open is drained by the main loop below.
        clientViewerFlushDeferredItemFrees();
    } else if (getTicksSince(gViewerPendingLootSince) >= kViewerLootApproachTimeoutMs) {
        if (getenv("F2_TRACE_EVENTS") != nullptr) {
            fprintf(stderr, "[loot-drop] net=%d reason=approach timed out (dude tile=%d"
                            " target tile=%d dist=%d — no grant arrived)\n",
                gViewerPendingLootNetId, gDude->tile, container->tile,
                objectGetDistanceBetween(gDude, container));
        }
        gViewerPendingLootNetId = 0;
    }
}

// Map a picked vanilla action-menu item to a wire verb for `target` and send it
// upstream (INTERACTION_UX_DESIGN.md §3.2/§5). The menu is built + run locally by
// the shared game_mouse helpers; the viewer never runs the local action — it sends
// the claim-gated verb and the authoritative result returns on the wire. Items that
// still need streaming we don't have (use-item-on inventory, talk dialog options)
// fall back or no-op with a note. CANCEL(0) and "menu not shown" (-1) do nothing.
// The party is dead: vanilla's death, on a viewer. Vanilla leaves the main loop,
// fades to white and shows DEATH.FRM with a narrated line before the main menu;
// here the world stays loaded, because the server's reload (sent right behind the
// wipe event) replaces it. The socket is not read while the screen is up — the
// server buffers — and once it ends we pump until the restored world has been
// rebuilt (bounded), then fade back in. The narration is picked locally, as
// single-player does, from the same tables the client already loads.
// The game is won: play vanilla's ending on this viewer.
//
// Everything the slide show needs is already here. It picks its slides by reading
// global variables against endgame.txt (gvar + value -> art + narration), and the
// server streams the whole gvar table on every baseline, so this client's globals
// are the server's. endgameEndingInit() loads the table itself on first use.
//
// The screen is blacked out the same way and for the same reason as the death
// screen: the ending windows are 640x480 and the world behind them would otherwise
// keep drawing around the edges under the ending's own palette.
//
// UNLIKE the wipe, no reload follows, so the world is still standing underneath
// when the credits end. That also means vanilla's closing "keep playing?" prompt
// must not be allowed to quit this client out from under a live session: the quit
// flag is saved across the sequence and restored, so answering either way returns
// to the game. Leaving the server is the player's own decision, not the ending's.
static void viewerPlayEndgame(ClientConnection& conn, int parts)
{
    debugPrint("client-viewer: endgame — playing the ending\n");

    bool isoWasEnabled = isoDisable();
    interfaceBarHide();
    if (gIsoWindow != -1) {
        unsigned char* isoBuffer = windowGetBuffer(gIsoWindow);
        if (isoBuffer != nullptr) {
            int isoWidth = windowGetWidth(gIsoWindow);
            bufferFill(isoBuffer, isoWidth, windowGetHeight(gIsoWindow), isoWidth, COLOR_BLACK);
            windowRefresh(gIsoWindow);
        }
    }

    GameQuitRequest quitBefore = _game_user_wants_to_quit;

    paletteFadeTo(gPaletteBlack);
    if ((parts & ENDGAME_PART_SLIDES) != 0) {
        endgamePlaySlideshow();
    }
    if ((parts & ENDGAME_PART_CREDITS) != 0) {
        endgamePlayMovie();
    }

    // endgamePlayMovie ends on endgameEndingHandleContinuePlaying, which sets the
    // terminal quit on "No". We are a client in a running world; honour neither
    // answer as a quit.
    if (_game_user_wants_to_quit != quitBefore) {
        debugPrint("client-viewer: endgame — ignoring the ending's quit request (%d -> %d)\n",
            quitBefore, _game_user_wants_to_quit);
        _game_user_wants_to_quit = quitBefore;
    }

    if (isoWasEnabled) {
        isoEnable();
    }
    interfaceBarShow();
    tileWindowRefresh();
    paletteFadeTo(_cmap);
    conn.clearFadeBlack();
    // Where the story goes on after this, the server waits until everybody has seen it.
    clientViewerMovieAck();
    debugPrint("client-viewer: endgame — done, world still standing\n");
}

static void viewerPlayPartyWipe(ClientConnection& conn)
{
    debugPrint("client-viewer: party wipe — playing the death screen\n");

    // ►► BLACK OUT EVERYTHING BUT THE DEATH WINDOW FIRST. Vanilla reaches showDeath
    // with the map unloaded and the interface gone; here the world stays loaded
    // (the server's reload replaces it), and DEATH.FRM is a 640x480 window in the
    // middle of a screen that may be far larger. Left alone, the map and the HUD
    // bar kept drawing around it under death.pal, which turned the rest of the
    // screen into coloured noise (owner screenshot, 2026-09-05). The tile engine is
    // stopped, the interface bar hidden, and the iso window filled black; the
    // reload's mapLoad and the tail below bring all three back.
    bool isoWasEnabled = isoDisable();
    interfaceBarHide();
    if (gIsoWindow != -1) {
        unsigned char* isoBuffer = windowGetBuffer(gIsoWindow);
        if (isoBuffer != nullptr) {
            int isoWidth = windowGetWidth(gIsoWindow);
            bufferFill(isoBuffer, isoWidth, windowGetHeight(gIsoWindow), isoWidth, COLOR_BLACK);
            windowRefresh(gIsoWindow);
        }
    }

    paletteFadeTo(gPaletteWhite);
    endgameSetupDeathEnding(ENDGAME_DEATH_ENDING_REASON_DEATH);
    showDeath(); // returns with the palette black and color.pal loaded

    // The server holds the reload until every player has been through this screen
    // (or a deadline passes), so the world is never replaced under an animation or
    // under the screen itself. Tell it we are done, then wait for the restored world.
    conn.sendLine("wipeack");

    int loadsBefore = conn.loadCount();
    unsigned int started = getTicks();
    bool alive = true;
    while (conn.loadCount() == loadsBefore && getTicksSince(started) < kViewerWipeReloadMaxMs) {
        if (!conn.pump()) {
            alive = false;
            break;
        }
        clientViewerPlayPendingMovie(); // the server holds the new world until it is seen
        if (conn.blobDeferred()) {
            conn.applyDeferredBlob();
        }
        inputGetInput(); // keeps the window serviced; no modal is up, so nothing acts on keys
        scheduler.finishUpdate();
    }
    debugPrint("client-viewer: party wipe — %s after %u ms\n",
        conn.loadCount() != loadsBefore ? "restored world received" : alive ? "no reload yet, fading in anyway" : "server gone",
        getTicksSince(started));
    if (isoWasEnabled) {
        isoEnable(); // idempotent after a mapLoad, which re-enables it itself
    }
    interfaceBarShow();
    tileWindowRefresh();
    paletteFadeTo(_cmap);
    conn.clearFadeBlack();
}

static void viewerSendActionMenuVerb(ClientConnection& conn, int menuItem, Object* target)
{
    char cmd[48];
    switch (menuItem) {
    case GAME_MOUSE_ACTION_MENU_ITEM_USE:
        // Vanilla USE forks on target type: scenery=use, item=pickup-or-loot, critter=loot.
        switch (objectTypeFromFid(target->fid)) {
        case OBJ_TYPE_SCENERY:
            snprintf(cmd, sizeof(cmd), "use %d", target->netId);
            conn.sendLine(cmd);
            break;
        case OBJ_TYPE_ITEM:
            // A container ITEM opens the loot screen (walk-then-open); any other item
            // is a ground pickup.
            if (itemGetType(target) == ITEM_TYPE_CONTAINER) {
                viewerArmPendingLoot(conn, target->netId);
            } else {
                snprintf(cmd, sizeof(cmd), "get %d", target->netId);
                conn.sendLine(cmd);
            }
            break;
        default:
            // Critter USE = loot a corpse (loot slice); a live critter is not lootable
            // this way (pickpocket/steal is a separate path). A dead PLAYER is revived
            // instead of looted.
            if (critterIsDead(target)) {
                if (playerActorIs(target)) {
                    snprintf(cmd, sizeof(cmd), "revive %d", target->netId);
                    conn.sendLine(cmd);
                } else {
                    viewerArmPendingLoot(conn, target->netId);
                }
            }
            break;
        }
        break;
    case GAME_MOUSE_ACTION_MENU_ITEM_LOOK:
        snprintf(cmd, sizeof(cmd), "look %d", target->netId);
        conn.sendLine(cmd);
        break;
    case GAME_MOUSE_ACTION_MENU_ITEM_ROTATE:
        conn.sendLine("rot");
        break;
    case GAME_MOUSE_ACTION_MENU_ITEM_PUSH:
        snprintf(cmd, sizeof(cmd), "push %d", target->netId);
        conn.sendLine(cmd);
        break;
    case GAME_MOUSE_ACTION_MENU_ITEM_USE_SKILL: {
        // Run the local skilldex modal (pure UI); map its choice to the wire verb.
        // SNEAK is a self-toggle (no target) — deferred; the seven targeted skills
        // route to `skill <netId> <skillId>`.
        int skill = -1;
        switch (skilldexOpen()) {
        case SKILLDEX_RC_LOCKPICK: skill = SKILL_LOCKPICK; break;
        case SKILLDEX_RC_STEAL: skill = SKILL_STEAL; break;
        case SKILLDEX_RC_TRAPS: skill = SKILL_TRAPS; break;
        case SKILLDEX_RC_FIRST_AID: skill = SKILL_FIRST_AID; break;
        case SKILLDEX_RC_DOCTOR: skill = SKILL_DOCTOR; break;
        case SKILLDEX_RC_SCIENCE: skill = SKILL_SCIENCE; break;
        case SKILLDEX_RC_REPAIR: skill = SKILL_REPAIR; break;
        default: break; // canceled / sneak / error
        }
        if (skill != -1) {
            snprintf(cmd, sizeof(cmd), "skill %d %d", target->netId, skill);
            conn.sendLine(cmd);
        }
        break;
    }
    case GAME_MOUSE_ACTION_MENU_ITEM_TALK:
        snprintf(cmd, sizeof(cmd), "talk %d", target->netId);
        conn.sendLine(cmd);
        break;
    case GAME_MOUSE_ACTION_MENU_ITEM_INVENTORY:
        // Use-an-inventory-item-ON the target (the vanilla backpack action). Open the
        // local use-item-on picker modal (pure UI over the dude's mirror); its picked-
        // item leaf sends `useitemon <netId> <pid>` and skips the local action
        // (inventory_ui.cc clientViewerActive gate). The service ticker keeps the wire
        // pumping inside the modal + force-closes on combat entry / rebaseline (kUseOn ∈
        // kViewerModalMask). Out-of-combat only (the server drops the verb in combat —
        // in-combat item-use needs the AP barrier, a later slice). Reap deferred frees
        // after; a rebaseline buffered while open drains next main-loop iteration.
        if (!conn.inCombat()) {
            inventoryOpenUseItemOn(target);
            clientViewerFlushDeferredItemFrees();
        }
        break;
    // CANCEL / not-shown: nothing.
    default:
        break;
    }
}

// The single-click (primary action) verb for `target` in ARROW mode — the verb the
// vanilla hover icon represents (game_mouse.cc primary-action switch). Same wire
// vocabulary as the menu; a subset chosen by target type.
static void viewerSendPrimaryVerb(ClientConnection& conn, Object* target)
{
    char cmd[48];
    // ►► THE DECIDING INPUTS, NOT THE OUTCOME. Every "I clicked it and nothing happened"
    // report ends here, and the branch below is chosen from four values the player
    // cannot see — and which can DISAGREE with each other, because the art type and the
    // proto type are independent (an ITEM-proto gravesite can wear scenery art) and
    // because a pid can change under a live object. Printing the outcome alone would
    // just restate the symptom; printing the inputs says which one lied.
    if (getenv("F2_TRACE_EVENTS") != nullptr) {
        fprintf(stderr, "[primary] net=%d pid=%d(type=%d) fid=0x%X(fidType=%d)"
                        " itemType=%d canUse=%d canUseOn=%d\n",
            target->netId, target->pid, objectTypeFromPid(target->pid), target->fid,
            objectTypeFromFid(target->fid),
            objectTypeFromPid(target->pid) == OBJ_TYPE_ITEM ? itemGetType(target) : -1,
            _obj_action_can_use(target) ? 1 : 0,
            _proto_action_can_use_on(ProtoId(target)) ? 1 : 0);
    }
    switch (objectTypeFromFid(target->fid)) {
    case OBJ_TYPE_ITEM:
        // Container → loot (walk-then-open); any other item → ground pickup.
        if (itemGetType(target) == ITEM_TYPE_CONTAINER) {
            viewerArmPendingLoot(conn, target->netId);
        } else {
            snprintf(cmd, sizeof(cmd), "get %d", target->netId);
            conn.sendLine(cmd);
        }
        break;
    case OBJ_TYPE_SCENERY:
        if (_obj_action_can_use(target)) {
            snprintf(cmd, sizeof(cmd), "use %d", target->netId);
        } else {
            snprintf(cmd, sizeof(cmd), "look %d", target->netId);
        }
        conn.sendLine(cmd);
        break;
    case OBJ_TYPE_CRITTER:
        if (target == gDude) {
            conn.sendLine("rot");
        } else if (critterIsDead(target)) {
            // Primary on a corpse is LOOT (loot slice) — unless the corpse is a
            // PLAYER, who is revived (free out of combat, 4 AP on your turn in one).
            if (playerActorIs(target)) {
                snprintf(cmd, sizeof(cmd), "revive %d", target->netId);
                conn.sendLine(cmd);
            } else {
                viewerArmPendingLoot(conn, target->netId);
            }
        } else if (conn.inCombat()) {
            // ►► IN A FIGHT THE PRIMARY ON A LIVE CRITTER IS LOOK (GitHub issue 31).
            // Vanilla's hover icon and its click agree (game_mouse.cc: talk outside a
            // fight, the binoculars in one, since nobody talks mid-fight). The icon here
            // is vanilla's own code and showed the binoculars; the click sent `talk`
            // regardless, so reading an enemy's condition took the hold-and-pick menu
            // and the plain click answered "You can't talk to anyone in combat".
            snprintf(cmd, sizeof(cmd), "look %d", target->netId);
            conn.sendLine(cmd);
        } else {
            // Primary on a live critter is TALK in vanilla.
            snprintf(cmd, sizeof(cmd), "talk %d", target->netId);
            conn.sendLine(cmd);
        }
        break;
    default: // WALL and the rest → examine.
        snprintf(cmd, sizeof(cmd), "look %d", target->netId);
        conn.sendLine(cmd);
        break;
    }
}

// Player-UI skill hotkeys (viewer): 'S' → skilldex, and number keys 2-8 → a skill
// directly, exactly like vanilla game_ui.cc. The chosen skill enters a LOCAL target-
// mode cursor (GAME_MOUSE_MODE_USE_*, pure UI); the click handler then resolves the
// object under the cursor and sends `skill <netId> <skillId>`. The server validates
// the id against the skilldex allow-list, walks the dude adjacent, and runs the REAL
// actionUseSkill (First Aid/Doctor heal + stream HP back, Lockpick opens the door,
// etc). SNEAK (key 1 / skilldex sneak) is a self-TOGGLE (dudeToggleState) with no
// target, so it rides its own `sneak` verb instead of the target-mode path.

// Number key → skill target mode (or -1). Mirrors game_ui.cc:349-404; SNEAK (key 1)
// is intentionally absent — it is a self-toggle with no target and goes out as the
// `sneak` verb at the key site, not through a target mode.
static GameMouseMode viewerSkillModeForKey(int keyCode)
{
    switch (keyCode) {
    case KEY_2: case KEY_AT: return GAME_MOUSE_MODE_USE_LOCKPICK;
    case KEY_3: case KEY_NUMBER_SIGN: return GAME_MOUSE_MODE_USE_STEAL;
    case KEY_4: case KEY_DOLLAR: return GAME_MOUSE_MODE_USE_TRAPS;
    case KEY_5: case KEY_PERCENT: return GAME_MOUSE_MODE_USE_FIRST_AID;
    case KEY_6: case KEY_CARET: return GAME_MOUSE_MODE_USE_DOCTOR;
    case KEY_7: case KEY_AMPERSAND: return GAME_MOUSE_MODE_USE_SCIENCE;
    case KEY_8: case KEY_ASTERISK: return GAME_MOUSE_MODE_USE_REPAIR;
    default: return GAME_MOUSE_MODE_INVALID;
    }
}

// Skilldex result code → skill target mode (or -1 for cancel/error/sneak). Mirrors
// game_ui.cc:274-304; SNEAK returns -1 and is handled at the call site (self-toggle,
// sent as the `sneak` verb).
static GameMouseMode viewerSkillModeForSkilldexRc(int rc)
{
    switch (rc) {
    case SKILLDEX_RC_LOCKPICK: return GAME_MOUSE_MODE_USE_LOCKPICK;
    // STEAL is live: the click sends `skill <netId> STEAL` like every other skill,
    // the server walks the thief over and answers SCRIPT_REQUEST_STEALING with a
    // real session (inventory_ui.cc stealSessionOpen) that rolls the skill and
    // streams the screen to the thief. It was parked for as long as that request
    // was a silent no-op.
    case SKILLDEX_RC_STEAL: return GAME_MOUSE_MODE_USE_STEAL;
    case SKILLDEX_RC_TRAPS: return GAME_MOUSE_MODE_USE_TRAPS;
    case SKILLDEX_RC_FIRST_AID: return GAME_MOUSE_MODE_USE_FIRST_AID;
    case SKILLDEX_RC_DOCTOR: return GAME_MOUSE_MODE_USE_DOCTOR;
    case SKILLDEX_RC_SCIENCE: return GAME_MOUSE_MODE_USE_SCIENCE;
    case SKILLDEX_RC_REPAIR: return GAME_MOUSE_MODE_USE_REPAIR;
    default: return GAME_MOUSE_MODE_INVALID; // SKILLDEX_RC_SNEAK (deferred), _ERROR, cancel
    }
}

// Skill target mode → skill id (or -1 if the mode is not a skilldex skill mode). The
// inverse of the two maps above; used at the click site to name the wire verb, and as
// the "is a skill target mode active?" predicate for the cancel / combat-snap guards.
static int viewerSkillForMode(int mode)
{
    switch (mode) {
    case GAME_MOUSE_MODE_USE_LOCKPICK: return SKILL_LOCKPICK;
    case GAME_MOUSE_MODE_USE_STEAL: return SKILL_STEAL;
    case GAME_MOUSE_MODE_USE_TRAPS: return SKILL_TRAPS;
    case GAME_MOUSE_MODE_USE_FIRST_AID: return SKILL_FIRST_AID;
    case GAME_MOUSE_MODE_USE_DOCTOR: return SKILL_DOCTOR;
    case GAME_MOUSE_MODE_USE_SCIENCE: return SKILL_SCIENCE;
    case GAME_MOUSE_MODE_USE_REPAIR: return SKILL_REPAIR;
    default: return -1;
    }
}

// Enter a local skill target-mode cursor (pure UI); the click handler fires the verb.
static void viewerEnterSkillMode(GameMouseMode mode)
{
    gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
    gameMouseSetMode(mode);
}

// STEP-4 live viewer loop (CLIENT_JOIN_DESIGN.md §E). Connect to a running
// f2_server, receive the join snapshot, and render the live wire stream as a
// read-only puppet: NO scripts, NO AI, NO time advance, NO local animation — the
// server is authoritative and the client only mirrors + draws.
//
// connectSpec is "host:port". The blob load path (client_net's decoder) reuses
// the same mapLoad-with-viewer-suppression sequence the S1/S2 round trip proved,
// so it inherits the puppet map load (no map-enter procs) verbatim.
// ►► ONLY A REAL QUIT ENDS THE VIEWER. `_game_user_wants_to_quit` carries two
// different meanings in this engine: 2 is "the human is leaving" (quit confirmed,
// death, endgame), while 1 is an IN-BAND CONTROL SIGNAL meaning "break out of the
// nested loop you are in" — set by mapSetTransition during combat, script opcodes,
// op_terminate_combat and friends. Vanilla gets away with the overload because the
// loop that raised the 1 also clears it (combat.cc:3294/3643) before anything else
// looks. The VIEWER has no such loop to consume it, so a stray 1 walked straight
// out of the frame loop and the process returned from main — indistinguishable from
// a crash, and with no core file to prove otherwise.
//
// The known source is fixed at its origin (object.cc: a wire viewer no longer
// discovers its own exit grids). This is the backstop for the rest of the class:
// consume the signal, say so loudly, and keep rendering. It cannot mask a genuine
// quit, which is always 2, and it cannot strand anyone — ESC still asks.
static bool viewerKeepRunning()
{
    if (_game_user_wants_to_quit == 1) {
        fprintf(stderr, "[viewer] consumed a stray in-band quit signal (=1); NOT exiting. "
                        "Something outside the viewer's own loops raised it — see object.cc's "
                        "exit-grid guard for the shape of this bug.\n");
        _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;
    }
    return _game_user_wants_to_quit == 0;
}

// Does switching the active hand to `newHand` play an animation? The server answers
// the switch with a put-away (a weapon is out) and/or a take-out (the new hand holds a
// weapon), and with nothing at all when neither applies (serverControlSwapHand's own
// test, mirrored). Read off our own mirror: the drawn weapon is the weapon-animation
// nibble of the dude's fid, the hands are the dude's item slots.
static bool viewerHandSwitchAnimates(int newHand)
{
    if (gDude == nullptr) {
        return true; // no mirror to ask: keep the old wait
    }
    Object* held = newHand == HAND_RIGHT ? critterGetItem2(gDude) : critterGetItem1(gDude);
    WeaponAnimation newCode = (held != nullptr && itemGetType(held) == ITEM_TYPE_WEAPON)
        ? weaponGetAnimationCode(held)
        : WeaponAnimation::None;
    WeaponAnimation oldCode = FrmId(gDude).weaponAnimation();
    return oldCode != WeaponAnimation::None || newCode != WeaponAnimation::None;
}

// The worldmap trip ended in a map load (the server said so with the end event).
// Vanilla loads the new map underneath the worldmap screen and only then takes the
// screen away; the viewer cannot, so it holds on black instead of revealing the map it
// just left for the second or two the load and the snapshot take. Live report: after a
// random encounter you were shown back at the encounter, the dead cycling their lines,
// until it threw you into the place you clicked. Same wait the party-wipe death screen
// uses. The decoder mutes the old world's sounds and floating text until the new one
// is applied (client_net.cc), and no presentation is drained here.
static void viewerHoldForNewWorld(ClientConnection& conn)
{
    bool isoWasEnabled = isoDisable();
    if (gIsoWindow != -1) {
        unsigned char* isoBuffer = windowGetBuffer(gIsoWindow);
        if (isoBuffer != nullptr) {
            int isoWidth = windowGetWidth(gIsoWindow);
            bufferFill(isoBuffer, isoWidth, windowGetHeight(gIsoWindow), isoWidth, COLOR_FIRST);
            windowRefresh(gIsoWindow);
        }
    }
    paletteFadeTo(gPaletteBlack);

    int loadsBefore = conn.loadCount();
    unsigned int started = getTicks();
    bool alive = true;
    while (conn.loadCount() == loadsBefore && getTicksSince(started) < kViewerMapChangeHoldMaxMs) {
        if (!conn.pump()) {
            alive = false;
            break;
        }
        clientViewerPlayPendingMovie(); // the server holds the new world until it is seen
        if (conn.blobDeferred()) {
            conn.applyDeferredBlob();
        }
        inputGetInput(); // keeps the window serviced; no modal is up, so nothing acts on keys
        scheduler.finishUpdate();
    }
    debugPrint("client-viewer: worldmap trip ends in a map load; held on black %u ms (%s)\n",
        getTicksSince(started),
        conn.loadCount() != loadsBefore ? "new world applied" : alive ? "no world yet, showing what we have" : "server gone");

    if (isoWasEnabled) {
        isoEnable(); // idempotent after a mapLoad, which re-enables it itself
    }
    tileWindowRefresh();
    paletteFadeTo(_cmap);
}

// Say in a box why the game is about to close. The window is a GUI program's, so what
// goes to stderr is seen by nobody. A client with no window (the checks) has nobody to
// press the button and is not stopped, unless F2_CLIENT_NOTICE asks for the box.
static void viewerTellPlayer(const char* title, const char* first, const char* second, const char* third)
{
    fprintf(stderr, "client-viewer: notice: %s | %s | %s | %s\n", title, first, second, third);
    debugPrint("client-viewer: notice: %s | %s | %s | %s\n", title, first, second, third);

    const char* driver = SDL_GetCurrentVideoDriver();
    if (driver != nullptr && (strcmp(driver, "dummy") == 0 || strcmp(driver, "offscreen") == 0)
        && getenv("F2_CLIENT_NOTICE") == nullptr) {
        return;
    }

    colorPaletteLoad("color.pal");
    paletteFadeTo(_cmap);
    mouseShowCursor();
    gameMouseSetCursor(MOUSE_CURSOR_ARROW);
    keyboardReset();
    inputEventQueueReset();
    const char* body[] = { first, second, third };
    showDialogBox(title, body, 3, 169, 116, _colorTable[32328], nullptr, _colorTable[32328], DialogBoxOptions::Large);
}

// The box for a game whose files are not the host's. The server is told first, so
// whoever runs it can see why the friend never arrived.
static void viewerTellOtherData(ClientConnection& conn)
{
    char line[96];
    snprintf(line, sizeof(line), "otherdata %s", coopDataName());
    conn.sendLine(line);

    std::string host = conn.serverDataName();
    if (host == coopDataName()) {
        char same[64];
        snprintf(same, sizeof(same), "Both are %.30s,", host.c_str());
        viewerTellPlayer("Your game files differ from the host's.", same,
            "but the version or options differ.", "Install exactly what the host has.");
    } else {
        char theirs[64];
        char ours[64];
        snprintf(theirs, sizeof(theirs), "Host: %.33s", host.c_str());
        snprintf(ours, sizeof(ours), "You: %.34s", coopDataName());
        viewerTellPlayer("Your game files differ from the host's.", theirs, ours,
            "Install what the host has, then join.");
    }
}

// While a login is held the world on screen belongs to the first player, HUD and all, so it
// is covered and the wait is said. Returns the cover, or -1 once there is nothing to say.
static void viewerDrawHeld(int win, bool fight)
{
    const char* lines[] = { fight ? "A fight is going on." : "Waiting to join.",
        fight ? "You will join when the fight is over." : "You will join in a moment." };
    windowFill(win, 0, 0, screenGetWidth(), screenGetHeight(), _colorTable[0]);
    fontSetCurrent(101);
    for (int line = 0; line < 2; line++) {
        windowDrawText(win, lines[line], 0, (screenGetWidth() - fontGetStringWidth(lines[line])) / 2,
            screenGetHeight() / 2 + line * (fontGetLineHeight() + 4), COLOR_GREEN | DRAW_TEXT_FLAG_NO_BG);
    }
    windowRefresh(win);
    fprintf(stderr, "client-viewer: held at the door, said so on screen: %s %s\n", lines[0], lines[1]);
}

// One line in the message window for a player who got in with other files.
static void viewerTellOtherFiles(ClientConnection& conn)
{
    char line[96];
    snprintf(line, sizeof(line), "otherfiles %s", coopDataName());
    conn.sendLine(line);

    char text[192];
    snprintf(text, sizeof(text), "Your game files are not exactly the host's (host: %.40s). If things look wrong, install the same files.",
        conn.serverDataName().c_str());
    fprintf(stderr, "client-viewer: told: %s\n", text);
    displayMonitorAddMessage(text);
}

static void viewerTellWhyItEnded(ClientConnection& conn)
{
    const bool fromMenu = getenv("F2_FROM_MENU") != nullptr;
    if (conn.otherData()) {
        viewerTellOtherData(conn);
    } else if (conn.loadFailed()) {
        viewerTellPlayer("The host's world did not load.", "Your game files may differ from the",
            "host's. Install the same game, mods", "and co-op release, then join again.");
    } else if (conn.otherRelease()) {
        char versions[64];
        std::string server = conn.serverRelease();
        snprintf(versions, sizeof(versions), "Server: %s. This game: %s.",
            server.empty() ? "older" : server.c_str(), kCoopRelease);
        viewerTellPlayer("The server runs another version.", versions,
            "Everyone needs the same release.", "Update, then join again.");
    } else if (conn.worldFull()) {
        viewerTellPlayer("The server would not let you in.", "This world already has 8 characters.",
            fromMenu ? "Join with one of their names," : "Join with one of their names (delete",
            fromMenu ? "or ask the host." : "join-settings.cmd) or ask the host.");
    } else if (conn.blobLoaded() && !conn.everBoundToSlot()) {
        // Sent the world and never given a character: the server refused the login.
        char who[64];
        const char* name = getenv("F2_PLAYER_NAME");
        snprintf(who, sizeof(who), "Is %.31s already playing?", name != nullptr ? name : "that name");
        viewerTellPlayer("The server would not let you in.", who,
            "Close that game, or use another name",
            fromMenu ? "under Join Game. Then retry." : "(delete join-settings.cmd). Then retry.");
    } else {
        viewerTellPlayer("Lost the connection to the server.", "It may have stopped, or the network",
            fromMenu ? "dropped. Use Join Game (or Play, if" : "dropped. Start join.cmd again",
            fromMenu ? "you are the host) to get back in." : "to get back in.");
    }
}

static int mainClientViewer(const char* connectSpec)
{
    // Parse host:port.
    char host[256];
    int port = 0;
    const char* colon = strrchr(connectSpec, ':');
    if (colon == nullptr || colon == connectSpec || (size_t)(colon - connectSpec) >= sizeof(host)) {
        debugPrint("client-viewer: F2_CLIENT_CONNECT must be host:port (got '%s')\n", connectSpec);
        return 1;
    }
    size_t hostLen = (size_t)(colon - connectSpec);
    memcpy(host, connectSpec, hostLen);
    host[hostLen] = '\0';
    port = atoi(colon + 1);
    if (port <= 0 || port > 65535) {
        debugPrint("client-viewer: bad port in '%s'\n", connectSpec);
        return 1;
    }

    // Does the server already know this name? Asked on a THROWAWAY connection, before
    // the viewer flag below goes up, so the world events a new session is streamed are
    // ignored and the only thing read is the answer tagged with our session. It decides
    // whether the creation screen opens at all: with F2_PLAYER_CREATE=ask it used to open
    // on every launch, and the server then discarded the roll for a returning name. No
    // answer within a few seconds (an older server, a bad link) means ask, as before.
    bool accountKnownOnServer = false;
    {
        const char* createEnvEarly = getenv("F2_PLAYER_CREATE");
        const char* nameEarly = getenv("F2_PLAYER_NAME");
        bool asking = createEnvEarly != nullptr && (strcmp(createEnvEarly, "ask") == 0 || strcmp(createEnvEarly, "ui") == 0);
        if (asking && nameEarly != nullptr && nameEarly[0] != '\0') {
            ClientConnection probe;
            if (probe.connect(host, port)) {
                probe.setQueryOnly(true);
                char query[128];
                snprintf(query, sizeof(query), "account %s", nameEarly);
                probe.sendLine(query);
                unsigned int askedAt = getTicks();
                int state = kAccountUnanswered;
                while (getTicks() - askedAt < 4000) {
                    if (!probe.pump()) {
                        break;
                    }
                    state = probe.accountState();
                    if (state != kAccountUnanswered) {
                        break;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                }
                // Said now, not after the friend has made a character for nothing.
                if (probe.otherData() || probe.otherRelease()) {
                    viewerTellWhyItEnded(probe);
                    probe.close();
                    return 1;
                }
                accountKnownOnServer = state == kAccountKnown;
                debugPrint("client-viewer: account '%s' is %s on this server; %s\n", nameEarly,
                    state == kAccountKnown ? "known" : state == kAccountNew ? "new" : "unanswered",
                    accountKnownOnServer ? "skipping the creation screen" : "opening the creation screen");
            } else {
                // The connection for playing would fail the same way, only after a
                // character was made for nothing.
                fprintf(stderr, "client-viewer: nobody answers at %s:%d\n", host, port);
                const bool fromMenu = getenv("F2_FROM_MENU") != nullptr;
                viewerTellPlayer("Could not reach the server.", "Is it running, and is the address",
                    fromMenu ? "right? Join Game asks for it." : "right? It is in join-settings.cmd.",
                    fromMenu ? "Then try again." : "Then start join.cmd again.");
                return 1;
            }
        }
    }

    // Viewer flag for the process lifetime — gates focus behavior (an unfocused
    // viewer keeps pumping + rendering; see clientViewerActive in client_net.h).
    // Set before ANY inputGetInput (the blob-wait loop below pumps too).
    clientViewerSetActive(true);

    // A valid dude must exist before the snapshot's mapLoad (it references gDude);
    // the blob's dude then replaces it (_obj_load_dude). Mirror the probe/new-game
    // setup so gDude is fully formed.
    char gcdPath[COMPAT_MAX_PATH];
    strcpy(gcdPath, "premade\\combat.gcd");
    if (_proto_dude_init(gcdPath) == -1) {
        debugPrint("client-viewer: dude init failed\n");
        return 1;
    }

    // F2_PLAYER_CREATE=ask: ROLL A CHARACTER before joining, using vanilla's own
    // creation editor (ACCOUNT_IDENTITY_DESIGN.md stage 2). Reusing
    // characterEditorShow(1) rather than building a second creation UI means the
    // player gets the real screen — stat picker, tag skills, traits, the lot.
    //
    // ►► RUNS BEFORE THE PRESENTATION SCAFFOLDING BELOW, and it must: that block's
    // full-screen window is WINDOW_MOVE_ON_TOP, so it stays above every window
    // opened after it — the editor draws underneath and the player gets a black
    // screen with working sound. What the editor DOES need is the setup vanilla's
    // character selector does before calling it (characterSelectorOpen): a shown
    // cursor and color.pal faded in. Without those it is a mouseless keyboard-only
    // screen. Both bugs were live-reported; do not "tidy" this back together.
    //
    // Pre-connection by design: the editor edits the LOCAL gDude and the join blob
    // overwrites that a moment later, so the local edits are only a vehicle for
    // reading the numbers back out. The server owns the character — we send the
    // spec and it builds the sheet.
    //
    // The `create` line is composed now and sent with the login below, once the
    // world is present.
    char createFromUi[192];
    createFromUi[0] = '\0';
    {
        const char* createEnv = getenv("F2_PLAYER_CREATE");
        if (!accountKnownOnServer && createEnv != nullptr && (strcmp(createEnv, "ask") == 0 || strcmp(createEnv, "ui") == 0)) {
            // Mirrors characterSelectorOpen's bracket exactly, so the editor sees
            // the environment it was written against.
            bool cursorWasHidden = cursorIsHidden();
            if (cursorWasHidden) {
                mouseShowCursor();
            }
            colorPaletteLoad("color.pal");
            paletteFadeTo(_cmap);

            // _ResetPlayer first, exactly as the character selector's "Create"
            // does — otherwise the editor opens on the premade rather than a
            // blank character.
            _ResetPlayer();

            int editorRc = characterEditorShow(1);

            paletteFadeTo(gPaletteBlack);
            if (cursorWasHidden) {
                mouseHideCursor();
            }

            if (editorRc == 0) {
                // SPECIAL is read as DISPLAYED (critterGetStat, trait modifiers
                // included) because that is precisely what the server's applier
                // expects: it sets traits first, and critterSetBaseStat subtracts
                // the trait modifier from the value it is handed. Displayed-in,
                // displayed-out — the round trip is exact.
                int special[7];
                for (int i = 0; i < 7; i++) {
                    special[i] = critterGetStat(gDude, static_cast<Stat>(STAT_STRENGTH + i));
                }

                Skill tagged[NUM_TAGGED_SKILLS];
                for (int i = 0; i < NUM_TAGGED_SKILLS; i++) {
                    tagged[i] = SKILL_INVALID;
                }
                skillsGetTagged(tagged, NUM_TAGGED_SKILLS);

                Trait trait1 = TRAIT_INVALID;
                Trait trait2 = TRAIT_INVALID;
                traitsGetSelected(&trait1, &trait2);

                // Sex and age ride at the end, after the traits (GitHub issue 14:
                // they were never sent, so every character arrived male and 25).
                // BASE values: the displayed age adds the years of game time passed.
                // An older server reads the first twelve numbers and ignores these.
                int gender = critterGetBaseStat(gDude, STAT_GENDER);
                int age = critterGetBaseStat(gDude, STAT_AGE);

                snprintf(createFromUi, sizeof(createFromUi),
                    "%d %d %d %d %d %d %d %d %d %d %d %d %d %d",
                    special[0], special[1], special[2], special[3],
                    special[4], special[5], special[6],
                    tagged[0], tagged[1], tagged[2], trait1, trait2,
                    gender, age);
                debugPrint("client-viewer: created character -> create %s\n", createFromUi);
            } else {
                // Cancelled: join as whatever the account already is (or a clone
                // of the host for a brand-new name). Never silently invent a
                // character the player backed out of.
                debugPrint("client-viewer: character creation cancelled\n");
                if (getenv("F2_FROM_MENU") != nullptr) {
                    return 0; // back to the menu, as Cancel does in the game for one player
                }
            }
        }
    }

    // Presentation scaffolding — the subset of _main_load_new that stands up the
    // iso window + palette WITHOUT loading a map (the blob provides the map).
    // ⚠ `win` is MOVE_ON_TOP: nothing that needs to be SEEN may open after it.
    gDude->flags &= ~OBJECT_FLAT;
    objectShow(gDude, nullptr);
    mouseHideCursor();

    int win = windowCreate(0, 0, screenGetWidth(), screenGetHeight(), _colorTable[0], WINDOW_MODAL | WINDOW_MOVE_ON_TOP);
    windowRefresh(win);

    colorPaletteLoad("color.pal");
    paletteFadeTo(_cmap);
    mapInit();
    gameMouseSetCursor(MOUSE_CURSOR_NONE);
    mouseShowCursor();

    ClientConnection conn;
    if (!conn.connect(host, port)) {
        debugPrint("client-viewer: connect to %s:%d failed\n", host, port);
        windowDestroy(win);
        viewerTellPlayer("Could not reach the server.", "Is it running, and is the address",
            "right? It is in join-settings.cmd.", "Then start join.cmd again.");
        main_unload_new();
        return 1;
    }
    debugPrint("client-viewer: connected to %s:%d — awaiting join snapshot...\n", host, port);

    // Block (while keeping the window alive) until the join snapshot has been
    // received and loaded — the world becomes present via the decoder's mapLoad.
    // A server that is on the world map (or in a scene) sends nothing until that is over.
    unsigned int waitStart = getTicks();
    bool waitTold = false;
    bool tradeTold = false;
    while (conn.blobLoaded() == false) {
        if (!tradeTold && conn.tradeWait()) {
            tradeTold = true;
            waitTold = true;
            const char* lines[] = { "Two players are trading.", "You will join when the trade is over." };
            windowFill(win, 0, 0, screenGetWidth(), screenGetHeight(), _colorTable[0]);
            fontSetCurrent(101);
            for (int line = 0; line < 2; line++) {
                windowDrawText(win, lines[line], 0, (screenGetWidth() - fontGetStringWidth(lines[line])) / 2,
                    screenGetHeight() / 2 + line * (fontGetLineHeight() + 4), COLOR_GREEN | DRAW_TEXT_FLAG_NO_BG);
            }
            windowRefresh(win);
            fprintf(stderr, "client-viewer: held at the door, said so on screen: %s %s\n", lines[0], lines[1]);
            const char* name = getenv("F2_PLAYER_NAME");
            if (name != nullptr && name[0] != '\0') {
                char waiting[96];
                snprintf(waiting, sizeof(waiting), "waiting %s", name);
                conn.sendLine(waiting);
            }
        }
        if (!waitTold && getTicksSince(waitStart) > 5000) {
            waitTold = true;
            const char* lines[] = { "Waiting for the server.", "If the party is travelling, talking or watching a movie, you will join after that." };
            fontSetCurrent(101);
            for (int line = 0; line < 2; line++) {
                windowDrawText(win, lines[line], 0, (screenGetWidth() - fontGetStringWidth(lines[line])) / 2,
                    screenGetHeight() / 2 + line * (fontGetLineHeight() + 4), COLOR_GREEN | DRAW_TEXT_FLAG_NO_BG);
            }
            windowRefresh(win);
            fprintf(stderr, "client-viewer: waiting for the server, said so on screen\n");
        }
        if (!conn.pump()) {
            debugPrint("client-viewer: stream error before snapshot\n");
            windowDestroy(win);
            viewerTellWhyItEnded(conn);
            conn.close();
            main_unload_new();
            return 1;
        }
        int keyCode = inputGetInput();
        if (keyCode == KEY_ESCAPE || _game_user_wants_to_quit != 0) {
            conn.close();
            windowDestroy(win);
            main_unload_new();
            return 0;
        }
        scheduler.finishUpdate();
    }

    debugPrint("client-viewer: snapshot loaded, entering viewer loop\n");

    // The blob's mapLoad drew the world under the loading backdrop; drop it and
    // fade in, matching _main_load_new's tail.
    windowDestroy(win);
    colorPaletteLoad("color.pal");
    paletteFadeTo(_cmap);

    // §E puppet levers. scriptsDisable() sets gScriptsEnabled = false, which neuters
    // _doBkProcesses — its AI / timed-event / queue work is all guarded on that flag,
    // so no sim advances even though the ticker stays registered. Then strip the local
    // animation tickers isoEnable re-added during the blob's mapLoad (they fight the
    // authoritative OBJECT_DELTA_FID/MOVE from the wire), and disable the gmouse
    // object-interaction handler worldEnable() turned on: the viewer never routes mouse
    // input through gameHandleKey, but don't let that be the ONLY thing between a viewer
    // and a sim mutation.
    scriptsDisable();
    tickersRemove(_object_animate);
    // The idle fidget stays: it is the viewer's own (the server has none) and touches only
    // critters that stand still. It used to be stripped here too, so everybody stood frozen
    // on each new map until the player opened and closed a screen (bugs/149).
    // STEP 6 (controllable client): ENABLE the mouse in a pinned MOVE mode rather
    // than disabling it. The gameMouseRefresh ticker (registered by mapInit) then
    // renders the hex + bouncing cursor, which mutate ONLY the OBJECT_NO_SAVE cursor
    // objects the netId walk skips — presentation-safe. We never call
    // _gmouse_handle_event, so a click never drives _dude_move/_dude_run on the
    // mirror; the frame loop below captures the click and sends it UPSTREAM as an
    // intent. Edge scrolling stays on (_gmouse_enable turns it on) so the camera
    // follows the dude. Mode is pinned MOVE: it can only change via 'M'/right-click,
    // neither of which the viewer routes into the sim.
    _gmouse_enable();
    gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
    gameMouseObjectsShow();
    // Belt and braces for the "no cursor until I rejoin" report: the visible
    // cursor depends on state that worldEnable() may or may not have re-armed
    // during the blob load. Re-assert it here so this step never depends on it.
    mouseShowCursor();
    gameMouseSetCursor(MOUSE_CURSOR_NONE);

    // Presentation layer (client_present): glide critters between tiles on stepped
    // MOVE hops, replay the vanilla attack/hit/death choreography from
    // EVENT_ATTACK_RESULT, and slide doors open/closed from EVENT_DOOR_STATE — so the
    // viewer paces the pixels instead of snapping. Viewer-only — the flag defaults off,
    // so the headless joining client's decode path is untouched.
    presSetEnabled(true);

    // F2_VIEWER_SHOT_EVERY=N: dump a screenshot (scrNNNNN.bmp in the game dir, via
    // the normal screenshot machinery — correct palette) every N rendered frames.
    // A capture hook for verifying the live render off-line; unset = no dumps.
    const char* shotEveryValue = getenv("F2_VIEWER_SHOT_EVERY");
    int shotEvery = shotEveryValue != nullptr ? atoi(shotEveryValue) : 0;
    int frameNo = 0;

    // Register this connection as the viewer's upstream so shared combat code can
    // forward verbs through it: the crosshair click runs the real _combat_attack_this,
    // whose commit fork (combat.cc §3.b) calls clientViewerCommitAttack → `cattack`.
    clientViewerSetConnection(&conn);
    combatSetViewerAttackHook(clientViewerCommitAttack);
    // Keep the wire pumping inside modal screens (inventory/skilldex/char/pipboy) and
    // force-close them on combat entry / rebaseline — those loops don't call conn.pump().
    clientViewerInstallServiceTicker();

    // Claim authoritative control of the actor once, now that the world is present.
    // The server binds the claim to this connection for its lifetime (a rebaseline
    // does not drop it), so this is sent exactly once.
    //
    // F2_PLAYER_NAME set → bind by ACCOUNT NAME via `login <name> [token]`
    // (ACCOUNT_IDENTITY_DESIGN.md): the server maps the name to a slot, so the
    // same human returns to the same character across reconnects. Unset → the
    // legacy bare `claim` (host/dev affordance, slot-0-preferred) — this keeps the
    // headless/golden path byte-identical since no name is ever sent there.
    // Tell the server which OS this client runs on, so the join greeting can show
    // "X joined the game (Linux/Windows/...)". Compile-time; sent before login (and
    // before bare claim) so it is stored by the time the greeting is composed. Extra
    // control line only — it never changes any server-emitted wire bytes the goldens
    // compare.
#if defined(_WIN32)
    conn.sendLine("platform Windows");
#elif defined(__APPLE__)
    conn.sendLine("platform macOS");
#elif defined(__linux__)
    conn.sendLine("platform Linux");
#else
    conn.sendLine("platform Unknown");
#endif

    const char* playerName = getenv("F2_PLAYER_NAME");
    if (playerName != nullptr && playerName[0] != '\0') {
        // F2_PLAYER_CREATE="S P E C I A L [tag tag tag] [trait trait]": state the
        // character to BE, for a name the server has never seen. Sent BEFORE the
        // login that commits it, and ignored by the server for an existing account
        // (you do not re-roll by reconnecting).
        //
        // This is the headless/CLI way to express creation intent; a creation
        // SCREEN would fill in the same spec and send the same line. Unset = join
        // as a copy of the host, which is the unchanged default.
        // Either the spec the creation editor produced above (F2_PLAYER_CREATE=ask)
        // or a literal spec passed straight in the env (headless / scripted).
        const char* createSpec = createFromUi[0] != '\0' ? createFromUi : getenv("F2_PLAYER_CREATE");
        if (createSpec != nullptr && createSpec[0] != '\0'
            && strcmp(createSpec, "ask") != 0 && strcmp(createSpec, "ui") != 0) {
            char createLine[224];
            snprintf(createLine, sizeof(createLine), "create %s", createSpec);
            conn.sendLine(createLine);
        }

        const char* playerToken = getenv("F2_PLAYER_TOKEN");
        char loginLine[128];
        if (playerToken != nullptr && playerToken[0] != '\0') {
            snprintf(loginLine, sizeof(loginLine), "login %s %s", playerName, playerToken);
        } else {
            snprintf(loginLine, sizeof(loginLine), "login %s", playerName);
        }
        conn.sendLine(loginLine);
    } else {
        conn.sendLine("claim");
    }

    // Name the window WHO and WHERE, so a co-op player running several clients on one
    // machine can tell them apart at a glance: "FALLOUT II - [name] - server host:port".
    // playerName is the account we just logged in as; without it (the bare `claim`
    // path) the title still carries the server, so windows stay distinct. This retitle
    // only happens on the live-viewer path — the headless/golden client never reaches
    // here, and the offline game keeps the plain "FALLOUT II" set at gameInit.
    {
        char titleBuf[320];
        if (playerName != nullptr && playerName[0] != '\0') {
            snprintf(titleBuf, sizeof(titleBuf), "FALLOUT II - [%s] - server %s:%d", playerName, host, port);
        } else {
            snprintf(titleBuf, sizeof(titleBuf), "FALLOUT II - server %s:%d", host, port);
        }
        programWindowSetTitle(titleBuf);
    }

    _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;
    int puppetLoadCount = conn.loadCount();

    // ►► TELL THE SERVER WHICH HAND THIS BAR STARTS ON. The active hand is kept per
    // seat on the server (the `hand` verb) and the interface bar keeps its own copy,
    // and nothing lined the two up at join: a relaunched client comes up on the bar's
    // default while the server still remembers the hand from the last session, so
    // the sprite showed the weapon of one slot while the bar pointed at the other
    // until the player toggled twice. One line at entry makes the server follow
    // the bar the player is looking at.
    {
        char handCmd[16];
        snprintf(handCmd, sizeof(handCmd), "hand %d", interfaceGetCurrentHand());
        conn.sendLine(handCmd);
    }

    // A login the server holds: see viewerDrawHeld. Only on the way in, never once we stood
    // in the world.
    bool gotIn = playerName == nullptr || playerName[0] == '\0';
    int heldWin = -1;
    bool heldFight = false;
    unsigned int heldSince = getTicks();

    // Combat presentation gate (COMBAT_CLIENT_DESIGN.md §3.c). While the viewer owes
    // combat animation — it is not our turn, an attack replay is playing/queued, or
    // we just committed an action the server hasn't answered yet — vanilla shows the
    // animated pocket-watch cursor and eats input. `actionPending` is the local
    // send-prediction that blocks AP-spam in the network round-trip gap: set when we
    // send a combat verb, cleared once the world confirms it (presentation busy /
    // turn changed) or a short timeout elapses.
    bool combatBusy = false;
    bool watchCursorShown = false;
    bool actionPending = false;
    unsigned int actionPendingSince = 0;
    // A weapon-slot left-click issued out of combat: cstart sent, switch to the crosshair
    // (target) cursor once combat actually opens (the per-frame guard force-resets
    // CROSSHAIR→MOVE until then). Mirrors vanilla left-click-weapon = enter combat + arm.
    bool pendingEnterCrosshair = false;
    const unsigned int kActionPendingTimeoutMs = 1200;
    // OUT-OF-COMBAT input block (feature A — the out-of-combat twin of combatBusy). While
    // set, world clicks and the 'B' hand-swap are eaten and the watch cursor shows, just
    // like vanilla blocks the game loop for a weapon holster/ready. It is driven by a
    // pending hand switch (RTT latch) OR the local replay of our own draw animation.
    bool oocBusy = false;
    bool handSwitchPending = false;
    unsigned int handSwitchSince = 0;
    // Whether the pending switch plays a put-away or take-out at all. Only one that
    // does blocks input: an empty hand to an empty hand has nothing to wait for.
    bool handSwitchAnimates = true;
    // Whether the last frame was in combat: the chat box is closed when a fight
    // STARTS, not for as long as it lasts (see the chat block in the loop).
    bool sayWasInCombat = false;

    bool lostServer = false;
    bool toldOtherFiles = false;
    while (viewerKeepRunning()) {

        // ►► RECONCILE DIALOG WINDOWS TO THE LATCHED WIRE STATE (viewer-modal I2/I6).
        // The wire decoder only latches "conversation live / node payload / trade
        // open"; this single owner builds and tears down the dialog session + node
        // subwindows to match, and then applies any pending node content. Runs before
        // the barter-enter check below so node subwindows are already down (or up)
        // when the trade window opens/closes, replacing the old order-of-arrival
        // guesswork that made the barter<->dialog transition flicker and orphan windows.
        clientModalWindowsSync();
        clientDialogRenderPendingNode();
        // A player-to-player trade has no conversation to build the dialog session
        // the trade screen draws over; this builds it once when a trade opens for us.
        clientTradeSyncWindows();

        // Barter streaming: the decoder opened a trade session (mirrors built from
        // EVENT_BARTER_STATE). Put the vanilla trade window up over the dialog
        // window and hold it until the server ends the trade. Entered here, beside
        // the worldmap, because both are server-driven modals that must run from
        // the main loop rather than from inside the decoder — applying wire events
        // from within a blocking modal is how the world gets freed under an open
        // screen. Driver and spectators alike; the window is read-only for now.
        if (clientBarterActive() && (GameMode::getCurrentGameMode() & GameMode::kBarter) == 0) {
            inventoryOpenTradeViewer(clientBarterMerchant(),
                clientBarterPlayerTable(), clientBarterMerchantTable());
        }
        clientTradeAbortIfUnopened(); // a refused open leaves the trade instead of retrying
        // Tear down a trade the server ENDED. onBarterEnd only latches the end (it
        // is decoded from inside the trade loop, where freeing the mirrors would
        // dangle the drag gesture / quantity dial); the trade loop above has since
        // broken and returned, so this is the safe point to actually free them.
        clientBarterFinalize();
        clientTradeFinalize(); // tears the trade's session windows down, prints its closing line

        // Steal streaming: the server opened a steal session for this player (nobody else
        // gets the screen), and it comes down on EVENT_STEAL_END.
        // Entered here for the barter reason: a blocking modal must not be entered
        // from inside the wire decoder that would then run under it.
        if (clientStealActive() && (GameMode::getCurrentGameMode() & GameMode::kLoot) == 0) {
            inventoryOpenStealingViewer(clientStealThief(), clientStealTarget());
        }
        // The screen's loop broke on the latched end; this is the safe point to
        // clear the session state it was reading (client_barter's rule).
        clientStealFinalize();

        // Worldmap streaming: the wire decoder sets gPendingWorldmapEnter when the
        // server enters the worldmap travel driver. Enter the worldmap modal loop
        // (blocking, with viewerServiceTicker wire pump via kViewerModalMask) before
        // consuming input for this frame.
        if (gPendingWorldmapEnter) {
            gPendingWorldmapEnter = false;
            gWorldmapStreaming = true;
            wmWorldMap();
            gWorldmapStreaming = false;

            // wmInterfaceInit black-fills gIsoWindow and disables the tile engine;
            // wmInterfaceExit only re-ENABLES it — it never repaints. Vanilla gets
            // away with that because the worldmap can only be left by entering a
            // location, so mapLoadById always follows and redraws. Our streaming
            // exit has paths that change NO map (the player escaped, or the server
            // driver bailed with map == -1), and then nothing ever redraws the
            // world: the viewer sits on a black window over a perfectly good map.
            // Repaint here — but not when a rebaseline is queued, since that path
            // reloads the map and repaints on its own a few lines below. When the trip
            // ends in a map load, hold on black for it instead (bugs/021).
            if (conn.takeWorldmapHoldForLoad()) {
                viewerHoldForNewWorld(conn);
            } else if (!conn.blobDeferred()) {
                tileWindowRefresh();
            }
        }

        // Loot open-on-approach: if a `loot` verb walked the dude to a container/corpse,
        // open the loot modal now that it has arrived (blocking; the ticker pumps the
        // wire inside). Checked before input so it opens the same frame the dude lands.
        viewerPollPendingLoot(conn);

        // Pump input so the window stays responsive and ESC quits. No gameplay keys
        // or clicks are dispatched (gameHandleKey is deliberately NOT called), so the
        // viewer can never mutate the sim; the standard mouse pump still runs harmlessly.
        int keyCode = inputGetInput();

        if (!gotIn) {
            if (conn.bodyPlaced()) {
                gotIn = true;
                if (heldWin != -1) {
                    windowDestroy(heldWin);
                    heldWin = -1;
                    tileWindowRefresh();
                }
            } else if (getTicksSince(heldSince) > 2000) {
                if (heldWin == -1) {
                    heldWin = windowCreate(0, 0, screenGetWidth(), screenGetHeight(), _colorTable[0], WINDOW_NONE);
                    heldFight = conn.inCombat();
                    viewerDrawHeld(heldWin, heldFight);
                } else if (heldFight != conn.inCombat()) {
                    heldFight = conn.inCombat();
                    viewerDrawHeld(heldWin, heldFight);
                }
                if (keyCode != KEY_ESCAPE) {
                    keyCode = -1; // the server takes nothing from us yet; Esc still leaves
                }
            }
        }

        // LALT toggles the highlight-lootables overlay. Safe in the viewer: it only
        // sets client-side outlines (rendering), never touches the sim.
        lootHighlightUpdate();

        // ─── Player chat (SAY) ───────────────────────────────────────────────────
        // Non-blocking overlay, so it lives here in the frame loop rather than in a
        // modal of its own (viewer-modal design of record: a new screen copies
        // DIALOG's flag+dispatch shape, never barter's blocking loop). Order matters:
        //
        // 1. THE START OF A FIGHT LEAVES IT OPEN. A player typing at that moment keeps the
        //    draft and ends it with Enter or Esc, as in a box opened during the fight
        //    (bugs/034). Closing it sent the rest of the word to the game as hotkeys and
        //    their Enter asked to end the fight. Only a box left empty for a few seconds
        //    closes. Keyboard keys reach the box before any screen (client_say.cc).
        // 2. While it IS open it gets first refusal on every key, so typing cannot
        //    leak into the gameplay dispatch below ("a" toggling combat mid-sentence).
        // 3. RETURN opens it, but only OUT of combat: in combat RETURN already means "attempt to end combat", and that
        //    binding is load-bearing (it is also what the interface-bar button posts).
        //    'T' opens it anywhere.
        {
            bool inCombatNow = conn.inCombat();
            if (inCombatNow && !sayWasInCombat) {
                clientSayFightStarted();
            }
            sayWasInCombat = inCombatNow;
        }
        // Death prompt: the server refuses every action from a dead actor, but the
        // viewer never said so or offered a way out. Latch on the transition only.
        {
            static bool wasDead = false;
            bool dead = gDude != nullptr && critterIsDead(gDude);
            if (dead && !wasDead) {
                // A COPY, never the literal: the message log word-wraps long lines by
                // writing a NUL into the string it is handed, and a literal lives in
                // read-only memory (that write was a crash the first time a player died).
                char deadLine[128];
                snprintf(deadLine, sizeof(deadLine), "%s", "You are dead. A teammate can revive you (Use on your body, or a healing item).");
                displayMonitorAddMessage(deadLine);
            }
            wasDead = dead;
        }
        bool sayConsumedKey = false;
        if (clientSayActive() && keyCode != KEY_ESCAPE) {
            sayConsumedKey = clientSayHandleKey(keyCode);
        } else if (keyCode == KEY_RETURN && !conn.inCombat() && !clientDialogActive()) {
            clientSayOpen();
            sayConsumedKey = true;
        } else if ((keyCode == KEY_LOWERCASE_T || keyCode == KEY_UPPERCASE_T) && !clientDialogActive()) {
            // 'T' opens chat in AND out of combat. Enter cannot in combat: there it
            // is vanilla's end-combat key (the in-combat block below), so players had
            // no way to talk mid-fight.
            clientSayOpen();
            sayConsumedKey = true;
        } else if (clientDialogActive()
            && (clientDialogWatching() ? keyCode == KEY_RETURN || keyCode == KEY_LOWERCASE_T || keyCode == KEY_UPPERCASE_T
                                       : keyCode == KEY_RETURN && !clientBarterActive())) {
            // Under a conversation too: those who watch have no other use for the keys, and
            // for the one who talks 'T' is the way back from a trade.
            clientSayOpen();
            sayConsumedKey = true;
        }
        if (sayConsumedKey) {
            keyCode = -1; // swallow it: nothing below may act on a typed character
        }
        clientSayRender();

        if (clientDialogActive()) {
            clientDialogHandleKey(keyCode);
        } else if (keyCode == KEY_ESCAPE) {
            // ►► ESC ASKS; IT DOES NOT QUIT. This used to `break` straight out of the
            // frame loop, so one keypress ended the session with no confirmation and no
            // way back — and it read as a CRASH, because a clean exit and a segfault look
            // identical from the outside (no core dump was the tell).
            //
            // What makes a bare `break` untenable is that ESC is also the "get me out of
            // this screen" key, and on a STREAMED modal the screen does not close on the
            // keypress: the viewer sends its intent (worldmap_ui.cc -> `wmesc`) and waits
            // for the server to end the session. So the natural thing a player does —
            // press ESC until something happens — sends the intent, the modal closes when
            // the server answers, and the NEXT buffered ESC lands here and kills the
            // client. Every server-driven modal has that hazard.
            //
            // Vanilla never quits on a bare ESC either: game_ui.cc routes KEY_ESCAPE to
            // showOptions(), whose Exit goes through this same confirmation. We ask
            // directly instead of opening Options, because a viewer must not offer local
            // Save/Load — the server owns the state. Confirming sets
            // _game_user_wants_to_quit, which the loop condition picks up next iteration.
            showQuitConfirmationDialog();
        } else if (keyCode == KEY_LOWERCASE_O || keyCode == KEY_UPPERCASE_O) {
            // The HUD Options button posts O. Save/Load belong to the dedicated
            // server, so do not expose vanilla's outer Options menu; open its
            // Preferences page directly instead. This keeps client-local controls
            // such as autorun, sound, brightness, text speed, and mouse sensitivity.
            // kPreferences is in kViewerModalMask, so the wire continues pumping
            // inside this blocking vanilla dialog and combat/map changes can close it.
            clientViewerTakeForcedScreenClose(); // clear a stale mark from another screen
            unsigned int optionsOpenedAt = getTicks();
            doPreferences(false);
            debugPrint("options: closed after %u ms by %s\n", getTicksSince(optionsOpenedAt),
                clientViewerTakeForcedScreenClose() ? "the game" : "the player");
        } else if (keyCode == KEY_F6 || keyCode == KEY_F7) {
            // Vanilla's quicksave / quickload keys (game_ui.cc), as wire verbs: the
            // server owns the world, so it writes the quick slot and reloads it for
            // everyone; the answer comes back as a system line, or a refusal to this
            // player. Same reach as vanilla: the main loop only, in and out of
            // combat, never from inside a screen — close the screen, then press.
            soundPlayFile("ib1p1xx1");
            conn.sendLine(keyCode == KEY_F6 ? "quicksave" : "quickload");
        }

        if (!clientDialogActive()) {

        // Vanilla combat input, driven from the viewer frame loop (COMBAT_CLIENT_DESIGN.md
        // §3.a/§3.b). No bespoke keys/widgets: the end-turn / end-combat interface-bar
        // buttons post keycodes 32 (SPACE) / 13 (RETURN) into the SAME input queue as the
        // vanilla keyboard keys, so handling the keycodes covers the buttons AND the keys
        // for free. Verbs are claim-gated upstream and drained by the resumable barrier on
        // the dude's turn. Gated on !combatBusy so you cannot queue another action while an
        // animation plays or before the last is answered — vanilla blocks input for the
        // whole attack (this also stops spamming AP away in a blink, §3.c).
        if (conn.inCombat()) {
            // END intents are the escape hatch out of a wedged client: a stale `_myTurn`
            // or a replay that never finishes is exactly when SPACE is needed most, and
            // the server accepts it only from the actual current actor.
            //
            // ►► BUT NOT WHILE THE OTHER SIDE'S TURNS ARE STILL PLAYING (GitHub issue 30).
            // The server resolves the whole enemy side in one beat and is already waiting
            // on this player while their attacks are still being shown here. A SPACE
            // pressed during that show ("come on, hurry up") reached a server whose
            // current actor WAS this player, and ended a turn they had not seen begin.
            // So the end intents wait for the presentation like every other key, which
            // is also vanilla (no input while animations play). The hatch stays: after
            // eight seconds without any presentation progress the busy watchdog below
            // clears combatBusy, and then SPACE goes out whatever the mirror believes.
            if (combatBusy) {
                if (keyCode == KEY_SPACE || keyCode == KEY_RETURN) {
                    debugPrint("client-viewer: %s held back, the turn in front of it is still being shown\n",
                        keyCode == KEY_SPACE ? "end turn" : "end combat");
                }
            } else if (keyCode == KEY_SPACE) {
                conn.sendLine("cendturn"); // 32: end-turn button / SPACE
                actionPending = true;
                actionPendingSince = getTicks();
            } else if (keyCode == KEY_RETURN) {
                // 13: end-combat button / RETURN — vanilla "attempt to end combat"
                // (the server refuses with a console message if hostiles remain).
                conn.sendLine("cendcombat");
                actionPending = true;
                actionPendingSince = getTicks();
            }
        } else if (keyCode == KEY_LOWERCASE_A || keyCode == KEY_UPPERCASE_A) {
            // Out of combat, vanilla 'A' toggles combat (game_ui.cc → _combat(nullptr)).
            // The wire equivalent is cstart; the server enters combat on its idle tick.
            conn.sendLine("cstart");
        }

        // These vanilla shortcuts affect only this viewer. Never forward arbitrary
        // keys to gameHandleKey: its other branches can run the local simulation.
        switch (keyCode) {
        case KEY_LOWERCASE_M:
        case KEY_UPPERCASE_M:
        case KEY_HOME:
        case KEY_SLASH:
        case KEY_QUESTION:
        case KEY_F1:
        case KEY_MINUS:
        case KEY_UNDERSCORE:
        case KEY_EQUAL:
        case KEY_PLUS:
            gameHandleKey(keyCode, conn.inCombat());
            clientViewerFlushDeferredItemFrees();
            if ((keyCode == KEY_LOWERCASE_M || keyCode == KEY_UPPERCASE_M) && conn.inCombat()) {
                // The cursor mode decides which critters are outlined in a fight, so
                // they are worked out again, as after the right-click that cycles it.
                conn.recomputeCombatOutlines();
            }
            break;
        case KEY_COMMA:
        case KEY_LESS:
        case KEY_DOT:
        case KEY_GREATER:
            if (gDude != nullptr && !critterIsDead(gDude)
                && !(conn.inCombat() ? combatBusy : oocBusy)
                && (!conn.inCombat() || conn.myTurn())) {
                conn.sendLine(keyCode == KEY_COMMA || keyCode == KEY_LESS
                    ? "rot -1" : "rot 1");
            }
            break;
        case KEY_LOWERCASE_R:
        case KEY_UPPERCASE_R:
            if (gDude != nullptr && !critterIsDead(gDude)
                && !(conn.inCombat() ? combatBusy : oocBusy)
                && (!conn.inCombat() || conn.myTurn())) {
                Object* weapon = nullptr;
                if (interfaceGetActiveItem(&weapon) != -1 && weapon != nullptr
                    && itemGetType(weapon) == ITEM_TYPE_WEAPON) {
                    char cmd[32];
                    snprintf(cmd, sizeof(cmd), "reload %d", interfaceGetCurrentHand());
                    conn.sendLine(cmd);
                }
            }
            break;
        }

        // Weapon interface-bar controls, in OR out of combat (vanilla lets you set these
        // anytime): 'N' / right-click the weapon slot cycles the active hand's attack
        // mode (primary→aimed→secondary→burst; e.g. punch↔kick is the two empty hands),
        // 'B' swaps the active hand. Both mutate ONLY local interface state
        // (gInterfaceCurrentHand / .action) — the same state the local _combat_attack_this
        // reads and forwards in `cattack` (hitMode + aimed hitLocation, which the server
        // validates and applies), so nothing races the sim and no desync is possible.
        // Non-animated swap: the animated put-away/take-out mutates gDude->fid, which would
        // fight the server-authoritative fid stream (§3). A swap can drop crosshair→move
        // mode (interface.cc:1195), and cycling changes what a highlighted target means, so
        // recompute outlines after either while in combat (#8).
        if (keyCode == KEY_LOWERCASE_N || keyCode == KEY_UPPERCASE_N) {
            interfaceCycleItemAction();
            if (conn.inCombat()) {
                conn.recomputeCombatOutlines();
            }
        } else if (keyCode == KEY_LOWERCASE_B || keyCode == KEY_UPPERCASE_B) {
            // 'B' swaps the active weapon hand. Feature A: this now drives the authoritative
            // server switch (put-away/take-out streamed back as a recorded sequence), no
            // longer a local-only cosmetic flip. Flip gInterfaceCurrentHand IMMEDIATELY for
            // responsiveness (the local _combat_attack_this reads it for the hitMode it
            // forwards), send `hand <n>`, and lock input until the server answers. On a
            // refusal (server busy) the flip is reverted below. In combat the existing
            // combatBusy gate applies + the server queues it for our turn; out of combat the
            // new oocBusy gate applies. Blocked while already busy (no spamming the swap).
            bool busy = conn.inCombat() ? combatBusy : oocBusy;
            if (!busy) {
                interfaceBarSwapHands(false);
                int newHand = interfaceGetCurrentHand();
                char cmd[16];
                snprintf(cmd, sizeof(cmd), "hand %d", newHand);
                conn.sendLine(cmd);
                // ►► NOTHING TO WAIT FOR WHEN NEITHER HAND HOLDS A WEAPON. The wait below
                // is released by the switch's put-away/take-out replay, and the server
                // records one only when there is something to put away or take out
                // (serverControlSwapHand, the same test as here). Punch to kick has
                // neither, so the wait sat out its whole timeout with the watch cursor
                // up and nothing moving (GitHub issue 7).
                handSwitchAnimates = viewerHandSwitchAnimates(newHand);
                if (conn.inCombat()) {
                    if (handSwitchAnimates) {
                        actionPending = true;
                        actionPendingSince = getTicks();
                    }
                    conn.recomputeCombatOutlines();
                } else {
                    // The latch still runs without an animation, so a refusal can put
                    // the hand back; it just does not block input (oocBusy).
                    handSwitchPending = true;
                    handSwitchSince = getTicks();
                    clientViewerTakeRefusal(); // clear any stale refusal edge before we wait
                }
            }
        } else if (keyCode == KEY_LOWERCASE_G || keyCode == KEY_UPPERCASE_G) {
            // Co-op ground-item convenience: ask the authoritative server to pick one
            // eligible loose item from the tile OUR actor currently occupies. The client
            // deliberately sends no tile or netId — either can be stale while a streamed
            // walk is still catching up visually, and the feature exists specifically to
            // avoid having to pixel-pick an obscured object. One item per press preserves
            // the normal pickup gesture/AP/carry-cap semantics; repeated G clears a pile.
            bool busy = conn.inCombat() ? combatBusy : oocBusy;
            if (!busy && (!conn.inCombat() || conn.myTurn())) {
                conn.sendLine("gethere");
                if (conn.inCombat()) {
                    actionPending = true;
                    actionPendingSince = getTicks();
                }
            }
        } else if (keyCode == -20) {
            // Left-click the weapon/attack slot (interface.cc:505). Vanilla
            // (_intface_use_item) branches on the slot's CYCLED action: RELOAD reloads
            // (out of combat WITHOUT entering combat, interface.cc:1322), any attack
            // action arms the crosshair + enters combat. Match that split here rather
            // than always doing the attack path (which was forcing a combat-enter on a
            // reload, and never reloading — owner-reported).
            InterfaceItemAction leftAction = INTERFACE_ITEM_ACTION_DEFAULT;
            InterfaceItemAction rightAction = INTERFACE_ITEM_ACTION_DEFAULT;
            interfaceGetItemActions(&leftAction, &rightAction);
            int curHand = interfaceGetCurrentHand();
            int action = curHand == HAND_LEFT ? leftAction : rightAction;
            // ►► WHAT IS IN THE HAND DECIDES, AND IT IS NOT ALWAYS A WEAPON. Vanilla's
            // _intface_use_item (interface.cc) branches on isWeapon FIRST and has three
            // arms, of which this handler had implemented one: a weapon attacks, an item
            // that can be used ON something arms the USE crosshair, and a self-use item is
            // simply used. Treating every hand item as a weapon meant the slot's one
            // remaining behaviour was "start a fight" — equip a shovel, click it, and you
            // drew on the room instead of digging (owner, live). None of the other two arms
            // enters combat, in vanilla or here.
            Object* handItem = nullptr;
            if (interfaceGetActiveItem(&handItem) == -1) {
                handItem = nullptr;
            }
            const bool handIsWeapon = handItem == nullptr
                || itemGetType(handItem) == ITEM_TYPE_WEAPON;
            // ►► AND WHEN NONE OF THE THREE APPLY, VANILLA DOES NOTHING AT ALL.
            // _intface_use_item is three ifs with NO else: a hand item that is not a
            // weapon, cannot be used on anything, and cannot be used on its own is
            // simply not a usable thing, and clicking it is a no-op. Letting the
            // non-weapon case fall through to the arms below made the slot do the one
            // thing it must never do by accident — equip a pair of BOOTS, click the
            // greyed-out slot, and you drew on the room (owner, live). Weapon-ness
            // decides the branch first; nothing after this point is reachable for a
            // non-weapon.
            if (!handIsWeapon) {
                // Use-on (shovel, lockpick, a stimpak on someone else): arm the vanilla
                // USE crosshair. Pure local cursor state — the click that follows
                // resolves the target and sends `useitemon`, the same split every skill
                // cursor uses.
                if (_proto_action_can_use_on(ProtoId(handItem))) {
                    gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
                    gameMouseSetMode(GAME_MOUSE_MODE_USE_CROSSHAIR);
                } else if (_obj_action_can_use(handItem)) {
                    // Self-use (a stimpak in hand): the whole point of the hand slot is
                    // not having to open the pack mid-fight. The server owns the consume
                    // + heal, so send the verb and skip vanilla's local objectUseItem;
                    // in combat the server queues it for our own turn and charges the AP.
                    char cmd[32];
                    snprintf(cmd, sizeof(cmd), "useitem %d", handItem->pid);
                    conn.sendLine(cmd);
                }
                // No third case on purpose — see above.
            } else if (action == INTERFACE_ITEM_ACTION_RELOAD) {
                // Reload runs against the authoritative dude on the server; the loaded
                // rounds / consumed ammo stream back via OBJECT_DELTA_INVENTORY. Do NOT
                // enter combat and do NOT arm the crosshair.
                char cmd[32];
                snprintf(cmd, sizeof(cmd), "reload %d", curHand);
                conn.sendLine(cmd);
                // ►► AND THE SLOT GOES BACK TO FIRING (GitHub issue 33). Vanilla's reload
                // (_intface_item_reload) ends by cycling the slot's action on from RELOAD,
                // which lands on the weapon's primary attack: reload, and the next click
                // shoots. Sending the verb and stopping there left the slot on RELOAD, so
                // the next click reloaded a full weapon and the player had to right-click
                // back to the shot by hand. In a fight vanilla only reloads when it is the
                // player's turn and the action points are there, so only then here too
                // (the server refuses the rest, and a refused reload leaves the slot be).
                bool reloads = true;
                if (conn.inCombat()) {
                    HitMode reloadHitMode = curHand == HAND_LEFT
                        ? HIT_MODE_LEFT_WEAPON_RELOAD
                        : HIT_MODE_RIGHT_WEAPON_RELOAD;
                    reloads = conn.myTurn() && gDude != nullptr
                        && itemGetActionPointCost(gDude, reloadHitMode, false) <= gDude->data.critter.combat.ap;
                }
                if (reloads) {
                    interfaceCycleItemAction();
                    if (conn.inCombat()) {
                        conn.recomputeCombatOutlines();
                    }
                }
            } else if (conn.inCombat()) {
                // Attack action: arm the crosshair. In combat it sticks immediately;
                gameMouseSetMode(GAME_MOUSE_MODE_CROSSHAIR);
                conn.recomputeCombatOutlines();
            } else {
                // out of combat the CROSSHAIR→MOVE guard below holds until COMBAT_ENTER,
                // so enter combat via cstart, then defer the crosshair.
                conn.sendLine("cstart");
                pendingEnterCrosshair = true;
            }
        } else if ((keyCode == KEY_LOWERCASE_I || keyCode == KEY_UPPERCASE_I) && conn.inCombat()) {
            // IN COMBAT the open is the priced act (4 AP, 2 with Quick Pockets) and
            // only the server can rule on it, so ask instead of opening: it checks
            // that it is our turn, charges, and answers with EVENT_INVENTORY_GRANT,
            // which the branch below turns into the actual screen. A refusal
            // (someone else's turn, or not enough AP) simply never grants, and the
            // server streams the reason to the console.
            //
            // ►► GATED ON combatBusy LIKE EVERY OTHER PRICED KEY, AND THE REASON IS
            // THE ONE THING A VIEWER KNOWS THAT THE SERVER DOES NOT. The server's
            // turn gate (_combat_whose_turn) is the truth, but the SCREEN is behind
            // it: the previous actor's shots are still replaying out of the pres
            // queue when the wire has already moved the turn to us. Ungated, an
            // 'I' pressed during that window was a legal on-your-turn open — priced
            // 4 AP — for a turn the player had not been shown yet, so you arrived at
            // your own turn with 1 AP and no idea where it went (owner, live). Two
            // misclicks emptied a turn. combatBusy is exactly "the presentation has
            // not handed the turn over yet" (!myTurn || pres queue busy || an action
            // in flight || our own glide), the same latch SPACE and RETURN wait on.
            // Every press is logged with the gate that decided it: "I does nothing"
            // has been reported more than once and the screen-side diagnostics
            // (inventory_ui.cc) only speak once the screen is asked to open.
            bool sendOpen = conn.myTurn() && !combatBusy;
            debugPrint("inventory key: in combat myTurn=%d busy=%d -> %s\n",
                conn.myTurn() ? 1 : 0, combatBusy ? 1 : 0,
                sendOpen ? "invopen sent" : "held (not our turn yet, or the presentation is busy)");
            if (sendOpen) {
                conn.sendLine("invopen");
            }
        } else if ((keyCode == KEY_LOWERCASE_I || keyCode == KEY_UPPERCASE_I) && !conn.inCombat()) {
            debugPrint("inventory key: free roam -> opening the screen\n");
            // Open the vanilla inventory screen (player-UI Slice 3). Equip/drop are wired
            // (Slice 3b): each drop-resolution leaf fires a claim-gated wire verb and skips
            // the local mutation, so the server-authoritative inventory stays the source of
            // truth; USE/UNLOAD are still deferred (3c). It runs its own blocking loop; the
            // service ticker keeps the wire pumping inside it and force-closes on combat
            // entry / rebaseline (a rebaseline is deferred so mapLoad can't free gDude under
            // the open screen).
            inventoryOpen();
            // The screen is closed now: reap items the reconcile unlinked but deferred
            // freeing while a handler could still hold them (Slice 3b lifetime safety).
            clientViewerFlushDeferredItemFrees();
            // A rebaseline buffered while the screen was open is drained by the main loop
            // below (conn.blobDeferred), uniformly for every modal.
        } else if (keyCode == KEY_UPPERCASE_C || keyCode == KEY_LOWERCASE_C) {
            // 'C' → the character sheet. The interface bar's character button is
            // registered with KEY_LOWERCASE_C (interface.cc), so this one branch
            // serves the hotkey AND the button.
            //
            // VIEW-ONLY (characterEditorShowViewOnly): the server owns the sheet,
            // so local edits are drift the next rebaseline reverts — see that
            // function. It shows THIS client's actor because the viewer's gDude is
            // the local actor role, and the stats resolve through the actor's own
            // sheet pid, not the host's.
            //
            // Allowed in combat: vanilla's character screen is free, and kEditor is
            // already in kViewerModalMask so the wire keeps pumping underneath.
            characterEditorShowViewOnly();
            // Uniform with 'I'/'S': reap deferred frees, let the main loop drain a
            // blob that buffered while the screen blocked.
            clientViewerFlushDeferredItemFrees();
        } else if (keyCode == KEY_TAB) {
            // TAB → the automap. Vanilla's gameHandleKey does this; the viewer's own
            // dispatch never had a branch, so both the key and the interface bar's
            // MAP button (registered with KEY_TAB) did nothing. Read-only, drawn from
            // the same mirrored objects the pipboy's automap tab already renders;
            // GameMode::kAutomap is in kViewerModalMask so the wire keeps pumping.
            if (conn.inCombat()) {
                soundPlayFile("iisxxxx1");
            } else if (!clientDialogActive()) {
                automapShow(true, false);
            }
        } else if ((keyCode == KEY_LOWERCASE_R || keyCode == KEY_UPPERCASE_R) && gDude != nullptr && critterIsDead(gDude)) {
            // 'R' while dead used to stand you back up on your own (`selfrevive`).
            // Death is a team matter now (owner spec 2026-09-05): a living teammate
            // revives you — Use on your body, or a healing item on it — and when
            // everyone is down the game goes back to the last save. The key stays
            // bound only to say so.
            char reviveLine[96]; // a copy: the log wraps by writing into its argument
            snprintf(reviveLine, sizeof(reviveLine), "%s", "You cannot get up on your own. A teammate has to revive you.");
            displayMonitorAddMessage(reviveLine);
        } else if (keyCode == KEY_UPPERCASE_P || keyCode == KEY_LOWERCASE_P
            || keyCode == KEY_UPPERCASE_Z || keyCode == KEY_LOWERCASE_Z) {
            // 'P' → the pipboy. Owner-reported as a dead button: this dispatch is the
            // viewer's OWN and deliberately never calls gameHandleKey, so until now there
            // was no 'P' branch — and the interface bar's PIP button is registered with
            // KEY_LOWERCASE_P (interface.cc), so the hotkey AND the button both fell
            // through to nothing. Same one-branch-serves-both shape as 'C' above.
            //
            // This is where a player reads their HOLODISKS and QUEST list, both of which
            // are rendered from gvars — so it only became worth opening once gvars were
            // actually streamed (they used to freeze at the client's baseline).
            //
            // Status and automaps are read-only. REST is not, and it is refused inside the
            // pipboy itself (pipboy.cc: it advances gameTime and heals, which the server
            // owns) — player-initiated rest stays unimplemented for viewers until it
            // becomes a server-driven verb, exactly as it was while this button was dead.
            if (conn.inCombat()) {
                // Vanilla refuses the pipboy in combat with this same sound + message
                // (game_ui.cc). Mirrored rather than silently ignored — a dead button is
                // what got reported in the first place.
                soundPlayFile("iisxxxx1");
                MessageListItem messageListItem;
                char title[128];
                strcpy(title, getmsg(&gMiscMessageList, &messageListItem, 7));
                ScopedGameMode gm(GameMode::kQuitConfirmation); // keeps the wire serviced
                showDialogBox(title, nullptr, 0, 192, 116, _colorTable[32328], nullptr, _colorTable[32328], DialogBoxOptions::None);
            } else {
                soundPlayFile("ib1p1xx1");
                pipboyOpen(keyCode == KEY_UPPERCASE_Z || keyCode == KEY_LOWERCASE_Z
                    ? PipboyOpenIntent::Rest : PipboyOpenIntent::Unspecified);
                // Uniform with 'I'/'C'/'S': reap deferred frees, let the main loop drain a
                // blob that buffered while the screen blocked.
                clientViewerFlushDeferredItemFrees();
            }
        } else if (keyCode == KEY_UPPERCASE_S || keyCode == KEY_LOWERCASE_S) {
            // 'S' → skilldex (player-UI skill hotkeys). Runs the vanilla read-only
            // selector; its blocking loop is pump-and-bailed by the service ticker
            // (kSkilldex ∈ kViewerModalMask). Map the chosen skill to a local target
            // mode; the click handler below fires the `skill` wire verb.
            //
            // Allowed IN COMBAT since Stage 4. The selector itself is read-only and
            // free — vanilla prices the inventory screen, not this one — and the
            // skill it arms is answered honestly on use: msg 902 for the seven
            // combat-forbidden skills, a real toggle for Sneak.
            clientViewerTakeForcedScreenClose(); // clear a stale mark from another screen
            unsigned int skilldexOpenedAt = getTicks();
            int rc = skilldexOpen();
            debugPrint("skilldex: closed after %u ms by %s\n", getTicksSince(skilldexOpenedAt),
                clientViewerTakeForcedScreenClose() ? "the game" : "the player");
            GameMouseMode mode = viewerSkillModeForSkilldexRc(rc);
            // The ticker may have applied dude-inv deltas while the modal blocked — reap
            // deferred frees + let the main loop drain a deferred blob (uniform with 'I').
            clientViewerFlushDeferredItemFrees();
            if (rc == SKILLDEX_RC_SNEAK) {
                conn.sendLine("sneak");
            } else if (mode != GAME_MOUSE_MODE_INVALID) {
                viewerEnterSkillMode(mode);
            }
        } else if (keyCode == KEY_1 || keyCode == KEY_EXCLAMATION) {
            // Sneak (vanilla's '1'): a self-toggle with no target, so it goes straight
            // out as its own verb instead of arming a target cursor. The authority
            // flips the flag on OUR sheet row and streams it back — the indicator bar
            // is repainted from the row that arrives, never optimistically here.
            conn.sendLine("sneak");
        } else if (viewerSkillModeForKey(keyCode) != GAME_MOUSE_MODE_INVALID) {
            // Number keys 2-8 → skill target mode directly (vanilla game_ui.cc:349).
            viewerEnterSkillMode(viewerSkillModeForKey(keyCode));
        }

        // Mouse. inputGetInput returns -2 on a mouse-button event (input.cc). We keep the
        // capture-don't-dispatch discipline (never _gmouse_handle_event — its ARROW branch
        // mutates the sim); each button is interpreted here into an upstream verb, and the
        // authoritative result returns on the wire like any other.
        if (keyCode == -2) {
            MouseButtonEvent mouseEvent = mouseGetEvent();
            int mx = 0;
            int my = 0;
            mouseGetPosition(&mx, &my);

            bool inCombat = conn.inCombat();
            int mode = gameMouseGetMode();

            // Right-click cycles the cursor mode. In combat: MOVE→CROSSHAIR→ARROW
            // (move / attack / view — ARROW is view+LOOK only in combat; the acting
            // verbs are AP-gated and deferred). Out of combat: MOVE↔ARROW (ARROW
            // unlocks the vanilla action menu + primary-action hover icon; CROSSHAIR
            // is combat-only).
            if ((mouseEvent & MouseButtonEvent::RightButtonDown) != MouseButtonEvent::None) {
                if (viewerSkillForMode(mode) != -1) {
                    // Right-click cancels an active skill target mode → back to MOVE
                    // (vanilla drops the skill cursor on a non-target action).
                    gameMouseSetCursor(MOUSE_CURSOR_NONE);
                    gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
                } else if (inCombat) {
                    gameMouseSetMode(mode == GAME_MOUSE_MODE_MOVE ? GAME_MOUSE_MODE_CROSSHAIR
                            : mode == GAME_MOUSE_MODE_CROSSHAIR ? GAME_MOUSE_MODE_ARROW
                                                               : GAME_MOUSE_MODE_MOVE);
                    // Outlines follow the cursor mode: crosshair (attack) highlights all
                    // in-LOS critters, move/view clears them (vanilla, #8).
                    conn.recomputeCombatOutlines();
                } else {
                    gameMouseSetMode(mode == GAME_MOUSE_MODE_ARROW
                            ? GAME_MOUSE_MODE_MOVE
                            : GAME_MOUSE_MODE_ARROW);
                }
            } else if (mode == GAME_MOUSE_MODE_ARROW
                && (mouseEvent & MouseButtonEvent::LeftButtonDownRepeat) == MouseButtonEvent::LeftButtonDownRepeat
                && windowGetAtPoint(mx, my) == gIsoWindow
                && !oocBusy) { // feature A: eat world input while an action animation is owed
                // ARROW-mode left-HOLD → the vanilla action menu. Build + run it
                // locally (pure-read on the mirror, via the shared game_mouse helpers),
                // then map the picked item to a wire verb (§3.2). Works in combat too:
                // since Stage 4 the acting verbs LAND there — the server queues them
                // as combat intents and runs them on our own turn, charging the
                // vanilla AP. (Before Stage 4 only LOOK landed and the rest were
                // dropped at the wire.) The run loop owns its own input/render spin;
                // conn.pump() catches up on release. netId 0 = unsynced → ignore.
                Object* targetObj = gameMouseGetObjectUnderCursor(OBJ_TYPE_INVALID, true, gElevation);
                if (targetObj != nullptr && targetObj->netId > 0) {
                    GameMouseActionMenuItem actionMenuItems[GAME_MOUSE_ACTION_MENU_ITEM_COUNT - 1];
                    int count = gameMouseBuildActionMenu(targetObj, actionMenuItems);
                    int selectedItem = gameMouseRunActionMenu(mx, my, actionMenuItems, count);
                    viewerSendActionMenuVerb(conn, selectedItem, targetObj);
                }
            } else if ((mouseEvent & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None
                && windowGetAtPoint(mx, my) == gIsoWindow
                && !oocBusy) { // feature A: eat world input while an action animation is owed
                // Only clicks inside the iso window act (game_mouse.cc pattern); the
                // viewer's gIsoWindow spans the whole screen at (0,0).
                if (inCombat && mode == GAME_MOUSE_MODE_CROSSHAIR) {
                    // Crosshair attack. Resolve the target exactly as vanilla's in-window
                    // handler (game_mouse.cc:1001: critter first, then any object) and run
                    // the REAL _combat_attack_this — its whole selection UX (turn guard, hit
                    // mode from the bar, bad-shot messages, called-shot picker) runs locally,
                    // and its commit fork forwards `cattack` upstream (§3.b).
                    if (conn.myTurn() && !combatBusy) {
                        Object* targetObj = gameMouseGetObjectUnderCursor(OBJ_TYPE_CRITTER, false, gElevation);
                        if (targetObj == nullptr) {
                            targetObj = gameMouseGetObjectUnderCursor(OBJ_TYPE_INVALID, false, gElevation);
                        }
                        if (targetObj != nullptr) {
                            // _combat_attack_this runs the vanilla selection UX and
                            // only forwards a `cattack` at its commit point. Arm the
                            // input-lock ONLY if a verb actually went out — a bad-shot
                            // message / out-of-range / picker-cancel sends nothing and
                            // must not freeze input for the round-trip timeout.
                            _combat_attack_this(targetObj);
                            if (clientViewerTakeAttackCommitted()) {
                                actionPending = true;
                                actionPendingSince = getTicks();
                            }
                        }
                    }
                } else if (mode == GAME_MOUSE_MODE_USE_CROSSHAIR) {
                    // ►► THE OTHER HALF OF THE HAND SLOT. Vanilla answers this click in
                    // game_mouse.cc with _action_use_an_item_on_object(gDude, object,
                    // handItem); the viewer must not — that walks and mutates the local
                    // mirror. Send `useitemon <netId> <pid>` instead, which is the verb the
                    // inventory screen's use-on leaf already speaks, and let the server do
                    // the approach + the 2 AP. Without this branch the click fell through to
                    // MOVE and the shovel just walked you somewhere.
                    Object* targetObj = gameMouseGetObjectUnderCursor(OBJ_TYPE_INVALID, true, gElevation);
                    Object* handItem = nullptr;
                    if (interfaceGetActiveItem(&handItem) == -1) {
                        handItem = nullptr;
                    }
                    if (targetObj != nullptr && targetObj->netId > 0 && handItem != nullptr) {
                        char cmd[48];
                        snprintf(cmd, sizeof(cmd), "useitemon %d %d", targetObj->netId, handItem->pid);
                        conn.sendLine(cmd);
                    }
                    // Back to MOVE either way, exactly as vanilla drops the cursor after a
                    // use-crosshair click (game_mouse.cc) and as the skill modes do below.
                    gameMouseSetCursor(MOUSE_CURSOR_NONE);
                    gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
                } else if (viewerSkillForMode(mode) != -1) {
                    // Skill target-mode click (player-UI skill hotkeys): resolve the
                    // object under the cursor and fire `skill <netId> <skillId>`. The
                    // server validates the id, walks the dude adjacent, and runs the
                    // real actionUseSkill. Clicking your own dude self-casts (First
                    // Aid/Doctor on self). Drop back to MOVE like vanilla afterward
                    // (game_mouse.cc:1192-1196), whether or not a target was hit.
                    //
                    // Allowed in combat since Stage 4: the verb is queued for our own
                    // turn, where actionUseSkill answers seven of the eight skills
                    // with msg 902 and toggles Sneak. The refusal is the feedback.
                    Object* targetObj = gameMouseGetObjectUnderCursor(OBJ_TYPE_INVALID, true, gElevation);
                    if (targetObj != nullptr && targetObj->netId > 0) {
                        char cmd[48];
                        snprintf(cmd, sizeof(cmd), "skill %d %d", targetObj->netId, viewerSkillForMode(mode));
                        conn.sendLine(cmd);
                    }
                    gameMouseSetCursor(MOUSE_CURSOR_NONE);
                    gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
                } else if (mode == GAME_MOUSE_MODE_ARROW) {
                    // ARROW-mode left-CLICK → the target's primary verb (the action
                    // the hover icon shows), in OR out of combat. In combat the verb
                    // is queued for our own turn and charged the vanilla AP (Stage 4);
                    // it used to degrade to LOOK here because the server dropped every
                    // acting verb mid-fight, which made view mode a dead end once a
                    // fight started.
                    Object* targetObj = gameMouseGetObjectUnderCursor(OBJ_TYPE_INVALID, true, gElevation);
                    if (targetObj != nullptr && targetObj->netId > 0) {
                        viewerSendPrimaryVerb(conn, targetObj);
                    }
                } else {
                    // MOVE-mode left click → a move. Run iff shift XOR the running
                    // preference; mirror ONLY the SELECTION half of game_mouse.cc's move
                    // logic (never _dude_move/_dude_run, which animate the local mirror).
                    // Objects (doors included) are used via ARROW mode now — the slice-1
                    // MOVE-mode door special case is retired; MOVE means move (vanilla).
                    int tile = tileFromScreenXY(mx, my, gElevation);
                    if (tile >= 0) {
                        bool shift = gPressedPhysicalKeys[SDL_SCANCODE_LSHIFT]
                            || gPressedPhysicalKeys[SDL_SCANCODE_RSHIFT];
                        bool run = shift != (settings.preferences.running != 0);
                        char cmd[32];
                        if (inCombat) {
                            // In-combat MOVE (AP-limited) → cmove for the barrier. Gated
                            // like the attack: no moves while busy (§3.c).
                            if (!combatBusy) {
                                snprintf(cmd, sizeof(cmd), "cmove %d %d", tile, run ? 1 : 0);
                                conn.sendLine(cmd);
                                actionPending = true;
                                actionPendingSince = getTicks();
                            }
                        } else {
                            // VANILLA PARITY: game_mouse's click-to-move preamble
                            // (_dude_move_prep, animation.cc) runs reg_anim_clear(gDude)
                            // under settings.system.interrupt_walk — that is what cancels
                            // the dude's in-flight IDLE (fidget) animation when you click
                            // to walk. We deliberately don't call _dude_move/_dude_run
                            // (they animate the local mirror), and so we silently skipped
                            // this cancel too.
                            //
                            // Consequence (owner-found "he runs on one leg"): the fidget
                            // SAD stays live in the local animation registry while the
                            // server-driven glide plays, and BOTH drive the same sprite —
                            // _object_animate_pass re-applies the fidget's STAND fid +
                            // frame 0 every pass (animation.cc:2369), the glide re-asserts
                            // its walk fid, and the walk cycle never advances past ~frame 3
                            // of 10. The tell is that the fidget visibly FINISHES after the
                            // run ends: it outlived the walk that should have cancelled it.
                            //
                            // Local presentation only — no sim state, and the glide owns the
                            // sprite from here. Honors the vanilla setting, so a player who
                            // turned interrupt_walk off keeps vanilla's (janky) behavior.
                            if (settings.system.interrupt_walk) {
                                reg_anim_clear(gDude);
                            }
                            snprintf(cmd, sizeof(cmd), "mv %d %d", tile, run ? 1 : 0);
                            conn.sendLine(cmd);
                        }
                    }
                }
            }
        }

        } // if (!clientDialogActive())

        // A rebaseline that arrived while a modal screen was open was buffered (onBlobEnd
        // deferred it so mapLoad couldn't free gDude under the screen). The modal has since
        // closed (we're back in the main loop), so apply it now — BEFORE this frame's pump,
        // so fresh events land on the rebuilt world. Uniform drain for every modal (Slice 3a
        // review MEDIUM: the per-'I'-site drain didn't cover skilldex/char/pipboy).
        if (conn.blobDeferred()) {
            conn.applyDeferredBlob();
        }

        // The server granted the in-combat inventory screen we asked for on our
        // turn, and has already charged the AP. Open it HERE rather than in the
        // decoder that received the grant: the screen runs its own blocking loop,
        // and entering it from inside conn.pump() would re-enter the pump that is
        // still decoding the frame. This is the same no-modal-open point the
        // deferred rebaseline above uses, for the same reason.
        // The server offered this player an elevator panel. Opened HERE, at the same
        // no-modal-open point as the inventory grant, because the panel runs a blocking
        // input loop that must not be entered from inside pump() (client_net.h).
        //
        // The panel is the only part of an elevator ride the client owns: it answers
        // with a BUTTON INDEX and the server resolves what that button means against
        // its own destination table, then rides the whole party there. Escaping sends
        // nothing, which is exactly vanilla's cancel.
        {
            int elevator;
            int startLevel;
            if (conn.takeElevatorPrompt(&elevator, &startLevel)) {
                int level;
                clientViewerTakeForcedScreenClose(); // forget one left over from an earlier screen
                {
                    // A screen like the others: the wire is serviced under it, and a
                    // fight, a new map, a death or a wipe closes it.
                    ScopedGameMode gm(GameMode::kElevator);
                    level = elevatorPickLevel(elevator, startLevel);
                }
                if (level >= 0 && !clientViewerTakeForcedScreenClose()) {
                    clientViewerElevatorRide(level);
                } else {
                    // Escaped (or the screen could not open): release the offer, or the
                    // server's repeat-offer guard would keep the panel from coming back
                    // when the player walks into the car again (bugs/009).
                    clientViewerElevatorCancel();
                }
            }
        }

        // ►► SCREEN FADES, with a WATCHDOG. A fade-out whose matching fade-in never
        // arrives is a black screen forever — a bricked client — and the ways to lose
        // the pair are all real: the script that opened it errors out, the actor dies
        // mid-sequence, the sequence outlives our connection. So the black period is
        // BOUNDED here: if nothing has faded us back in within kFadeBlackMaxMs we do it
        // ourselves and say so. Fading back early costs a visual beat; staying black
        // costs the session, and that trade is never close.
        //
        // ►► THE FADE ITSELF IS NOT APPLIED HERE ANY MORE, and that move is the fix for
        // "the grave opened and THEN the screen went black". Object deltas are applied
        // at DECODE; a fade applied out here ran after every delta in the frame, so the
        // change the fade exists to hide was already on screen. It is now applied in the
        // decoder, in wire order, next to the deltas it brackets. What is left here is
        // only the watchdog.
        if (conn.fadeWatchdogExpired(getTicks(), kViewerFadeBlackMaxMs)) {
            debugPrint("client-viewer: no fade-in after %u ms — fading back in (watchdog)\n",
                kViewerFadeBlackMaxMs);
            paletteFadeTo(_cmap);
            conn.clearFadeBlack();
        }

        // ►► THE SAME BARGAIN FOR THE SCRIPTED INPUT LOCK. A game_ui_disable whose
        // game_ui_enable never arrives is a client that cannot open a menu, pan the
        // screen or use the mouse, with no way out but restarting — which is exactly
        // what the Navarro minefield did (bugs/016): CIMine locks the controls and
        // never unlocks them, relying on the engine's own cleanup, which used to stop
        // at the server. That leak is fixed at the source, but no script should ever be
        // able to cost a session, so the lock is BOUNDED here too.
        //
        // Firing is NORMAL, not only a leak signal: vanilla's long float cutscenes
        // hold the lock far past any sane bound BY DESIGN (vcmainwk's Vic-Valerie
        // reunion is 38 timed stages, two-plus minutes, bugs/025). The scene keeps
        // playing — its floats stream regardless, its timers advance on the server,
        // and its own closing game_ui_enable is then a no-op here — the player just
        // gets their controls back instead of sitting through it, the same stance
        // the combat lock takes (a co-op player keeps playing).
        if (conn.uiLockWatchdogExpired(getTicks(), kViewerUiLockMaxMs)) {
            debugPrint("client-viewer: input still locked after %u ms — releasing (watchdog)\n",
                kViewerUiLockMaxMs);
            gameUiEnable();
            conn.clearUiLock();
            displayMonitorAddMessageStyled(
                const_cast<char*>("Controls released (a scripted scene held them past the cap)."),
                kMsgChannelSystem);
        }

        // The server says we used a Motion Sensor: open OUR automap, with scanner
        // detail. Same no-modal-open point and the same reason as the elevator panel.
        {
            bool usingScanner = false;
            if (conn.takeAutomapOpen(&usingScanner)) {
                automapShow(true, usingScanner);
                clientViewerFlushDeferredItemFrees();
            }
        }

        // PARTY WIPE (owner spec 2026-09-05): everyone is dead. Let the combat
        // presentation finish showing the last hit (bounded), then play vanilla's
        // death screen; the server has already reloaded the newest save behind the
        // event, so the world that comes back after the screen is the restored one.
        if (conn.wipePending()) {
            if (gViewerWipeSinceMs == 0) {
                gViewerWipeSinceMs = getTicks();
                if (gViewerWipeSinceMs == 0) gViewerWipeSinceMs = 1;
            }
            if (!conn.combatPresentationBusy()
                || getTicksSince(gViewerWipeSinceMs) > kViewerWipePresentationMaxMs) {
                conn.takePartyWipe();
                gViewerWipeSinceMs = 0;
                viewerPlayPartyWipe(conn);
            }
        }

        // The ending, on the same terms as the wipe above: wait for the combat
        // presentation to finish showing the last blow before taking the screen.
        if (conn.endgamePending()) {
            if (gViewerEndgameSinceMs == 0) {
                gViewerEndgameSinceMs = getTicks();
                if (gViewerEndgameSinceMs == 0) gViewerEndgameSinceMs = 1;
            }
            if (!conn.combatPresentationBusy()
                || getTicksSince(gViewerEndgameSinceMs) > kViewerWipePresentationMaxMs) {
                int parts = conn.takeEndgame();
                gViewerEndgameSinceMs = 0;
                viewerPlayEndgame(conn, parts);
            }
        }

        if (conn.takeInventoryGrant()) {
            conn.setCombatModalOpen(true); // exempts it from the ticker's combat force-ESC
            inventoryOpen();
            conn.setCombatModalOpen(false);
            // Tell the server the session is over, so the next 'I' is priced again
            // — vanilla charges per OPEN, and reopening is a second 4 AP.
            conn.sendLine("invclose");
            clientViewerFlushDeferredItemFrees(); // uniform with the out-of-combat 'I' path
        }

        // Apply the live wire: decode every frame that has arrived and mutate the
        // local sim (pure state setters). objectSetLocation etc. invalidate the
        // tile rects, so the next renderPresent redraws the moved objects.
        if (!conn.pump() || conn.worldFull()) {
            debugPrint("client-viewer: server disconnected\n");
            // ►► SAY WHY, ON STDERR. If we were never bound to a slot, the server refused
            // our login and closed the socket rather than leave us connected-but-unbound —
            // and by far the most common reason is that this ACCOUNT NAME IS ALREADY LOGGED
            // IN (the server kicks the second attempt; see server_control.cc). The wire has
            // no per-session channel to carry a reason, so this is reported from our side
            // rather than quoted from the server; the server prints the authoritative line.
            if (conn.worldFull()) {
                fprintf(stderr, "client-viewer: the world has no free character.\n");
            } else if (!conn.everBoundToSlot()) {
                const char* who = getenv("F2_PLAYER_NAME");
                fprintf(stderr, "client-viewer: disconnected WITHOUT ever being bound to a player"
                                " slot — the server refused this login.\n");
                fprintf(stderr, "client-viewer: ►► most likely ALREADY LOGGED IN%s%s%s."
                                " One session per account; close the other client or use a"
                                " different F2_PLAYER_NAME. The server log has the reason.\n",
                    who != nullptr ? " as '" : "", who != nullptr ? who : "", who != nullptr ? "'" : "");
            } else {
                fprintf(stderr, "client-viewer: server disconnected.\n");
            }
            lostServer = true;
            break;
        }
        clientViewerPlayPendingMovie();
        if (!toldOtherFiles && conn.otherFiles() && conn.everBoundToSlot()) {
            toldOtherFiles = true;
            viewerTellOtherFiles(conn);
        }

        // A rebaseline blob was applied mid-run (another viewer joined, or a map
        // transition): that mapLoad re-registered the animation tickers and
        // re-enabled gmouse, exactly like the first load did. Re-apply the §E
        // puppet levers or the viewer stops being a puppet.
        if (conn.loadCount() != puppetLoadCount) {
            puppetLoadCount = conn.loadCount();
            scriptsDisable();
            tickersRemove(_object_animate);
            // Re-apply the STEP 6 input enablement: the rebaseline's mapLoad
            // re-enabled gmouse and re-added the tickers, exactly like the first
            // load. The server still holds our claim (same connection) — do NOT
            // re-claim.
            _gmouse_enable();
            gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
            gameMouseObjectsShow();
            // The re-pin reset the cursor to the MOVE hex; drop our watch-cursor
            // latch so the combat-busy check below re-applies it if still needed.
            watchCursorShown = false;
        }

        // The same lever between rebaselines: a vanilla modal that re-enables scripts
        // when it closes (the elevator panel) turns the viewer into a second sim until
        // the next load, running NPC scripts locally (bugs/029).
        if (scriptsAreEnabled()) {
            debugPrint("client-viewer: scripts were enabled between loads; disabling them again\n");
            scriptsDisable();
        }

        // S4: drive combat presentation. presentationTick starts the next queued
        // attack replay once the previous is idle (serialized, one hit per animation)
        // and applies the deferred end-of-combat chrome after the queue drains.
        conn.presentationTick();

        // Step the whole presentation layer: glides (pure render offsets/frames; sim
        // state was already applied by the decoder above), then the attack/hit/death/
        // door reg_anim sequences via _object_animate, then reap completed replays and
        // door slides. The internal ordering (glide → _object_animate → reap) is
        // load-bearing; presAdvance owns it (client_present.cc).
        presAdvance();

        // CROSSHAIR is a combat-only cursor: on combat exit, snap it back to MOVE so
        // the hex cursor returns and a stray click can't try to attack. MOVE and ARROW
        // are legal in both phases (ARROW is view+LOOK in combat), so neither is
        // force-snapped; the player re-picks CROSSHAIR with right-click in combat.
        if (!conn.inCombat() && gameMouseGetMode() == GAME_MOUSE_MODE_CROSSHAIR) {
            gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
        }

        // Skill target modes survive combat entry since Stage 4: the `skill` verb
        // now lands in combat, where vanilla answers seven of the eight skilldex
        // skills with proto msg 902 ("you cannot use that skill in combat") and
        // toggles the eighth — Sneak — normally (actions.cc:1662ff, 1760). The
        // mode is therefore no longer dead in combat, so it is not snapped back:
        // the refusal message IS the feedback, and silently dropping the cursor
        // gave the player none.

        // Deferred crosshair from an out-of-combat weapon-slot left-click: once the cstart
        // we sent has opened combat, switch to the target cursor (vanilla left-click-weapon
        // enters combat AND arms the crosshair in one gesture). The reset guard above kept
        // us on MOVE until now; runs after it so it wins the frame combat opens.
        if (pendingEnterCrosshair && conn.inCombat()) {
            gameMouseSetMode(GAME_MOUSE_MODE_CROSSHAIR);
            conn.recomputeCombatOutlines();
            pendingEnterCrosshair = false;
        }

        // Recompute the combat-busy gate now that this frame's wire + replay state
        // is settled, and reflect it on the cursor. Busy = in combat AND (not our
        // turn, OR a replay is playing/queued/exit-deferred, OR we have an unanswered
        // action in flight). The animated pocket-watch cursor is a vanilla-faithful
        // "wait" cue; it also stops the hex/crosshair cursor being drawn while busy.
        if (actionPending
            && (conn.combatPresentationBusy() || !conn.myTurn()
                || getTicksBetween(getTicks(), actionPendingSince) >= kActionPendingTimeoutMs)) {
            actionPending = false;
        }
        // clientAnimActiveFor(gDude): S5 in-combat move glide. The dude's committed
        // combat move (cmove) plays as a tile-by-tile glide; lock input for its whole
        // duration (vanilla blocks input while walking), which also covers a long move
        // that outlasts the actionPending round-trip timeout.
        combatBusy = conn.inCombat()
            && (!conn.myTurn() || conn.combatPresentationBusy() || actionPending
                || clientAnimActiveFor(gDude));

        // Feature A: out-of-combat input block (the twin of combatBusy). Resolve the
        // pending hand switch first — a refusal (server busy) flips the local hand back;
        // otherwise the RTT timeout releases the latch, by which point the authoritative
        // draw has streamed and animationIsBusy(gDude) keeps the block for its duration.
        if (handSwitchPending) {
            if (clientViewerTakeRefusal()) {
                interfaceBarSwapHands(false); // server rejected the switch — undo the flip
                handSwitchPending = false;
            } else if (getTicksBetween(getTicks(), handSwitchSince) >= kActionPendingTimeoutMs) {
                handSwitchPending = false;
            }
        }
        // The idle fidget does not count (animationIsBusyIgnoringFidgets): vanilla lets a
        // click cancel a head scratch, and the move click below does exactly that.
        oocBusy = !conn.inCombat()
            && ((handSwitchPending && handSwitchAnimates) || animationIsBusyIgnoringFidgets(gDude));
        // Softlock diagnostic (F2_TRACE_EVENTS): if the wait cursor holds for a long
        // stretch, name WHICH component keeps combatBusy latched — a stuck myTurn flip,
        // an un-idle replay/door, a queue that won't drain, an unanswered action, or the
        // dude's own glide. One trace beats a stack of hypotheses (viewer has no oracle).
        //
        // The clock measures NO PROGRESS, not "not my turn". Those were the same thing
        // in single player, where !myTurn means AI turns that resolve in seconds — but
        // with a second human on the roster, waiting a minute for them to think is not a
        // softlock, and reporting it as one buries the real thing. Any presentation
        // progress (a drained event, an advancing glide hop — the other player moving
        // one hex) restarts it; a genuine stall makes no progress by definition.
        if (getenv("F2_TRACE_EVENTS") != nullptr) {
            static unsigned int busySince = 0;
            static unsigned int lastBusyTrace = 0;
            static unsigned int busyProgressMark = 0;
            unsigned int nowT = getTicks();
            if (!combatBusy) {
                busySince = 0;
            } else {
                unsigned int progressTick = clientAnimLastProgressTick();
                if (busySince == 0 || progressTick != busyProgressMark) {
                    busySince = nowT;
                    busyProgressMark = progressTick;
                }
                if (getTicksBetween(nowT, busySince) >= 3000
                    && getTicksBetween(nowT, lastBusyTrace) >= 2000) {
                    lastBusyTrace = nowT;
                    debugPrint("[busy] STUCK %ums myTurn=%d presBusy=%d combatAnim=%d actionPending=%d dudeGlide=%d\n",
                        getTicksBetween(nowT, busySince), conn.myTurn() ? 1 : 0,
                        conn.combatPresentationBusy() ? 1 : 0, clientCombatAnimActive() ? 1 : 0,
                        actionPending ? 1 : 0,
                        clientAnimActiveFor(gDude) ? 1 : 0);
                }
            }
        }
        // Wait-cursor watchdog. `!myTurn` and `combatPresentationBusy` have no
        // timeout of their own, so a stalled beat left the watch cursor up until
        // Escape's quit box happened to repaint it. After 8 s with no
        // presentation progress, drop back to the normal cursor (the busy gate
        // itself is unchanged: the server still owns whether an action goes).
        {
            static unsigned int busyHeldSince = 0;
            static unsigned int busyHeldProgress = 0;
            static bool busyOverride = false;
            const unsigned int kBusyWatchdogMs = 8000;
            if (!(combatBusy || oocBusy)) {
                busyHeldSince = 0;
                busyOverride = false;
            } else {
                unsigned int nowB = getTicks();
                unsigned int progressB = clientAnimLastProgressTick();
                if (busyHeldSince == 0 || progressB != busyHeldProgress) {
                    busyHeldSince = nowB;
                    busyHeldProgress = progressB;
                    busyOverride = false;
                } else if (!busyOverride && getTicksBetween(nowB, busyHeldSince) >= kBusyWatchdogMs) {
                    busyOverride = true;
                    debugPrint("client-viewer: busy watchdog released the wait cursor after %ums\n",
                        getTicksBetween(nowB, busyHeldSince));
                }
            }
            // OUT-OF-COMBAT CAP. oocBusy rides on animationIsBusy(gDude), and the
            // "presentation progress" clock above is refreshed by every drained wire
            // event, so with a live stream the 8 s watchdog never fires: a stuck
            // register on the dude ate every click for as long as it stayed stuck
            // (observed 15.7 s, released only once the stream went quiet). No
            // legitimate out-of-combat sequence on the dude (draw, holster, door,
            // pickup, fidget) runs anywhere near 3 s. Past that, release the block
            // (the server still decides what an action does) and name what was
            // registered, so the cause stops being a guess.
            {
                static unsigned int oocHeldSince = 0;
                static bool oocOverride = false;
                const unsigned int kOocCapMs = 3000;
                if (!oocBusy || handSwitchPending) {
                    oocHeldSince = 0;
                    oocOverride = false;
                } else {
                    unsigned int nowO = getTicks();
                    if (oocHeldSince == 0) {
                        oocHeldSince = nowO;
                    } else if (!oocOverride && getTicksBetween(nowO, oocHeldSince) >= kOocCapMs) {
                        oocOverride = true;
                        char what[256];
                        animationDescribeBusy(gDude, what, sizeof(what));
                        debugPrint("client-viewer: out-of-combat input block held %ums by the dude's animation register (%s): released\n",
                            getTicksBetween(nowO, oocHeldSince), what);
                    }
                }
                if (oocOverride) {
                    oocBusy = false;
                }
            }
            if (busyOverride) {
                combatBusy = false;
                oocBusy = false;
            }
        }
        if ((combatBusy || oocBusy) && !watchCursorShown) {
            gameMouseSetCursor(MOUSE_CURSOR_WAIT_WATCH);
            watchCursorShown = true;
        } else if (!combatBusy && !oocBusy && watchCursorShown) {
            // Hand the cursor back to the pinned MOVE hex (gameMouseRefresh rebuilds
            // it once the animated cursor is cleared and the objects are shown).
            gameMouseSetCursor(MOUSE_CURSOR_NONE);
            gameMouseObjectsShow();
            watchCursorShown = false;
        }

        // Authoritative full-view redraw: the wire may have moved/spawned/connected
        // any object this frame, and the per-event rect refreshes (objectSetLocation
        // etc.) don't cover every path (a freshly _obj_connect'd item, say). A viewer
        // is a pure mirror, so just repaint the whole iso window from current object
        // state each frame — simple and complete.
        tileWindowRefresh();

        if (shotEvery > 0 && (frameNo % shotEvery) == 0) {
            takeScreenshot();
        }
        frameNo++;

        scheduler.finishUpdate();
    }

    clientViewerRemoveServiceTicker(); // unregister the modal ticker before conn is destroyed
    clientSayCancel(); // the keyboard is the box's only while the session lasts
    if (heldWin != -1) {
        windowDestroy(heldWin);
    }
    if (conn.everBoundToSlot() && !conn.loadFailed()) {
        automapSaveCurrent(); // the map we are on, too
    }
    if (lostServer && _game_user_wants_to_quit == 0) {
        viewerTellWhyItEnded(conn);
    }
    conn.close();
    scriptsDisable();
    presReset(); // end any in-flight replay/door reg_anim before the world unloads
    presSetEnabled(false); // also drops any lingering glide (formerly leaked at shutdown)
    main_unload_new();
    return 0;
}

// 0x48118C
static void showDeath()
{
    artCacheFlush();
    colorCycleDisable();
    gameMouseSetCursor(MOUSE_CURSOR_NONE);

    bool oldCursorIsHidden = cursorIsHidden();
    if (oldCursorIsHidden) {
        mouseShowCursor();
    }

    int screenWidth = screenGetWidth();
    int screenHeight = screenGetHeight();
    int deathWindowX = 0;
    int deathWindowY = 0;
    int win = windowCreate(deathWindowX,
        deathWindowY,
        screenWidth,
        screenHeight,
        COLOR_FIRST,
        WINDOW_MOVE_ON_TOP);
    if (win != -1) {
        do {
            unsigned char* windowBuffer = windowGetBuffer(win);
            if (windowBuffer == nullptr) {
                break;
            }

            FrmImage backgroundFrmImage;
            if (!backgroundFrmImage.lock(InterfaceFrameId::DeathScene)) {
                break;
            }

            while (mouseGetEvent() != MouseButtonEvent::None) {
                inputGetInput();

                scheduler.finishUpdate();
            }

            keyboardReset();
            inputEventQueueReset();

            colorPaletteLoad("art\\intrface\\death.pal");
            Rect deathFrameBounds = blitBuffer2DCenteredAspectFit(backgroundFrmImage.getBuffer(),
                Buffer2D(windowBuffer, screenWidth, screenHeight),
                COLOR_BLACK,
                settings.ui.death_screen_size != 0);

            const char* deathFileName = endgameDeathEndingGetFileName();

            if (settings.preferences.subtitles) {
                char text[512];
                if (_mainDeathGrabTextFile(deathFileName, text) == 0) {
                    debugPrint("\n((ShowDeath)): %s\n", text);

                    short beginnings[WORD_WRAP_MAX_COUNT];
                    short count;
                    int deathFrameWidth = rectGetWidth(&deathFrameBounds);
                    int deathFrameHeight = rectGetHeight(&deathFrameBounds);
                    int textMaxWidth = std::min(560, deathFrameWidth - 80);
                    if (textMaxWidth > 0 && _mainDeathWordWrap(text, textMaxWidth, beginnings, &count) == 0) {
                        int textHeight = fontGetLineHeight() * count;
                        int y = std::max(deathFrameBounds.top, deathFrameBounds.top + deathFrameHeight - textHeight - 8);
                        int x = std::max(2, deathFrameBounds.left + (deathFrameWidth - textMaxWidth) / 2);
                        bufferFill(windowBuffer + screenWidth * y + x - 2, textMaxWidth + 4, textHeight + 2, screenWidth, COLOR_FIRST);
                        unsigned char* p = windowBuffer + screenWidth * y + x;
                        for (int index = 0; index < count; index++) {
                            fontDrawText(p, text + beginnings[index], textMaxWidth, screenWidth, COLOR_WHITE);
                            p += screenWidth * fontGetLineHeight();
                        }
                    }
                }
            }

            windowRefresh(win);

            paletteFadeTo(_cmap);

            _main_death_voiceover_done = false;
            speechSetEndCallback(_main_death_voiceover_callback);

            unsigned int delay;
            if (speechLoad(deathFileName, GameSoundReadLimitMode::LoadNoPlay, GameSoundStorageType::Stream, GameSoundLoopingMode::NoLoop) == -1) {
                delay = 3000;
            } else {
                delay = UINT_MAX;
            }

            _gsound_speech_play_preloaded();

            // SFALL: Fix the playback of the speech sound file for the death
            // screen.
            inputBlockForTocks(100);

            unsigned int time = getTicks();
            int keyCode;
            do {
                keyCode = inputGetInput();

                scheduler.finishUpdate();
            } while (keyCode == -1 && !_main_death_voiceover_done && getTicksSince(time) < delay);

            speechSetEndCallback(nullptr);

            speechDelete();

            while (mouseGetEvent() != MouseButtonEvent::None) {
                inputGetInput();

                scheduler.finishUpdate();
            }

            if (keyCode == -1) {
                inputPauseForTocks(500);
            }

            paletteFadeTo(gPaletteBlack);
            colorPaletteLoad("color.pal");
        } while (0);
        windowDestroy(win);
    }

    if (oldCursorIsHidden) {
        mouseHideCursor();
    }

    gameMouseSetCursor(MOUSE_CURSOR_ARROW);

    colorCycleEnable();
}

// 0x4814A8
static void _main_death_voiceover_callback()
{
    _main_death_voiceover_done = true;
}

// Read endgame subtitle.
//
// 0x4814B4
static int _mainDeathGrabTextFile(const char* fileName, char* dest)
{
    const char* p = strrchr(fileName, '\\');
    if (p == nullptr) {
        return -1;
    }

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "text\\%s\\cuts\\%s%s", settings.system.language.c_str(), p + 1, ".TXT");

    File* stream = fileOpen(path, "rt");
    if (stream == nullptr) {
        return -1;
    }

    while (true) {
        int c = fileReadChar(stream);
        if (c == -1) {
            break;
        }

        if (c == '\n') {
            c = ' ';
        }

        *dest++ = (c & 0xFF);
    }

    fileClose(stream);

    *dest = '\0';

    return 0;
}

// 0x481598
static int _mainDeathWordWrap(char* text, int width, short* beginnings, short* count)
{
    while (true) {
        char* sep = strchr(text, ':');
        if (sep == nullptr) {
            break;
        }

        if (sep - 1 < text) {
            break;
        }
        sep[0] = ' ';
        sep[-1] = ' ';
    }

    if (wordWrap(text, width, beginnings, count) == -1) {
        return -1;
    }

    // TODO: Probably wrong.
    *count -= 1;

    for (int index = 1; index < *count; index++) {
        char* p = text + beginnings[index];
        while (p >= text && *p != ' ') {
            p--;
            beginnings[index]--;
        }

        if (p != nullptr) {
            *p = '\0';
            beginnings[index]++;
        }
    }

    return 0;
}

} // namespace fallout
