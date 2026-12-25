// f2_server client-severance stubs (P5-C, [[p5-server-plan]]).
//
// f2_server links f2_core WITHOUT f2_client. Every f2_client symbol that the
// core's server codepath still reaches is satisfied here by an abort/no-op
// stub or a placeholder definition. THIS FILE IS THE ENUMERATED SEVERANCE
// SURFACE: each entry is a client dependency the simulation core has not yet
// been decoupled from. Making the server actually RUN standalone means
// replacing these, roughly in this order of leverage:
//   * INFRASTRUCTURE the server genuinely needs — the movement/animation path
//     (reg_anim_*/animationRegister*/_object_animate), still living in the
//     SDL-coupled f2_client animation.cc. Timing, debug output, and file/string
//     I/O were already extracted to f2_core (timing.cc, debug.cc,
//     platform_compat.cc); the background pump (_process_bk) and the three
//     _doBkProcesses hooks (_updateWindows/_gdialogActive/gameMovieIsPlaying) are
//     now server behavior SHIMS in server_shim.cc, not aborts.
//   * PRESENTATION the server must never call — window/art/sound/dialog/mouse/
//     movie/interface/render. These abort() so a mis-routed call is caught
//     loudly rather than silently corrupting state.
//
// Function signatures are lifted verbatim from the declaring f2_client headers
// (included below), so the compiler validates every stub against the real
// prototype and the linker confirms the set is complete. Regenerate with
// tools in the P5-C session if the core's client-symbol surface changes.
//
// 232 function stubs + 11 data placeholders
// + 2 global-namespace sfall_kb helpers. De-stubbed so far in P5-C Step 1:
//   1a timing/ticker infra (getTicks/_get_bk_time/tickers*) -> f2_core/timing.cc
//      with a client-registered clock backend;
//   1b debug output (debugPrint + _debug_register_*) -> f2_core/debug.cc, the
//      SDL_LogMessageV fallback now vfprintf(stderr);
//   1c file/string I/O (17 compat_* fns + getFileSize) -> f2_core/
//      platform_compat.cc, the 6 SDL string wrappers swapped for libc
//      (strcasecmp/strncasecmp/strdup) and hand-rolled ASCII strupr/strlwr/itoa;
//   1d pump + _doBkProcesses neutralize (4 fns: _process_bk/_updateWindows/
//      _gdialogActive/gameMovieIsPlaying) -> SHIMMED (not extracted) in
//      server_shim.cc: reduced tickers-only pump + no-op/false headless bodies;
//   H2 animation backend (30 fns) -> server_anim.cc synchronous applier;
//   H4 art subsystem (art.cc whole -> f2_core; artRender split to art_render.cc):
//      14 art* fns + _art_fid_valid + buildFid + FrmImage + 2 data placeholders;
//   H1 boot/reset/teardown (gameInitWithOptions/gameReset/gameExit ->
//      game_lifecycle.cc in f2_client): 47 window/palette/font/mouse/movie/dialog/
//      pipboy/char-editor/automap/loadsave/screenshot fns + gModernFontManager.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <SDL.h>
#include "coop_data.h"
#include "mainmenu.h"
#include "map_edge.h"
#include "script_sound.h"
#include "skilldex.h"
#include "tile_hires_stencil.h"
#include "touch.h"
#include "animation.h"
#include "server_loop.h" // serverFeatureEnabled — features default ON for a server
#include "object.h" // gDude — the acting player an engine-side input lock is taken for
#include "server_players.h"
#include "pres_record.h"
#include "art.h"
#include "automap.h"
#include "character_editor.h"
#include "character_selector.h"
#include "color.h"
#include "combat.h"
#include "combat_ui.h"
#include "cycle.h"
#include "dbox.h"
#include "debug.h"
#include "dialog.h"
#include "draw.h"
#include "elevator.h"
#include "endgame.h"
#include "font_manager.h"
#include "game.h"
#include "game_dialog.h"
// A0 (DIALOG_STREAMING_PLAN): game_dialog.cc is now linked into f2_server;
// these headers declare the renderer symbols its deps resolve to on the
// "dialog-UI" stub block near the bottom of this file.
#include "delay.h"
#include "display_monitor.h"
#include "game_speed.h"
#include "scheduler.h"
#include "lips.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "server_trade.h" // serverTradeCancel - the movie barrier ends an open player trade
#include "presenter.h" // presenter()->moviePlay — the server projects, viewers play
#include "game_sound.h"
#include "game_ui.h"
#include "geometry.h"
#include "input.h"
#include "interface.h"
#include "client_barter.h"
#include "client_dialog.h"
#include "client_net.h"
#include "inventory.h"
#include "kb.h"
#include "loadsave.h"
#include "map.h"
#include "map_render.h"
#include "mouse.h"
#include "mouse_manager.h"
#include "movie.h"
#include "movie_effect.h"
#include "obj_types.h"
#include "object_render.h"
#include "options.h"
#include "palette.h"
#include "pcx.h"
#include "party_member.h"
#include "perk.h"
#include "stat.h"
#include "pipboy.h"
#include "preferences.h"
#include "preferences_state.h"
#include "settings.h"
#include "platform_compat.h"
#include "presenter_client.h"
#include "sfall_kb_helpers.h"
#include "sound.h"
#include "svga.h"
#include "text_font.h"
#include "text_object.h"
#include "tile.h"
#include "tile_render.h"
#include "window.h"
#include "window_manager.h"
#include "window_manager_private.h"
#include "worldmap.h"
#include "worldmap_ui.h"

namespace fallout {

// Loud failure for any presentation/infrastructure symbol the server should
// not (yet) reach. [[noreturn]] so non-void stubs need no return statement.
[[noreturn]] static void serverStubAbort(const char* symbol)
{
    fprintf(stderr, "f2_server: FATAL — client symbol '%s' called on the core-only "
                    "server. This capability is not severed/reimplemented yet.\n",
        symbol);
    abort();
}

// ►►►► HEADLESS-SAFE, NOT FATAL — the SCRIPT-REACHABLE surface.
//
// The stubs below this helper are different in kind from the rest of the file.
// Everything else here aborts because only ENGINE code could call it, so a call
// means we mis-routed something and want it loud. But `sfall_opcodes.cc` and
// `sfall_metarules.cc` are compiled into f2_core, i.e. into f2_server — so a
// MOD SCRIPT can reach a dozen of these by writing `get_screen_width` in a .ssl,
// and abort() there kills the whole server for every connected player because
// one script asked a cosmetic question. That trade is never right: a script
// asking the screen width on a headless server should get an answer, not a
// funeral. Same failure family as the v0.2 Sulik-recruitment crash
// (_gdialogUpdatePartyStatus -> screenGetWidth -> SIGABRT).
//
// So each one answers as the honest headless truth (no screen, no mouse, no
// keyboard, no window) and logs ONCE so it stays diagnosable. Adding a real
// implementation later is strictly better; aborting is strictly worse.
// ►► RULE: any stub a script opcode/metarule can reach belongs here, never in
// the aborting set above.
// Fixed table + strcmp rather than a std::set: this is a diagnostic path that can be
// reached from inside script execution, so it allocates nothing and needs no new include.
static void serverStubHeadlessOnce(const char* symbol)
{
    static const char* reported[256];
    static int reportedCount = 0;
    for (int index = 0; index < reportedCount; index++) {
        if (strcmp(reported[index], symbol) == 0) {
            return;
        }
    }
    if (reportedCount < (int)(sizeof(reported) / sizeof(reported[0]))) {
        reported[reportedCount++] = symbol;
    }
    fprintf(stderr, "f2_server: '%s' answered headless (no screen/mouse/keyboard). "
                    "A script or engine path asked for client-only state.\n",
        symbol);
}

// Vanilla's native resolution. There is no engine-wide constant for it (the real
// screenGetWidth measures the SDL window, and ORIGINAL_ISO_WINDOW_* is the iso
// viewport, not the screen), so name it once here.
static constexpr int kHeadlessScreenWidth = 640;
static constexpr int kHeadlessScreenHeight = 480;

// ---- data placeholders (globals the core names; never meaningfully read on
// the aborting server — storage only, so the link resolves) ----
unsigned char _cmap[768];
Color _colorTable[COLOR_PALETTE_SIZE_15BIT];
FontManagerGetStringWidthProc* fontGetStringWidth;
int gCharacterEditorRemainingCharacterPoints;
Object* gGameMouseBouncingCursor;
Object* gGameMouseHexCursor;
int gIsoWindow;
Rect _scr_size;

// ---- free-function stubs (auto-generated from the headers above) ----
int combatInputClient() { serverStubAbort("combatInputClient"); }
void combatTurnRunClient() { serverStubAbort("combatTurnRunClient"); }
// Benign: the two halves of the generic dialog WIDGET's teardown (dialog.cc),
// reached headless through _barter_end_to_talk_to — the 'T'/Talk button that
// leaves a trade. Both are safe as no-ops because the widget itself never runs
// here: _dialogQuit's whole effect is on _inDialog/_exitDialog, statics of a
// loop no headless path enters, and it returns 0 unconditionally (opSayQuit
// treats non-zero as fatal, so 0 is the required answer, not a convenient one).
// _dialogClose frees four buffers the widget allocates; headless they were never
// allocated, so freeing nothing is the correct whole operation.
void _dialogClose() { }
int _dialogQuit() { return 0; } // see the _dialogClose note above
// HEADLESS-SAFE (script opcodes `display`/`displayraw`, bugs/024): draws an image
// file into the current managed script window. Vanilla GAME data reaches this:
// gcfestus.int Node30a runs `display(mstr(700))`, a script typo for display_msg
// that Interplay shipped (it hands a message string to a filename parameter), so
// handing Festus the reactor part killed the whole server. The client survives
// the same call because no managed window exists during a gsay dialog and the
// bogus filename never resolves to art, so it draws nothing. No window can ever
// exist here; doing nothing IS the client behavior.
void _displayFile(char* fileName) { (void)fileName; serverStubHeadlessOnce("_displayFile"); }
void _displayFileRaw(char* fileName) { (void)fileName; serverStubHeadlessOnce("_displayFileRaw"); }
// Benign: the dude's idle "fidget" animation ticker (registered by combat.cc:2732
// at combat-end and by ClientPresenter). Pure ambient presentation with no sim
// authority; the real body draws RNG only to pick a cosmetic idle frame, which a
// headless server must NOT consume. No-op. Reached when the dude SURVIVES a fight
// (combat re-enables fidget) — a path the combat goldens never hit (their dude dies).
void _dude_fidget() { /* no idle animation headless */ }
// _dude_stand / _dude_standup relocated to critter.cc (f2_core) — no longer stubs.
// Benign: color blend (translucency) tables are render-only. Callers store the
// result solely for blitting (e.g. worldmap circleBlendTable) and null-check
// before use/free, so nullptr — "no blend table headless" — is safe.
void _gmouse_disable(int a1) { (void)a1; /* Benign: mouse cursor gating; no mouse headless. */ }
// Benign: clears the outline on the item under the mouse cursor
// (gGameMouseHighlightedItem). That highlight is client-only state and is
// always null headless, so the real body is a no-op on the server anyway.
void _gmouse_remove_item_outline(Object* object) { (void)object; }
// Benign: background level music is pure presentation (the real body just calls
// backgroundSoundLoad). No audio headless → no-op. Return 0 (success), NOT -1:
// worldmap.cc:4342 branches on == -1 as a load failure, and the map-enter path
// treats non-zero as an error. Reached nondeterministically on AI-heavy maps
// (arvillag/denbus1) via the level-music load.
int _gsound_background_play_level_music(const char* a1, int a2) { (void)a1; (void)a2; return 0; }
// Benign: no sfx queue headless — report success (mapLoad treats -1 as an error
// that fails the load).
int _gsound_sfx_q_start() { return 0; }
int _intface_update_ammo_lights() { return 0; /* Benign: no HUD ammo lights headless. */ }
// _inven_set_timer / inven_get_current_target_obj: REAL now, from inventory_ui.cc
// (linked for barter). They were stubs only while that file was absent.
void _obj_blend_table_exit() { serverStubAbort("_obj_blend_table_exit"); }
void _obj_blend_table_init() { /* Benign: translucency blend tables are render-only (unused headless). */ }
void _obj_render_table_exit() { serverStubAbort("_obj_render_table_exit"); }
int _obj_render_table_init() { return 0; /* Benign: per-hex render list table is blit-only (unused headless). */ }
// Reachable ONLY inside a presentation record section (the animate branch the
// server otherwise skips). Records the priority op; still aborts if reached on any
// other path (that would be a genuine unsevered client reference).
int _register_priority(int a1)
{
    if (presRecordActive()) {
        presRecordPriority(a1);
        return 0;
    }
    serverStubAbort("_register_priority");
}
// HEADLESS-SAFE (every intlib script opcode calls this first, bugs/024): selects
// a managed script window as the drawing target. The client returns false when
// the slot holds no window, which is always the case inside a gsay dialog, and
// every intlib op ignores the result and carries on. The server has no managed
// windows at all, so false is the honest answer, not a masked failure; the ops'
// own drawing calls (_windowOutput, _windowPlayMovie, ...) still abort loudly,
// so a genuinely unsevered UI path keeps its tripwire.
// Benign: registers a per-window key/input callback (here intLibDoInput for the
// script key_pressed opcodes). The server polls no window input, so the handler
// never fires and dropping the registration is a no-op.
// HEADLESS-SAFE (sfall metarule `show_window`): there is no window to show.
int ambientSoundEffectEventProcess(Object* a1, void* a2) { serverStubAbort("ambientSoundEffectEventProcess"); }
// Benign no-ops: the automap is pure CLIENT presentation (the explored-map overlay).
// automapSaveCurrent persists the current map's automap into the save buffer on a MAP
// TRANSITION (map.cc:1361, result ignored); automapSetDisplayMap marks a map revealed on
// the automap when reached via the worldmap (worldmap.cc:2243). The server never renders
// or reads the automap, so both are no-ops — WITHOUT them a mid-run map transition aborts
// the core-only server (the "load Temple and enter it" crash, 2026-07-18). automapShow
// stays a LOUD abort: it opens the modal automap screen, which the server must never
// reach (the viewer runs that locally) — hitting it would be a real bug, not this class.
int automapSaveCurrent() { return 0; }
void automapShow(bool isInGame, bool isUsingScanner) { serverStubAbort("automapShow"); }
// Benign no-op: bufferDrawLine only ever writes color indices into display
// buffers (here, the tileInit hex-grid overlay bitmaps _tile_grid*). The server
// never blits and no logic reads these back, so drawing them is pure waste.
// Benign real body: a pure in-memory rectangle fill (verbatim from draw.cc, no
// SDL). The server only ever fills render buffers it never blits, but keeping
// the true behavior is correct whether or not a buffer is later read.
int calledShotSelectHitLocationClient(Object* critter, HitLocation* hitLocation, HitMode hitMode, int attackerTile) { serverStubAbort("calledShotSelectHitLocationClient"); }
void characterEditorReset() { /* Benign: char-editor UI temp state; no editor headless. */ }
// Benign, and exactly faithful: the client body is wholly guarded by
// gColorCycleInitialized, which only colorCycleInit sets and no headless run
// calls — so even the real implementation would do nothing here. Palette
// animation besides. Reached through isoReset, on the load path's gameResetSim.
void colorCycleReset() { }
void dialogInit() { /* Benign: empty in dialog.cc (client body is a no-op too). */ }
int dialogSetOptionColor(float a1, float a2, float a3) { (void)a1; (void)a2; (void)a3; /* Benign (A0 flip): dialog reply/option window chrome; the headless _gdialogInitFromScript/ExitFromScript path calls these, no rendering server-side. */ return 0; }
int dialogSetOptionWindow(int a1, int a2, int a3, int a4, char* a5) { (void)a1; (void)a2; (void)a3; (void)a4; (void)a5; /* Benign (A0 flip): dialog reply/option window chrome; the headless _gdialogInitFromScript/ExitFromScript path calls these, no rendering server-side. */ return 0; }
int dialogSetReplyColor(float a1, float a2, float a3) { (void)a1; (void)a2; (void)a3; /* Benign (A0 flip): dialog reply/option window chrome; the headless _gdialogInitFromScript/ExitFromScript path calls these, no rendering server-side. */ return 0; }
int dialogSetReplyTitle(const char* a1) { (void)a1; /* Benign (A0 flip): dialog reply/option window chrome; the headless _gdialogInitFromScript/ExitFromScript path calls these, no rendering server-side. */ return 0; }
int dialogSetReplyWindow(int a1, int a2, int a3, int a4, char* a5) { (void)a1; (void)a2; (void)a3; (void)a4; (void)a5; /* Benign (A0 flip): dialog reply/option window chrome; the headless _gdialogInitFromScript/ExitFromScript path calls these, no rendering server-side. */ return 0; }
// HEADLESS-SAFE, and it USED TO ABORT — reached from `op_endgame_movie` (opcode
// 0x8148), i.e. AT VICTORY. Winning the game killed the server for everyone, which
// is the single worst moment to abort.
//
// The body mirrors the guarded branch the f2_client copy already takes when
// serverLoopActive() (endgame.cc:246-259): the "movie" is a background-sound +
// rolling-credits sequence built entirely out of blocking wall-clock machinery, and
// its ONE sim-visible effect is the terminal transition — endgameEndingHandleContinuePlaying
// setting _game_user_wants_to_quit = 2 on "no, do not keep playing". A dedicated
// server has nobody to ask, so it replicates that answer, and serverRun deliberately
// ignores the flag (the all-players-dead soft-lock policy owns it).
//
// ►► This makes victory SURVIVABLE, not WATCHABLE. Streaming the slideshow + credits
// is a separate feature (docs/COOP_COVERAGE.md action list); until it exists the
// campaign ends silently rather than fatally.
void endgamePlayMovie()
{
    serverStubHeadlessOnce("endgamePlayMovie");
    fprintf(stderr, "f2_server: terminal quit set by endgamePlayMovie (headless stub)\n");
    _game_user_wants_to_quit = GAME_QUIT_REQUEST_MAIN_MENU;
}
// Benign: selects which death-ending narration/slideshow to show — presentation
// the server hands to clients, and it picks from gEndgameDeathEndings, which is
// empty here anyway (endgameDeathEndingInit is dropped from serverBoot), so the
// real body would early-return "No endgame death info!" regardless. The
// sim-visible half of the dude's death (_game_user_wants_to_quit = 2) is set by
// the core caller (critter.cc), not here.
// Benign: no hardware cursor headless. Any non-WAIT_PLANET value is fine (the sim
// only compares it and round-trips it through the no-op presenter cursorSet).
MouseCursorType gameMouseGetCursor() { return MOUSE_CURSOR_NONE; }
// HEADLESS-SAFE (sfall metarule `get_cursor_mode`): no cursor, report mode 0.
GameMouseMode gameMouseGetMode() { serverStubHeadlessOnce("gameMouseGetMode"); return static_cast<GameMouseMode>(0); }
// Benign: nothing is shown headless.
bool gameMouseObjectsIsVisible() { return false; }
// Benign: mapInit registers this as a ticker (fires every _process_bk beat).
// The real body early-returns while !gGameMouseInitialized, which is always the
// case headless (gameMouseInit is never called), so a no-op matches exactly.
void gameMouseRefresh() { }
void gameMouseRefreshImmediately() { /* Benign: fileRead's load-progress cursor spin; no mouse headless. */ }
int gameMouseReset() { serverStubAbort("gameMouseReset"); }
// HEADLESS-SAFE (sfall metarule `set_cursor_mode`): nothing to set.
// Benign: movies never play headless, so none are "seen" on a fresh boot — which
// is the correct answer for the one sim-affecting caller (_proto_dude_update_gender
// gates the dude's native-look FID on MOVIE_VSUIT). NOTE: gGameMovieFlags is saved
// state; when the save/join-snapshot pipeline lands (P5 step 4), a loaded game's
// real seen-flags must drive this instead of a flat false.
// Benign: movie PLAYBACK is presentation the server has no pipeline for, but the
// seen flag is sim/save state — so mirror game_movie.cc's serverLoopActive()
// branch exactly (mark seen, report success). gameMovieIsSeen is no longer a
// stub at all: game_movie_state.cc owns the ledger in f2_core, so the server
// answers it truthfully. A future NetworkPresenter emits the movie to clients.
int gameMoviePlay(GameMovie movie, GameMovieFlags flags)
{
    // No longer a stub in the "lie and move on" sense. Three real steps:
    //
    //  1. mark seen — SIM state, and the only part that was ever load-bearing
    //     (scripts branch on it; the vault-suit content gates on it). Marked BEFORE
    //     the barrier so a bail cannot leave the ledger disagreeing with the story.
    //  2. project it to the viewers, who own the playback pipeline;
    //  3. park the tick until somebody reports back (game_movie.h — first ack
    //     releases the room), so the world does not advance under a cutscene.
    //
    // ⚠ The barrier does NOT advance the sim clock, deliberately: vanilla freezes
    // the world for a movie, and a beat that ticked here would make a cutscene a
    // free action for every time-keyed cadence. That is the opposite of the
    // worldmap-driver trap (where a parked clock was a BUG because travel is
    // supposed to consume time) — the difference is whether the modal is meant to
    // cost game time. A movie is not.
    gameMovieMarkSeen(movie);

    // Always projected. F2_MOVIES=0 was a kill switch for this projection, adopted in
    // September 2026 for a joining client that crashed on the Temple of Trials cutscene.
    // That crash was the client's own mods, not the movie (owner, 2026-09-09), and the
    // switch had cost the live worlds every cutscene in the game. The hazard it guarded
    // against, a room where no viewer can ack and the barrier parks the server, is
    // bounded in gameMovieServerBarrier now (timeout) and releasable from the console
    // (movdone). A leftover F2_MOVIES=0 is reported once at boot (server_main.cc) and
    // ignored.

    // The barrier below parks the world; an open player trade cannot outlive it
    // (server_trade.h). The trade tick cannot see a movie — gameMovieIsPlaying is
    // false headless — so the cancel has to be explicit here.
    serverTradeCancel("a cutscene started");
    stealSessionCancel("a cutscene started");

    presenter()->moviePlay(movie, static_cast<int>(flags));
    gameMovieServerBarrier();
    // The barrier just freed on the FIRST ack (game_movie.h — first skip ends it for
    // the room). Tell every OTHER viewer to stop its local playback NOW; without this
    // the skipper's world advances while the others keep rolling the cutscene until
    // each escapes it themselves ([[movie-playback-coop]]). A viewer with no movie
    // running ignores it.
    presenter()->movieStop();
    return 0;
}
// HEADLESS-SAFE, and it USED TO ABORT. The sole caller is radiation death
// (critter.cc _process_rads), which now routes the news to the dying actor's own
// console on a dedicated server — but "abort if anything ever reaches this again"
// is the wrong bet for a path ordinary play walks down: a headless probe or any
// future non-dedicated server mode would take one player's rad poisoning and turn
// it into a process death for everybody. There is no screen to put a modal on, so
// the honest headless answer is "no dialog shown", logged once and diagnosable.
// Returns 0 = the dialog's OK/dismissed answer.
int gameShowDeathDialog(const char* message)
{
    if (message != nullptr) {
        fprintf(stderr, "f2_server: death notice (no screen to show it on): %s\n", message);
    }
    serverStubHeadlessOnce("gameShowDeathDialog");
    return 0;
}
// NOT no-ops any more, and that was a real bug (bugs/016). The server has no UI of its
// own, but vanilla's UI-disabled flag is SHARED between the scripts and the engine, and
// the engine half is what actually gives a player their controls back: a script calls
// game_ui_disable, and actionExplode's tail (or combat ending, or a dialog closing)
// calls gameUiEnable() to undo it. Six shipped scripts never call game_ui_enable
// themselves and rely entirely on that. While these were no-ops the viewer was told to
// lock and never told to unlock, so the Navarro minefield left the player unable to
// open a menu, pan the screen or use the mouse until they relaunched.
//
// ►► ONLY THE RELEASE IS WIRED, DELIBERATELY. The fault was a MISSING release, so that
// is all that is added here; the disable stays the no-op it always was.
//
// Taking a wire lock here too would be more faithful to vanilla and badly wrong in
// practice: combat.cc disables the UI when a fight STARTS and only enables it when the
// fight ENDS (combat.cc ~2666), so an engine-side lock would freeze a viewer's controls
// for the whole battle. Vanilla can afford that because it also owns the combat UI that
// the flag is gating; we do not, and our players keep playing through a fight. So the
// engine's disable stays silent and only its enable speaks, which is exactly the edge
// the leaked script locks were waiting for.
void gameUiDisable(int a1) { (void)a1; }
void gameUiEnable() { serverUiLockSet(false, 0); }
bool gameUiIsDisabled() { return serverUiLockActive(); }
// HEADLESS-SAFE (sfall metarule `outlined_object`): nothing is under a cursor.
Object* gmouse_get_outlined_object() { serverStubHeadlessOnce("gmouse_get_outlined_object"); return nullptr; }
// Benign, and faithful for the same reason as interfaceReset: the whole body is
// guarded on gInterfaceBarWindow != -1 (there is no bar window headless), and
// the one unguarded call, indicatorBarRefresh, is itself an established no-op
// stub below. HUD repaint only — it reads sim state, never writes it.
void interfaceBarRefresh() { }
// Benign, but a BANKED GAP (sibling of interfaceGetCurrentHitMode below): the
// active hand is really per-actor SIM state — scripts branch on it, item use and
// hit-mode selection read it, and interface.cc writes it to the savegame — but
// it lives in gInterfaceCurrentHand inside the HUD TU. HAND_LEFT is exactly the
// value the client initializes and resets it to, so it matches the server's
// effective state for a dude who never swapped hands. Must be relocated to
// f2_core when hand-swapping joins the inbound protocol.
Hand interfaceGetCurrentHand() { return HAND_LEFT; }
// Benign: no interface bar headless. Return -1 WITHOUT writing the out-params —
// combat.cc:3467 relies on exactly this (pre-inits `aiming=false`, treats -1 as
// "no called-shot"). Was a LATENT server crash (abort would fire on the combat path).
// Benign: no item-action buttons headless — report none.
// Benign HERE, but read the caveat. The body is HUD teardown (interface bar,
// display monitor, indicator bar) which headless has none of — EXCEPT its last
// line, `gInterfaceCurrentHand = 0`, which is sim-relevant: it is the active
// weapon hand that interfaceGetCurrentHitMode reads. The server keeps no
// interface state at all (interfaceLoad above reads the block and discards it),
// so there is nothing here to zero, and this is consistent with that standing
// decision rather than a new gap. ⚠ When the server DOES grow a current-hand,
// this stub has to zero it — see the interfaceGetCurrentHitMode note in the
// cut-list. Reached through isoReset, on the load path's gameResetSim.
void interfaceReset() { }
// HEADLESS-SAFE (sfall `get_attack_type`): the server has no interface-bar hand, so
// report "no current attack mode" and let the caller take its failure branch. This
// was the latent server crash flagged in the cut-list.
void isoWindowRefreshRectGame(Rect* rect) { serverStubAbort("isoWindowRefreshRectGame"); }
void isoWindowRefreshRectMapper(Rect* rect) { serverStubAbort("isoWindowRefreshRectMapper"); }
void keyboardReset() { /* Benign: no keyboard headless. */ }
// HEADLESS-SAFE (sfall `get_mouse_x`/`get_mouse_y`/`tile_under_cursor`): origin.
void mouseGetPosition(int* out_x, int* out_y)
{
    serverStubHeadlessOnce("mouseGetPosition");
    if (out_x != nullptr) *out_x = 0;
    if (out_y != nullptr) *out_y = 0;
}
void mouseHideCursor() { /* Benign: no hardware cursor headless (reached via _gdProcessChoice on the server dialog path). */ }
void mouseShowCursor() { /* Benign: no hardware cursor headless (paired with mouseHideCursor on the server dialog path). */ }
// HEADLESS-SAFE (sfall `get_mouse_buttons`): no buttons are down.
MouseButtonEvent mouse_get_last_buttons() { serverStubHeadlessOnce("mouse_get_last_buttons"); return static_cast<MouseButtonEvent>(0); }
unsigned char* pcxRead(const char* path, int* widthPtr, int* heightPtr, unsigned char* palette) { serverStubAbort("pcxRead"); }
// pipboyRestHeadless is GONE, and with it one of the six live abort landmines: the
// rest loop moved to f2_core (rest.cc), so the server drives the real simulation
// instead of calling a client symbol that aborted the process.
void renderPresent() { serverStubAbort("renderPresent"); }
// HEADLESS-SAFE (sfall `get_screen_height`): vanilla's native resolution.
int screenGetHeight() { serverStubHeadlessOnce("screenGetHeight"); return kHeadlessScreenHeight; }
// HEADLESS-SAFE (sfall `get_screen_width`): vanilla's native resolution.
int screenGetWidth() { serverStubHeadlessOnce("screenGetWidth"); return kHeadlessScreenWidth; }
// HEADLESS-SAFE (sfall `create_message_window`, and any engine yes/no prompt that
// slips through): there is nobody at this machine to answer, so answer NO / 0 —
// the same choice the streamed encounter prompt makes when no viewer replies.
// ►► A prompt a PLAYER should answer must be streamed (see wmEncounterPromptBarrier),
// not routed here; this is the backstop that keeps an unstreamed one from being fatal.
// HEADLESS-SAFE, and it USED TO ABORT on the most common first-run mistake there is:
// gameDbInit reports "Could not find the master datafile" through this, so an operator
// with the wrong working directory got `FATAL - client symbol 'showMesageBox' called`
// instead of being told which file is missing. Print it where a headless operator
// actually looks. Returns false = "not acknowledged"; every caller ignores it and
// returns -1 anyway.
bool showMesageBox(const char* str)
{
    fprintf(stderr, "f2_server: %s\n", str != nullptr ? str : "(no message)");
    return false;
}
void soundContinueAll() { /* Benign: no audio pump headless. */ }
int sub_430FD4(const char* a1, const char* a2, int timeout) { serverStubAbort("sub_430FD4"); }
int sub_431088(int a1) { serverStubAbort("sub_431088"); }
int sub_4B7AC4(const char* windowName, int x, int y, int width, int height) { serverStubAbort("sub_4B7AC4"); }
int sub_4B7E7C(const char* windowName, int x, int y, int width, int height) { serverStubAbort("sub_4B7E7C"); }
void textObjectsFree() { serverStubAbort("textObjectsFree"); }
int textObjectsGetCount() { return 0; /* Benign: no floating text headless. */ }
int textObjectsInit(unsigned char* windowBuffer, int width, int height) { return 0; /* Benign: floating text is presenter-driven; skip the render buffer AND the client-side textObjectsTicker registration. */ }
// Benign no-op, and it USED TO ABORT: this is `float_msg(obj, "", type)` — vanilla's
// idiom for CLEARING a floating message — and float_msg is one of the most-used opcodes
// in the game. The server owns no text objects (floating text is projected to viewers
// through presenter()->floatText), so there is nothing here to remove and removing
// nothing is the whole correct operation.
//
// Cosmetic residue, deliberately accepted: a script that clears a float message early
// leaves it on the viewers until it times out on its own. Vanilla float messages expire
// by themselves, so the visible difference is a caption lingering a second or two.
void textObjectsRemoveByOwner(Object* object) { (void)object; }
// Benign: floating text objects are presentation. This MIRRORS the real body
// rather than guessing — textObjectsInit is dropped from serverBoot, so
// gTextObjectsInitialized is false and the real function returns -1 without
// touching anything. Callers (map.cc/object.cc) ignore the result.
int textObjectsReset() { return -1; }
void tileWindowRefresh() { /* Benign: full-window tile repaint (e.g. tileSetCenter tail); no blit headless. */ }
// Benign: the dirty-rect screen repaint tail of the relocated _dude_stand (and
// other tile mutators). The server never blits, so invalidating a screen rect
// is a no-op; the sim state those mutators set has already been applied.
void windowHide(int win) { (void)win; /* Benign: no GNW windows headless; nothing to hide (e.g. mapExit teardown). */ }
int windowSetHighlightColor(float a1, float a2, float a3) { serverStubAbort("windowSetHighlightColor"); }
int windowSetTextColor(float a1, float a2, float a3) { serverStubAbort("windowSetTextColor"); }
int windowSetTextFlags(int a1) { serverStubAbort("windowSetTextFlags"); }
void windowShow(int win) { (void)win; /* Benign: no GNW windows headless; nothing to show. */ }
void wmBlinkRndEncounterIcon(bool special) { serverStubAbort("wmBlinkRndEncounterIcon"); }
bool wmCursorIsVisible() { serverStubAbort("wmCursorIsVisible"); }
void wmFadeOut() { serverStubAbort("wmFadeOut"); }
// Benign: sets the worldmap VIEWPORT scroll offsets (wmWorldOffsetX/Y, statics
// of worldmap_ui.cc) and repaints. Pure camera — the party's actual world
// position is wmGenData.worldPosX/Y, which the sim owns and this only reads.
// Reached from wmWorldMap_load, i.e. on every load.
int wmInterfaceCenterOnParty() { return 0; }
void wmInterfaceDialSyncTime(bool shouldRefreshWindow) { serverStubAbort("wmInterfaceDialSyncTime"); }
void wmInterfaceRefreshDate(bool shouldRefreshWindow) { serverStubAbort("wmInterfaceRefreshDate"); }
int wmInterfaceScrollPixel(int stepX, int stepY, int dx, int dy, bool* success, bool shouldRefresh) { serverStubAbort("wmInterfaceScrollPixel"); }

// ============================================================================
// dialog-UI stubs (A0, DIALOG_STREAMING_PLAN) — retires WHOLESALE with the
// game_dialog core/client split (Stage B). game_dialog.cc is linked into
// f2_server for its authoritative choice procs; these are the RENDERER +
// input + audio deps it drags in. Two classes:
//   * benign no-ops — the live headless _gdialogInitFromScript/ExitFromScript/
//     _gdProcess path calls them each dialog; they touch only chrome.
//   * loud aborts — pure render/input; the headless sim must NEVER reach them.
// Data symbols get inert definitions (the render/lips paths that read them are
// themselves unreachable headless).
// ============================================================================

// ---- data (inert) ----
Scheduler scheduler;
void Scheduler::finishUpdate(const std::function<void()>&) { serverStubAbort("Scheduler::finishUpdate"); }
void Scheduler::finishDiscreteUpdate() { serverStubAbort("Scheduler::finishDiscreteUpdate"); }
void Scheduler::presentNow() { serverStubAbort("Scheduler::presentNow"); }
void Scheduler::presentFor(std::chrono::milliseconds) { serverStubAbort("Scheduler::presentFor"); }
void Scheduler::animate(std::chrono::milliseconds, const std::function<void(double)>&) { serverStubAbort("Scheduler::animate"); }
// HEADLESS-SAFE: mapLoad installs this as its read-progress redraw, and the
// server loads maps with no screen to redraw.
void Scheduler::presentIfDue(const std::function<void()>&) {}
// HEADLESS-SAFE: the server runs at normal speed on the engine clock.
unsigned int gameSpeedGetTicks() { return getTicks(); }
int gameSpeedGetPercent() { return 100; }
void gameSpeedReset() {}
ScopedGameSpeedPause::ScopedGameSpeedPause() {}
ScopedGameSpeedPause::~ScopedGameSpeedPause() {}
FontManagerDrawTextProc* fontDrawTextPtr = nullptr;
FontManagerGetLineHeightProc* fontGetLineHeight = nullptr;
int gMusicVolume = 0;
unsigned char gLipsCurrentPhoneme = 0;
bool gLipsPhonemeChanged = false;
LipsData gLipsData;

// ---- benign no-ops (reached by the headless dialog init/exit/process path) ----
int fontGetCurrent() { return 0; }
void fontSetCurrent(int font) { (void)font; }
void _dialogRegisterWinDrawCallbacks(DialogFunc1* a1, DialogFunc2* a2) { (void)a1; (void)a2; }
void colorCycleDisable() { }
void colorCycleEnable() { }
bool indicatorBarShow() { return false; }
bool indicatorBarHide() { return false; }
void gameMouseObjectsShow() { }
void gameMouseObjectsHide() { }
void _gmouse_enable() { }
void _gmouse_enable_scrolling() { }
void _gmouse_disable_scrolling() { }
int _gsound_background_volume_get_set(int a1) { (void)a1; return 0; }
void backgroundSoundDelete() { }
void backgroundSoundSetVolume(int value) { (void)value; }
int soundPlayFile(const char* name) { (void)name; return -1; }

// ---- loud aborts (pure render/input — unreachable headless) ----
int buttonDestroy(int btn) { serverStubAbort("buttonDestroy"); }
int buttonDisable(int btn) { serverStubAbort("buttonDisable"); }
int buttonSetCallbacks(int btn, ButtonCallback* pressSoundFunc, ButtonCallback* releaseSoundFunc) { serverStubAbort("buttonSetCallbacks"); }
int buttonSetMouseCallbacks(int btn, ButtonCallback* mouseEnterProc, ButtonCallback* mouseExitProc, ButtonCallback* mouseDownProc, ButtonCallback* mouseUpProc) { serverStubAbort("buttonSetMouseCallbacks"); }
int Color2RGB(Color c) { serverStubAbort("Color2RGB"); }
void convertMouseWheelToArrowKey(int* keyCodePtr) { serverStubAbort("convertMouseWheelToArrowKey"); }
int inputGetInput() { serverStubAbort("inputGetInput"); }
int lipsFree() { serverStubAbort("lipsFree"); }
int lipsLoad(const char* audioFileName, const char* headFileName) { serverStubAbort("lipsLoad"); }
int lipsStart() { serverStubAbort("lipsStart"); }
void lipsTicker() { serverStubAbort("lipsTicker"); }
bool _mouse_click_in(int left, int top, int right, int bottom) { serverStubAbort("_mouse_click_in"); }
MouseButtonEvent mouseGetEvent() { serverStubAbort("mouseGetEvent"); }
bool mouseHitTestInWindow(int win, int left, int top, int right, int bottom) { serverStubAbort("mouseHitTestInWindow"); }
int showQuitConfirmationDialog() { serverStubAbort("showQuitConfirmationDialog"); }
void windowDestroy(int win) { serverStubAbort("windowDestroy"); }
int _win_register_button_disable(int btn, unsigned char* up, unsigned char* down, unsigned char* hover) { serverStubAbort("_win_register_button_disable"); }
int _win_set_button_rest_state(int btn, bool checked, int flags) { serverStubAbort("_win_set_button_rest_state"); }
int _win_group_radio_buttons(int buttonCount, int* btns) { serverStubAbort("_win_group_radio_buttons"); }
void _gsound_red_butt_press(int btn, int keyCode) { serverStubAbort("_gsound_red_butt_press"); }
void _gsound_red_butt_release(int btn, int keyCode) { serverStubAbort("_gsound_red_butt_release"); }
void _gsound_med_butt_press(int btn, int keyCode) { serverStubAbort("_gsound_med_butt_press"); }
void _gsound_med_butt_release(int btn, int keyCode) { serverStubAbort("_gsound_med_butt_release"); }

// ---- savegame handlers whose state is genuinely screen-owned ----
// The save FORMAT is shared in both directions (a server-written save must load
// in a stock client and vice versa), so these write their blocks rather than
// skipping them. Skipping would shorten the file and every later handler would
// read at the wrong offset.

// The preferences block goes through the one layout in preferences_state.cc.
// The server has no preferences SCREEN, but `settings.preferences` is real and
// the sim reads it (combat.cc and combat_ai.cc branch on combat_difficulty), so
// the values are taken from and applied to settings rather than defaulted.
int preferencesSave(File* stream)
{
    PreferencesBlock block;
    block.gameDifficulty = settings.preferences.game_difficulty;
    block.combatDifficulty = settings.preferences.combat_difficulty;
    block.violenceLevel = settings.preferences.violence_level;
    block.targetHighlight = settings.preferences.target_highlight;
    block.combatLooks = settings.preferences.combat_looks;
    block.combatMessages = settings.preferences.combat_messages;
    block.combatTaunts = settings.preferences.combat_taunts;
    block.languageFilter = settings.preferences.language_filter;
    block.running = settings.preferences.running;
    block.subtitles = settings.preferences.subtitles;
    block.itemHighlight = settings.preferences.item_highlight;
    block.combatSpeed = settings.preferences.combat_speed;
    block.playerSpeedup = settings.preferences.player_speedup;
    block.textBaseDelay = (float)settings.preferences.text_base_delay;
    block.masterVolume = settings.sound.master_volume;
    block.musicVolume = settings.sound.music_volume;
    block.soundEffectsVolume = settings.sound.sndfx_volume;
    block.speechVolume = settings.sound.speech_volume;
    block.brightness = (float)settings.preferences.brightness;
    block.mouseSensitivity = (float)settings.preferences.mouse_sensitivity;

    return preferencesBlockWrite(stream, block);
}

int preferencesLoad(File* stream)
{
    PreferencesBlock block;
    if (preferencesBlockRead(stream, block) == -1) {
        return -1;
    }

    settings.preferences.game_difficulty = static_cast<GameDifficulty>(block.gameDifficulty);
    settings.preferences.combat_difficulty = static_cast<CombatDifficulty>(block.combatDifficulty);
    settings.preferences.violence_level = static_cast<ViolenceLevel>(block.violenceLevel);
    settings.preferences.target_highlight = static_cast<TargetHighlight>(block.targetHighlight);
    settings.preferences.combat_looks = block.combatLooks;
    settings.preferences.combat_messages = block.combatMessages;
    settings.preferences.combat_taunts = block.combatTaunts;
    settings.preferences.language_filter = block.languageFilter;
    settings.preferences.running = block.running;
    settings.preferences.subtitles = block.subtitles;
    settings.preferences.item_highlight = block.itemHighlight;
    settings.preferences.combat_speed = block.combatSpeed;
    settings.preferences.player_speedup = block.playerSpeedup;
    settings.preferences.text_base_delay = block.textBaseDelay;
    settings.sound.master_volume = block.masterVolume;
    settings.sound.music_volume = block.musicVolume;
    settings.sound.sndfx_volume = block.soundEffectsVolume;
    settings.sound.speech_volume = block.speechVolume;
    settings.preferences.brightness = block.brightness;
    settings.preferences.mouse_sensitivity = block.mouseSensitivity;

    return 0;
}

// The interface bar block: 4 fields, all of them pure HUD chrome (bar enabled,
// bar hidden, active hand, end-turn buttons shown). Note the CLIENT's
// interfaceSave returns -1 when the bar window is absent, which headless would
// be every time — that would fail the whole save, so the server writes the
// values a freshly-initialized bar would have instead.
//
// ⚠ gInterfaceCurrentHand is the BANKED GAP noted at interfaceGetCurrentHand
// above: the active hand is really per-actor sim state stranded in the HUD TU.
// HAND_LEFT here matches what the client initializes it to; when hand-swapping
// joins the inbound protocol this must read the actor's real hand instead.
int interfaceSave(File* stream)
{
    if (fileWriteBool(stream, true) == -1) return -1;
    if (fileWriteBool(stream, false) == -1) return -1;
    if (fileWriteInt32(stream, HAND_LEFT) == -1) return -1;
    if (fileWriteBool(stream, false) == -1) return -1;

    return 0;
}

int interfaceLoad(File* stream)
{
    bool interfaceBarEnabled;
    bool interfaceBarHidden;
    int interfaceCurrentHand;
    bool interfaceBarEndButtonsIsVisible;

    if (fileReadBool(stream, &interfaceBarEnabled) == -1) return -1;
    if (fileReadBool(stream, &interfaceBarHidden) == -1) return -1;
    if (fileReadInt32(stream, &interfaceCurrentHand) == -1) return -1;
    if (fileReadBool(stream, &interfaceBarEndButtonsIsVisible) == -1) return -1;

    return 0;
}

// The pipboy block is empty in the client too (_save_pipboy writes nothing), so
// matching it means writing nothing. Kept explicit rather than aliased so a
// future pipboy block does not silently diverge between the two.
int pipboySave(File* stream) { (void)stream; return 0; }
int pipboyLoad(File* stream) { (void)stream; return 0; }

// The server's gameReset IS the sim reset — there is no chrome half to run.
// `gameResetSim` (game.cc) holds every module reset a load needs; the client's
// gameReset is that plus palette/sound/movies/mouse and the screen modules,
// none of which exist here. Not a stub: this is the whole of the operation on
// this side, which is why it is a plain forward rather than a serverStubAbort.
void gameReset() { gameResetSim(); }

// Benign: no audio device headless, so there is no background track to pause.
void backgroundSoundPause() { }
void backgroundSoundResume() { }
// Benign: no HUD indicator bar headless.
int indicatorBarRefresh() { return 0; }
void interfaceBarEndButtonsHide(bool animated) { (void)animated; }

// ============================================================================
// inventory-UI stubs — the barter half of the same story as the dialog-UI block
// above, and it retires the same way (the inventory_ui core/client split).
//
// inventory_ui.cc is linked into f2_server for ONE thing: inventoryOpenTrade's
// serverLoopActive branch, which is authoritative SIM (itemMoveForce /
// barterAttemptTransaction / itemMoveAll). Before it was linked, a dialog option
// that opened a trade reached the aborting stub and killed the server outright,
// because game_dialog.cc — which makes that call — WAS linked.
//
// Everything below is the renderer/input/viewer tail that file drags in. All of
// it is loud: unlike the dialog block there are no benign entries, because the
// headless barter branch skips _setup_inventory and every display_* call by
// construction. If one of these ever fires, the serverLoopActive branch has been
// broken open — which is exactly what we want to hear about, loudly.
//
// The clientViewer* family is the VIEWER's wire reroute (the inventory screen
// sends verbs instead of mutating its mirror). On the server those are nonsense
// by definition: the server IS the authority, so there is nobody to send to.
// ============================================================================
int buttonEnable(int btn) { serverStubAbort("buttonEnable"); }
void clientViewerArmExplosive(int pid, int seconds) { serverStubAbort("clientViewerArmExplosive"); }
bool clientViewerConsumeDudeInvDirty() { serverStubAbort("clientViewerConsumeDudeInvDirty"); }
bool clientViewerConsumeLootTargetInvDirty() { serverStubAbort("clientViewerConsumeLootTargetInvDirty"); }
void clientViewerDrop(Object* item, int quantity) { serverStubAbort("clientViewerDrop"); }
void clientViewerUnload(Object* item) { serverStubAbort("clientViewerUnload"); }
void clientViewerLoadAmmo(Object* ammo, Object* weapon, int quantity) { serverStubAbort("clientViewerLoadAmmo"); }
void clientViewerLootPut(int containerNetId, int pid, int quantity) { serverStubAbort("clientViewerLootPut"); }
void clientViewerLootTake(int containerNetId, int pid, int quantity) { serverStubAbort("clientViewerLootTake"); }
void clientViewerLootTakeAll(int containerNetId) { serverStubAbort("clientViewerLootTakeAll"); }
void clientViewerSetLootTarget(int netId) { serverStubAbort("clientViewerSetLootTarget"); }
void clientViewerUnwield(int hand) { serverStubAbort("clientViewerUnwield"); }
void clientViewerUseItem(int pid) { serverStubAbort("clientViewerUseItem"); }
void clientViewerUseItemOn(int targetNetId, int pid) { serverStubAbort("clientViewerUseItemOn"); }
void clientViewerWield(Object* item, int hand) { serverStubAbort("clientViewerWield"); }
int gameMouseHighlightActionMenuItemAtIndex(int menuItemIndex) { serverStubAbort("gameMouseHighlightActionMenuItemAtIndex"); }
int _gmouse_3d_pick_frame_hot(int* a1, int* a2) { serverStubAbort("_gmouse_3d_pick_frame_hot"); }
void inputPauseForTocks(unsigned int ms) { serverStubAbort("inputPauseForTocks"); }
void mouseGetPositionInWindow(int win, int* x, int* y) { serverStubAbort("mouseGetPositionInWindow"); }
void mouseGetWheel(int* x, int* y) { serverStubAbort("mouseGetWheel"); }
int mouseSetFrame(unsigned char* a1, int width, int height, int pitch, int a5, int a6, char a7) { serverStubAbort("mouseSetFrame"); }
void _mouse_set_position(int x, int y) { serverStubAbort("_mouse_set_position"); }

// The viewer trade window's own deps. inventoryOpenTradeViewer is the one
// function in inventory_ui.cc the server must NEVER call -- it renders what a
// trade looks like, and the server is the thing being looked at. Loud, so a
// mis-route says so rather than quietly half-working.
bool clientBarterActive() { serverStubAbort("clientBarterActive"); }
bool clientDialogActive() { serverStubAbort("clientDialogActive"); }
Object* clientBarterDriver() { serverStubAbort("clientBarterDriver"); }
Object* clientBarterDriverInv() { serverStubAbort("clientBarterDriverInv"); }
Object* clientBarterMerchantInv() { serverStubAbort("clientBarterMerchantInv"); }
bool clientBarterIsDriver() { serverStubAbort("clientBarterIsDriver"); }
bool clientBarterConsumeDirty() { serverStubAbort("clientBarterConsumeDirty"); }
int clientBarterConsumeResult() { serverStubAbort("clientBarterConsumeResult"); }
void clientBarterApplyPending() { serverStubAbort("clientBarterApplyPending"); }
int clientBarterOfferValue() { serverStubAbort("clientBarterOfferValue"); }
int clientBarterAskingValue() { serverStubAbort("clientBarterAskingValue"); }
void clientViewerBarterVerb(const char* verb, int pid, int quantity) { serverStubAbort("clientViewerBarterVerb"); }
// The viewer steal screen's deps, same rule as the trade window's: the server
// RUNS the steal session (stealSessionTick), it never watches one. Every call
// site in inventory_ui.cc sits behind clientViewerActive(), which is false here,
// so reaching one of these means a gate was lost — say so loudly.
bool clientStealActive() { serverStubAbort("clientStealActive"); }
bool clientStealEndPending() { serverStubAbort("clientStealEndPending"); }
bool clientStealIsDriver() { serverStubAbort("clientStealIsDriver"); }
bool clientStealConsumeDirty() { serverStubAbort("clientStealConsumeDirty"); }
bool clientStealConsumeCloseRequest() { serverStubAbort("clientStealConsumeCloseRequest"); }
void clientViewerStealVerb(const char* verb, int pid, int quantity) { serverStubAbort("clientViewerStealVerb"); }
void clientModalWindowsSync() { serverStubAbort("clientModalWindowsSync"); }
void clientDialogRenderPendingNode() { serverStubAbort("clientDialogRenderPendingNode"); }
void clientViewerDialogParty() { serverStubAbort("clientViewerDialogParty"); }
bool clientDialogSpeakerIsPartyMember() { return false; } // never reached: gated on clientViewerActive()
Object* clientDialogDriver() { return gDude; } // the same

// Owed perk picks are per player in perk.cc; sfall's opcodes mean the acting player.
int characterEditorGetPerkOwed() { return perkOwedPickCount(gDude); }
void characterEditorSetPerkOwed(int value)
{
    // Same range rule as the client's character editor.
    int owed = value & 0xFF;
    if (owed <= 250) {
        perkOwedPickAdd(gDude, owed - perkOwedPickCount(gDude));
    }
}
// The level-up rates are the acting player's as well (stat.cc).
void characterEditorSetPerkFrequency(int value) { pcSetLevelsPerPerk(gDude, value); }
void characterEditorSetSkillPointsPerLevelModifier(int value) { pcSetSkillPointsPerLevelModifier(gDude, value); }
// The levels owed perks were earned at, written to and read from the save.
static std::vector<int> gServerOwedPerkLevels;
const std::vector<int>& characterEditorGetOwedPerkLevels()
{
    gServerOwedPerkLevels.resize(characterEditorGetPerkOwed(), pcGetStat(PC_STAT_LEVEL));
    return gServerOwedPerkLevels;
}
bool characterEditorSetOwedPerkLevels(const std::vector<int>& levels)
{
    if (levels.size() != static_cast<size_t>(characterEditorGetPerkOwed())) {
        return false;
    }
    int previousLevel = 0;
    for (int level : levels) {
        if (level <= 0 || level > PC_LEVEL_MAX || level < previousLevel) {
            return false;
        }
        previousLevel = level;
    }
    gServerOwedPerkLevels = levels;
    return true;
}
// The rest rate itself is shared; only the Pip-Boy screen is client code.
void pipboySetRestHealTime(int minutes) { restHealSetMinutes(minutes); }
// Benign: the world map window is drawn by each client, never by the server.
int wmInterfaceRefresh() { return 0; }
int wmRefreshInterfaceOverlay(bool shouldRefreshWindow) { (void)shouldRefreshWindow; return 0; }
int worldmapGetWindow() { return -1; }

// Benign: voiced float lines are sound, which each client plays for itself.
int floatSoundPlay(const char* fileName, Object* speaker)
{
    (void)fileName;
    (void)speaker;
    return -1;
}

// ---- stand-ins for the current engine base ----
static bool gServerVaultSuitAvailable = false;

void _freeColorBlendTable(Color color)
{
    (void)color;
}

Color*_getColorBlendTable(Color ch)
{
    (void)ch;
    return nullptr;
}

int _win_debug(const char* string)
{
    (void)string;
    serverStubHeadlessOnce("_win_debug");
    return 0;
}

int _win_last_button_winID()
{
    serverStubHeadlessOnce("_win_last_button_winID");
    return -1;
}

int _win_list_select(const char* title, const char* const* fileList, int fileListLength, ListSelectionHandler* callback, int x, int y, ColorWithFlags color)
{
    (void)title;
    (void)fileList;
    (void)fileListLength;
    (void)callback;
    (void)x;
    (void)y;
    (void)color;
    serverStubHeadlessOnce("_win_list_select");
    return -1;
}

void artRender(const FrmId& frmId, unsigned char* dest, int width, int height, int pitch)
{
    serverStubAbort("artRender");
}

int automapGetWindow()
{
    serverStubHeadlessOnce("automapGetWindow");
    return 0;
}

void automapSetDisplayMap(Map map, bool available)
{
    (void)map;
    (void)available;
}

bool backgoundSoundIsPlaying()
{
    return false;
}

void backgroundSoundRestart(GameSoundReadLimitMode readLimitMode)
{
    (void)readLimitMode;
}

void blitBuffer2D(ConstBuffer2D src, Buffer2D dst, int dstX, int dstY)
{
    (void)src;
    (void)dst;
    (void)dstX;
    (void)dstY;
    serverStubHeadlessOnce("blitBuffer2D");
}

void blitBuffer2D(ConstBuffer2D src, int srcX, int srcY, int width, int height, Buffer2D dst, int dstX, int dstY)
{
    (void)src;
    (void)srcX;
    (void)srcY;
    (void)width;
    (void)height;
    (void)dst;
    (void)dstX;
    (void)dstY;
    serverStubHeadlessOnce("blitBuffer2D");
}

void blitBufferToBuffer(const unsigned char* src, int width, int height, int srcPitch, unsigned char* dest, int destPitch)
{
    (void)src;
    (void)width;
    (void)height;
    (void)srcPitch;
    (void)dest;
    (void)destPitch;
    serverStubHeadlessOnce("blitBufferToBuffer");
}

void blitBufferToBufferStretch(const unsigned char* src, int srcWidth, int srcHeight, int srcPitch, unsigned char* dest, int destWidth, int destHeight, int destPitch)
{
    (void)src;
    (void)srcWidth;
    (void)srcHeight;
    (void)srcPitch;
    (void)dest;
    (void)destWidth;
    (void)destHeight;
    (void)destPitch;
    serverStubHeadlessOnce("blitBufferToBufferStretch");
}

void blitBufferToBufferStretchTrans(const unsigned char* src, int srcWidth, int srcHeight, int srcPitch, unsigned char* dest, int destWidth, int destHeight, int destPitch)
{
    (void)src;
    (void)srcWidth;
    (void)srcHeight;
    (void)srcPitch;
    (void)dest;
    (void)destWidth;
    (void)destHeight;
    (void)destPitch;
    serverStubHeadlessOnce("blitBufferToBufferStretchTrans");
}

void blitBufferToBufferTrans(const unsigned char* src, int width, int height, int srcPitch, unsigned char* dest, int destPitch)
{
    (void)src;
    (void)width;
    (void)height;
    (void)srcPitch;
    (void)dest;
    (void)destPitch;
    serverStubHeadlessOnce("blitBufferToBufferTrans");
}

void bufferDrawLine(unsigned char* buf, int pitch, int left, int top, int right, int bottom, Color color)
{
    (void)buf;
    (void)pitch;
    (void)left;
    (void)top;
    (void)right;
    (void)bottom;
    (void)color;
}

void bufferFill(unsigned char* buf, int width, int height, int pitch, Color value)
{
    for (int y = 0; y < height; y++) {
        memset(buf, value, width);
        buf += pitch;
    }
}

int buttonCreate(int win, int x, int y, int width, int height, int mouseEnterEventCode, int mouseExitEventCode, int mouseDownEventCode, int mouseUpEventCode, unsigned char* normal, unsigned char* pressed, unsigned char* hover, ButtonFlags flags)
{
    serverStubAbort("buttonCreate");
}

int buttonCreateWithFrm(int win, int x, int y, int mouseEnterEventCode, int mouseExitEventCode, int mouseDownEventCode, int mouseUpEventCode, const InterfaceFrmId& normalId, const InterfaceFrmId& pressedId, const InterfaceFrmId& hoverId, ButtonFlags flags)
{
    (void)win;
    (void)x;
    (void)y;
    (void)mouseEnterEventCode;
    (void)mouseExitEventCode;
    (void)mouseDownEventCode;
    (void)mouseUpEventCode;
    (void)normalId;
    (void)pressedId;
    (void)hoverId;
    (void)flags;
    serverStubHeadlessOnce("buttonCreateWithFrm");
    return -1;
}

int buttonSetDisabledFrm(int btn, const InterfaceFrmId& normalId, const InterfaceFrmId& pressedId, const InterfaceFrmId& hoverId)
{
    (void)btn;
    (void)normalId;
    (void)pressedId;
    (void)hoverId;
    serverStubHeadlessOnce("buttonSetDisabledFrm");
    return -1;
}

void characterEditorDisplayStats()
{
    serverStubHeadlessOnce("characterEditorDisplayStats");
}

int characterEditorGetWindow()
{
    serverStubHeadlessOnce("characterEditorGetWindow");
    return 0;
}

void characterEditorMigrateLegacyPerkSelectionState()
{

}

int dialogGo(int a1)
{
    (void)a1;
    serverStubHeadlessOnce("dialogGo");
    return -1;
}

int dialogMessage(const char* a1, const char* a2, int timeout)
{
    (void)a1;
    (void)a2;
    (void)timeout;
    serverStubHeadlessOnce("dialogMessage");
    return -1;
}

void displayMonitorAddMessage(const char* string)
{
    serverStubAbort("displayMonitorAddMessage");
}

void endgameSetupDeathEnding(EndgameDeathEndingReason reason)
{
    (void)reason;
}

bool gBlockMouseUpEvent = false;

Object* gGameMouseLandingMarker = nullptr;

int gInterfaceBarWindow = -1;

unsigned char gPaletteBlack[256 * 3];

Object*gameMouseGetObjectUnderCursor(ObjectType objectType, bool includeDude, MapElevation elevation)
{
    (void)objectType;
    (void)includeDude;
    (void)elevation;
    serverStubHeadlessOnce("gameMouseGetObjectUnderCursor");
    return nullptr;
}

int gameMouseRenderActionMenuItems(int x, int y, const GameMouseActionMenuItem* menuItems, int menuItemsCount, int width, int height)
{
    serverStubAbort("gameMouseRenderActionMenuItems");
}

int gameMouseRenderPrimaryAction(int x, int y, GameMouseActionMenuItem menuItem, int width, int height)
{
    serverStubAbort("gameMouseRenderPrimaryAction");
}

int gameMouseSetCursor(MouseCursorType cursor)
{
    (void)cursor;
    return 0;
}

void gameMouseSetMode(GameMouseMode mode)
{
    (void)mode;
    serverStubHeadlessOnce("gameMouseSetMode");
}

const char*gameMovieGetDefaultFileName(GameMovie movie)
{
    (void)movie;
    return nullptr;
}

bool gameMovieSetPath(GameMovie movie, const char* fileName)
{
    (void)movie;
    (void)fileName;
    serverStubHeadlessOnce("gameMovieSetPath");
    return false;
}

const char*gameSoundGetMusicOverride(const char* key, const char* defaultValue)
{
    (void)key;
    return defaultValue; // the name goes to the clients, which apply their own override
}

void inputEventQueueReset()
{

}

int interfaceBarSwapHands(bool animated)
{
    (void)animated;
    serverStubHeadlessOnce("interfaceBarSwapHands");
    return 0;
}

int interfaceGetCurrentHitMode(HitMode* hitMode, bool* aiming)
{
    (void)hitMode;
    (void)aiming;
    return -1;
}

int interfaceGetItemActions(InterfaceItemAction* leftItemAction, InterfaceItemAction* rightItemAction)
{
    if (leftItemAction != nullptr) *leftItemAction = static_cast<InterfaceItemAction>(0);
    if (rightItemAction != nullptr) *rightItemAction = static_cast<InterfaceItemAction>(0);
    return 0;
}

void interfaceRenderActionPoints(int actionPointsLeft, int bonusActionPoints)
{
    (void)actionPointsLeft;
    (void)bonusActionPoints;
}

int interfaceTagAdd()
{
    serverStubHeadlessOnce("interfaceTagAdd");
    return -1;
}

int interfaceTagGetMax()
{
    return 4; // only the built-in tags
}

// The box of whoever the script is running for, kept for that player's game.
static unsigned int* actingPlayerTags(int tag)
{
    int slot = playerActorSlotOf(gDude);
    return tag >= 0 && tag < 32 && slot >= 0 && slot < kCoopTagSlots ? &gCoopIfaceTags[slot] : nullptr;
}

bool interfaceTagHide(int tag)
{
    unsigned int* tags = actingPlayerTags(tag);
    if (tags == nullptr || (*tags & (1u << tag)) == 0) return false;
    *tags &= ~(1u << tag);
    return true;
}

bool interfaceTagIsActive(int tag)
{
    unsigned int* tags = actingPlayerTags(tag);
    return tags != nullptr && (*tags & (1u << tag)) != 0;
}

void interfaceTagSetText(int tag, const char* text, int color)
{
    (void)tag;
    (void)text;
    (void)color;
    serverStubHeadlessOnce("interfaceTagSetText");
}

bool interfaceTagShow(int tag)
{
    unsigned int* tags = actingPlayerTags(tag);
    if (tags == nullptr || (*tags & (1u << tag)) != 0) return false;
    *tags |= 1u << tag;
    return true;
}

int interfaceUpdateItems(bool animated, InterfaceItemAction leftItemAction, InterfaceItemAction rightItemAction)
{
    (void)animated;
    (void)leftItemAction;
    (void)rightItemAction;
    serverStubHeadlessOnce("interfaceUpdateItems");
    return 0;
}

bool interface_get_current_attack_mode(HitMode* hitMode)
{
    (void)hitMode;
    serverStubHeadlessOnce("interface_get_current_attack_mode");
    return false;
}

void mainMenuRequestExit()
{
    serverStubHeadlessOnce("mainMenuRequestExit");
}

void mapEdgeFree()
{

}

EdgeZone::ClipSides mapEdgeGetClipSides(MapElevation elevation)
{
    (void)elevation;
    return {};
}

void mapEdgeGetSquareRect(MapElevation elevation, Rect* outRect)
{
    (void)elevation;
    (void)outRect;
}

int mapEdgeGetTileXAlignment()
{
    return 0;
}

int mapEdgeGetTileYAlignment()
{
    return 0;
}

bool mapEdgeHasSquareRect(MapElevation elevation)
{
    (void)elevation;
    return false;
}

bool mapEdgeIsEnabled()
{
    return false;
}

void mapEdgeLoad(const char* mapName)
{
    (void)mapName;
}

void mapEdgeSave(const char* mapName)
{
    (void)mapName;
}

int mapEdgeSelectZoneAndClamp(int tile, MapElevation elevation)
{
    (void)elevation;
    return tile; // the server has no view to clamp
}

bool mapEdgeSetBoundaryMods(int tile)
{
    (void)tile;
    return false;
}

bool mapEdgeTileInBounds(int tile)
{
    (void)tile;
    return true;
}

bool mapEdgeZoneIsSelected()
{
    return false;
}

void mouseCancelLeftClick()
{

}

int optionsGetWindow()
{
    serverStubHeadlessOnce("optionsGetWindow");
    return 0;
}

void paletteFadeTo(unsigned char* palette)
{
    (void)palette;
}

void paletteSetEntries(unsigned char* palette)
{
    (void)palette;
    serverStubHeadlessOnce("paletteSetEntries");
}

int pipboyGetWindow()
{
    serverStubHeadlessOnce("pipboyGetWindow");
    return 0;
}

bool pipboyIsResting()
{
    return false;
}

bool pipboyIsVaultSuitAvailable()
{
    return gServerVaultSuitAvailable;
}

// The words are each client's (script_settings.h carries the number to them), the hours are
// the server's own: it runs the rest.
bool pipboyRestOptionMsgsSetBase(int baseMessageId)
{
    return baseMessageId > 0;
}

static int gServerRestHours[] = { 8, 12, 18, 0 };

bool pipboyRestOptionSet(PipboyRestDuration restOption, int value)
{
    if (restOption < PIPBOY_REST_DURATION_UNTIL_MORNING || restOption > PIPBOY_REST_DURATION_UNTIL_MIDNIGHT
        || value < 0 || value > 23) {
        return false;
    }

    gServerRestHours[restOption - PIPBOY_REST_DURATION_UNTIL_MORNING] = value;
    return true;
}

int pipboyRestOptionWakeHour(int restOption)
{
    return gServerRestHours[restOption - PIPBOY_REST_DURATION_UNTIL_MORNING];
}

void pipboySetAvailable(int value)
{
    // As on the client: value 1 also turns on the vault suit look until the reset.
    if (value == 1) {
        gServerVaultSuitAvailable = true;
    }
}

int screenGetVisibleHeight()
{
    return kHeadlessScreenHeight;
}

void scriptSoundExit()
{

}

int scriptSoundPlay(const char* path, ScriptSoundMode mode, int volumeReduction)
{
    (void)path;
    (void)mode;
    (void)volumeReduction;
    serverStubHeadlessOnce("scriptSoundPlay");
    return 0;
}

void scriptSoundReset()
{

}

void scriptSoundStop(int id)
{
    (void)id;
    serverStubHeadlessOnce("scriptSoundStop");
}

bool scriptWindowActivateRegion(const char* regionName, int mouseEvent)
{
    (void)regionName;
    (void)mouseEvent;
    serverStubHeadlessOnce("scriptWindowActivateRegion");
    return false;
}

bool scriptWindowAddButton(const char* buttonName, int x, int y, int width, int height, ButtonFlags flags)
{
    (void)buttonName;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)flags;
    serverStubHeadlessOnce("scriptWindowAddButton");
    return false;
}

bool scriptWindowAddButtonGfx(const char* buttonName, char* pressedFileName, char* normalFileName, char* hoverFileName)
{
    (void)buttonName;
    (void)pressedFileName;
    (void)normalFileName;
    (void)hoverFileName;
    serverStubHeadlessOnce("scriptWindowAddButtonGfx");
    return false;
}

bool scriptWindowAddButtonProc(const char* buttonName, Program* program, int mouseEnterProc, int mouseExitProc, int mouseDownProc, int mouseUpProc)
{
    (void)buttonName;
    (void)program;
    (void)mouseEnterProc;
    (void)mouseExitProc;
    (void)mouseDownProc;
    (void)mouseUpProc;
    serverStubHeadlessOnce("scriptWindowAddButtonProc");
    return false;
}

bool scriptWindowAddButtonRightProc(const char* buttonName, Program* program, int rightMouseDownProc, int rightMouseUpProc)
{
    (void)buttonName;
    (void)program;
    (void)rightMouseDownProc;
    (void)rightMouseUpProc;
    serverStubHeadlessOnce("scriptWindowAddButtonRightProc");
    return false;
}

bool scriptWindowAddButtonText(const char* buttonName, const char* text)
{
    (void)buttonName;
    (void)text;
    serverStubHeadlessOnce("scriptWindowAddButtonText");
    return false;
}

void scriptWindowAddInputFunc(WindowInputHandler* handler)
{
    (void)handler;
}

bool scriptWindowAddRegionName(const char* regionName)
{
    (void)regionName;
    serverStubHeadlessOnce("scriptWindowAddRegionName");
    return false;
}

bool scriptWindowAddRegionPoint(int x, int y, bool a3)
{
    (void)x;
    (void)y;
    (void)a3;
    serverStubHeadlessOnce("scriptWindowAddRegionPoint");
    return false;
}

bool scriptWindowAddRegionProc(const char* regionName, Program* program, int a3, int a4, int a5, int a6)
{
    (void)regionName;
    (void)program;
    (void)a3;
    (void)a4;
    (void)a5;
    (void)a6;
    serverStubHeadlessOnce("scriptWindowAddRegionProc");
    return false;
}

bool scriptWindowAddRegionRightProc(const char* regionName, Program* program, int a3, int a4)
{
    (void)regionName;
    (void)program;
    (void)a3;
    (void)a4;
    serverStubHeadlessOnce("scriptWindowAddRegionRightProc");
    return false;
}

bool scriptWindowCheckRegionExists(const char* regionName)
{
    (void)regionName;
    serverStubHeadlessOnce("scriptWindowCheckRegionExists");
    return false;
}

int scriptWindowCreate(const char* windowName, int x, int y, int width, int height, ColorWithFlags color, WindowFlags flags)
{
    (void)windowName;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)color;
    (void)flags;
    serverStubHeadlessOnce("scriptWindowCreate");
    return -1;
}

bool scriptWindowDelete(const char* windowName)
{
    (void)windowName;
    serverStubHeadlessOnce("scriptWindowDelete");
    return false;
}

bool scriptWindowDeleteButton(const char* buttonName)
{
    (void)buttonName;
    serverStubHeadlessOnce("scriptWindowDeleteButton");
    return false;
}

bool scriptWindowDeleteRegion(const char* regionName)
{
    (void)regionName;
    serverStubHeadlessOnce("scriptWindowDeleteRegion");
    return false;
}

bool scriptWindowDisplay(char* fileName, int x, int y, int width, int height)
{
    (void)fileName;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    serverStubHeadlessOnce("scriptWindowDisplay");
    return false;
}

bool scriptWindowDraw()
{
    serverStubHeadlessOnce("scriptWindowDraw");
    return false;
}

void scriptWindowEndRegion()
{
    serverStubHeadlessOnce("scriptWindowEndRegion");
}

bool scriptWindowFill(float r, float g, float b)
{
    (void)r;
    (void)g;
    (void)b;
    serverStubHeadlessOnce("scriptWindowFill");
    return false;
}

bool scriptWindowFillRect(int x, int y, int width, int height, float r, float g, float b)
{
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)r;
    (void)g;
    (void)b;
    serverStubHeadlessOnce("scriptWindowFillRect");
    return false;
}

bool scriptWindowFormatMessage(char* string, int x, int y, int width, int height, TextAlignment textAlignment)
{
    (void)string;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)textAlignment;
    serverStubHeadlessOnce("scriptWindowFormatMessage");
    return false;
}

unsigned char*scriptWindowGetBuffer()
{
    serverStubHeadlessOnce("scriptWindowGetBuffer");
    return nullptr;
}

int scriptWindowGetWindow(int index)
{
    (void)index;
    serverStubHeadlessOnce("scriptWindowGetWindow");
    return -1;
}

bool scriptWindowGotoXY(int x, int y)
{
    (void)x;
    (void)y;
    serverStubHeadlessOnce("scriptWindowGotoXY");
    return false;
}

int scriptWindowHeight()
{
    serverStubHeadlessOnce("scriptWindowHeight");
    return 0;
}

bool scriptWindowHide()
{
    serverStubHeadlessOnce("scriptWindowHide");
    return false;
}

bool scriptWindowHideNamed(const char* name)
{
    (void)name;
    serverStubHeadlessOnce("scriptWindowHideNamed");
    return false;
}

int scriptWindowMoviePlaying()
{
    serverStubHeadlessOnce("scriptWindowMoviePlaying");
    return 0;
}

int scriptWindowOutput(const char* string)
{
    (void)string;
    serverStubHeadlessOnce("scriptWindowOutput");
    return 0;
}

bool scriptWindowPlayMovie(char* filePath)
{
    (void)filePath;
    serverStubHeadlessOnce("scriptWindowPlayMovie");
    return false;
}

bool scriptWindowPlayMovieRect(char* filePath, int x, int y, int w, int h)
{
    (void)filePath;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    serverStubHeadlessOnce("scriptWindowPlayMovieRect");
    return false;
}

bool scriptWindowPrintRect(char* string, int wrapWidth, TextAlignment textAlignment)
{
    (void)string;
    (void)wrapWidth;
    (void)textAlignment;
    serverStubHeadlessOnce("scriptWindowPrintRect");
    return false;
}

int scriptWindowPush(const char* windowName)
{
    (void)windowName;
    serverStubHeadlessOnce("scriptWindowPush");
    return 0;
}

bool scriptWindowRefreshRegions()
{
    serverStubHeadlessOnce("scriptWindowRefreshRegions");
    return false;
}

int scriptWindowResize(const char* windowName, int x, int y, int width, int height)
{
    (void)windowName;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    serverStubHeadlessOnce("scriptWindowResize");
    return 0;
}

int scriptWindowScale(const char* windowName, int x, int y, int width, int height)
{
    (void)windowName;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    serverStubHeadlessOnce("scriptWindowScale");
    return 0;
}

bool scriptWindowSelectId(int index)
{
    (void)index;
    serverStubHeadlessOnce("scriptWindowSelectId");
    return false;
}

bool scriptWindowSetButtonFlag(const char* buttonName, int value)
{
    (void)buttonName;
    (void)value;
    serverStubHeadlessOnce("scriptWindowSetButtonFlag");
    return false;
}

bool scriptWindowSetFlag(int windowId, WindowFlags bitFlag, bool enabled)
{
    (void)windowId;
    (void)bitFlag;
    (void)enabled;
    serverStubHeadlessOnce("scriptWindowSetFlag");
    return false;
}

int scriptWindowSetHighlightColor(float r, float g, float b)
{
    (void)r;
    (void)g;
    (void)b;
    serverStubHeadlessOnce("scriptWindowSetHighlightColor");
    return 0;
}

bool scriptWindowSetMovieFlags(MovieFlags flags)
{
    (void)flags;
    serverStubHeadlessOnce("scriptWindowSetMovieFlags");
    return false;
}

bool scriptWindowSetNamedFlag(const char* name, WindowFlags bitFlag, bool enabled)
{
    (void)name;
    (void)bitFlag;
    (void)enabled;
    serverStubHeadlessOnce("scriptWindowSetNamedFlag");
    return false;
}

bool scriptWindowSetRegionFlag(const char* regionName, int value)
{
    (void)regionName;
    (void)value;
    serverStubHeadlessOnce("scriptWindowSetRegionFlag");
    return false;
}

int scriptWindowSetTextColor(float r, float g, float b)
{
    (void)r;
    (void)g;
    (void)b;
    serverStubHeadlessOnce("scriptWindowSetTextColor");
    return 0;
}

int scriptWindowSetTextFlags(DrawTextFlags flags)
{
    (void)flags;
    serverStubHeadlessOnce("scriptWindowSetTextFlags");
    return 0;
}

bool scriptWindowShow()
{
    serverStubHeadlessOnce("scriptWindowShow");
    return false;
}

bool scriptWindowShowNamed(const char* name)
{
    (void)name;
    serverStubHeadlessOnce("scriptWindowShowNamed");
    return false;
}

bool scriptWindowStartRegion(int initialCapacity)
{
    (void)initialCapacity;
    serverStubHeadlessOnce("scriptWindowStartRegion");
    return false;
}

void scriptWindowStopMovie()
{
    serverStubHeadlessOnce("scriptWindowStopMovie");
}

void scriptWindowUpdateAll()
{

}

int scriptWindowWidth()
{
    serverStubHeadlessOnce("scriptWindowWidth");
    return 0;
}

bool sfall_kb_is_key_pressed(int key)
{
    (void)key;
    serverStubHeadlessOnce("sfall_kb_is_key_pressed");
    return false;
}

void sfall_kb_press_key(int key)
{
    (void)key;
    serverStubHeadlessOnce("sfall_kb_press_key");
}

int showDialogBox(const char* title, const char** body, int bodyLength, int x, int y, ColorWithFlags titleColor, const char* secondaryButtonText, ColorWithFlags bodyColor, DialogBoxOptions flags)
{
    (void)title;
    (void)body;
    (void)bodyLength;
    (void)x;
    (void)y;
    (void)titleColor;
    (void)secondaryButtonText;
    (void)bodyColor;
    (void)flags;
    serverStubHeadlessOnce("showDialogBox");
    return 0;
}

bool showMessageBox(const char* str)
{
    (void)str;
    serverStubHeadlessOnce("showMessageBox");
    return false;
}

int skilldexGetWindow()
{
    serverStubHeadlessOnce("skilldexGetWindow");
    return 0;
}

Sound*soundAllocate(SoundType type, SoundFlags soundFlags)
{
    (void)type;
    (void)soundFlags;
    serverStubHeadlessOnce("soundAllocate");
    return nullptr;
}

const char*soundGetErrorDescription(SoundError err)
{
    (void)err;
    return "no sound on a dedicated server";
}

bool soundIsType(Sound* sound, SoundType type)
{
    (void)sound;
    (void)type;
    serverStubHeadlessOnce("soundIsType");
    return false;
}

int speechIsEnabled()
{
    return 0;
}

int speechLoad(const char* fileName, GameSoundReadLimitMode readLimitMode, GameSoundStorageType storageType, GameSoundLoopingMode loopingMode)
{
    (void)fileName;
    (void)readLimitMode;
    (void)storageType;
    (void)loopingMode;
    serverStubHeadlessOnce("speechLoad");
    return -1;
}

void tileRefreshGame(Rect* rect, MapElevation elevation)
{
    serverStubAbort("tileRefreshGame");
}

void tileRefreshMapper(Rect* rect, MapElevation elevation)
{
    serverStubAbort("tileRefreshMapper");
}

void tileRenderFloor(const TileFrmId& frmId, int x, int y, Rect* rect)
{
    (void)frmId;
    (void)x;
    (void)y;
    (void)rect;
}

void tileWindowRefreshRect(Rect* rect, MapElevation elevation)
{
    (void)rect;
    (void)elevation;
}

void tile_hires_stencil_init()
{

}

void tile_hires_stencil_on_center_tile_or_elevation_change()
{

}

void tile_hires_stencil_on_map_load()
{

}

void touch_set_pan_mode(const bool value)
{
    (void)value;
}

void touch_set_touchscreen_mode(const bool value)
{
    (void)value;
}

int windowCreate(int x, int y, int width, int height, ColorWithFlags color, WindowFlags flags)
{
    serverStubAbort("windowCreate");
}

void windowDrawText(int win, const char* str, int maxWidth, int x, int y, ColorWithFlags color)
{
    serverStubAbort("windowDrawText");
}

void windowFill(int win, int x, int y, int width, int height, ColorWithFlags color)
{
    (void)win;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)color;
    serverStubHeadlessOnce("windowFill");
}

Buffer2D windowGetBuffer2D(int win)
{
    (void)win;
    serverStubHeadlessOnce("windowGetBuffer2D");
    return {};
}

Window*windowGetWindow(int win)
{
    (void)win;
    serverStubHeadlessOnce("windowGetWindow");
    return nullptr;
}

int windowGetXres()
{
    return kHeadlessScreenWidth;
}

int windowGetYres()
{
    return kHeadlessScreenHeight;
}

// ►► A script can ask for each of these, whatever screen it believes is up: Fallout Et Tu's
// timer draws on the Pip-Boy while a player rests. There is no window here, and what to do
// without one is every caller's own business; it is never a reason to stop everybody's game.
char* _colorError() { serverStubHeadlessOnce("_colorError"); static char none[] = ""; return none; }
int _dialogGetDialogDepth() { serverStubHeadlessOnce("_dialogGetDialogDepth"); return 0; }
int _dialogGetExitPoint() { serverStubHeadlessOnce("_dialogGetExitPoint"); return 0; }
int _dialogGetMediaFlag() { serverStubHeadlessOnce("_dialogGetMediaFlag"); return 0; }
int _dialogGotoReply(const char* a1) { serverStubHeadlessOnce("_dialogGotoReply"); return 0; }
int _dialogOption(const char* a1, const char* a2) { serverStubHeadlessOnce("_dialogOption"); return 0; }
int _dialogOptionProc(const char* a1, int a2) { serverStubHeadlessOnce("_dialogOptionProc"); return 0; }
int _dialogReply(const char* a1, const char* a2) { serverStubHeadlessOnce("_dialogReply"); return 0; }
int _dialogRestart() { serverStubHeadlessOnce("_dialogRestart"); return 0; }
int _dialogSetOptionFlags(int flags) { serverStubHeadlessOnce("_dialogSetOptionFlags"); return 0; }
int _dialogSetScrollDown(int a1, int a2, char* a3, char* a4, char* a5, char* a6, int a7) { serverStubHeadlessOnce("_dialogSetScrollDown"); return 0; }
int _dialogSetScrollUp(int a1, int a2, char* a3, char* a4, char* a5, char* a6, int a7) { serverStubHeadlessOnce("_dialogSetScrollUp"); return 0; }
int _dialogStart(Program* a1) { serverStubHeadlessOnce("_dialogStart"); return 0; }
int _dialogToggleMediaFlag(int a1) { serverStubHeadlessOnce("_dialogToggleMediaFlag"); return 0; }
void _fillBuf3x3(unsigned char* src, int srcWidth, int srcHeight, unsigned char* dest, int destWidth, int destHeight) { serverStubHeadlessOnce("_fillBuf3x3"); }
unsigned char* _getSystemPalette() { serverStubHeadlessOnce("_getSystemPalette"); static unsigned char black[768]; return black; }
int _popWindow() { serverStubHeadlessOnce("_popWindow"); return 0; }
void _setSystemPalette(unsigned char* palette) { serverStubHeadlessOnce("_setSystemPalette"); }
bool colorPaletteLoad(const char* path) { serverStubHeadlessOnce("colorPaletteLoad"); return false; }
bool cursorIsHidden() { serverStubHeadlessOnce("cursorIsHidden"); return false; }
int dialogSetBorder(int a1, int a2) { serverStubHeadlessOnce("dialogSetBorder"); return 0; }
int dialogSetOptionSpacing(int value) { serverStubHeadlessOnce("dialogSetOptionSpacing"); return 0; }
void interfaceRenderArmorClass(bool animate) { serverStubHeadlessOnce("interfaceRenderArmorClass"); }
bool mouseManagerSetMouseShape(char* fileName, int a2, int a3) { serverStubHeadlessOnce("mouseManagerSetMouseShape"); return false; }
SoundError soundDelete(Sound* sound) { serverStubHeadlessOnce("soundDelete"); return SOUND_NOT_INITIALIZED; }
bool soundIsPlaying(Sound* sound) { serverStubHeadlessOnce("soundIsPlaying"); return false; }
SoundError soundLoad(Sound* sound, char* filePath) { serverStubHeadlessOnce("soundLoad"); return SOUND_NOT_INITIALIZED; }
SoundError soundPause(Sound* sound) { serverStubHeadlessOnce("soundPause"); return SOUND_NOT_INITIALIZED; }
SoundError soundPlay(Sound* sound) { serverStubHeadlessOnce("soundPlay"); return SOUND_NOT_INITIALIZED; }
SoundError soundResume(Sound* sound) { serverStubHeadlessOnce("soundResume"); return SOUND_NOT_INITIALIZED; }
SoundError soundSetCallback(Sound* sound, SoundCallback* callback, void* userData) { serverStubHeadlessOnce("soundSetCallback"); return SOUND_NOT_INITIALIZED; }
SoundError soundSetChannels(Sound* sound, int channels) { serverStubHeadlessOnce("soundSetChannels"); return SOUND_NOT_INITIALIZED; }
SoundError soundSetLooping(Sound* sound, int loops) { serverStubHeadlessOnce("soundSetLooping"); return SOUND_NOT_INITIALIZED; }
SoundError soundStop(Sound* sound) { serverStubHeadlessOnce("soundStop"); return SOUND_NOT_INITIALIZED; }
unsigned char* windowGetBuffer(int win) { serverStubHeadlessOnce("windowGetBuffer"); return nullptr; }
int windowGetHeight(int win) { serverStubHeadlessOnce("windowGetHeight"); return -1; }
int windowGetRect(int win, Rect* rect) { serverStubHeadlessOnce("windowGetRect"); return -1; }
int windowGetWidth(int win) { serverStubHeadlessOnce("windowGetWidth"); return -1; }
void windowRefresh(int win) { serverStubHeadlessOnce("windowRefresh"); }
void windowRefreshRect(int win, const Rect* rect) { serverStubHeadlessOnce("windowRefreshRect"); }
int windowSetFont(int a1) { serverStubHeadlessOnce("windowSetFont"); return 0; }

} // namespace fallout

// ---- global-namespace symbols ----
// delay_ms: dialog ticker throttle (game_dialog gameDialogTicker); render-only, unreachable headless.
void delay_ms(int ms) { (void)ms; fallout::serverStubAbort("delay_ms"); }
// ---- sfall keyboard helpers live in the GLOBAL namespace ----
// HEADLESS-SAFE (sfall `key_pressed`): no keyboard attached to a server.
// HEADLESS-SAFE (sfall `tap_key`): nothing to type into.
// No keyboard on a server: every key reads as up.
extern "C" const Uint8* SDLCALL SDL_GetKeyboardState(int* numkeys)
{
    static const Uint8 kNoKeys[SDL_NUM_SCANCODES] = {};
    if (numkeys != nullptr) *numkeys = SDL_NUM_SCANCODES;
    return kNoKeys;
}
