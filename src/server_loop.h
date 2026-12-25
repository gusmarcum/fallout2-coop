#ifndef FALLOUT_SERVER_LOOP_H_
#define FALLOUT_SERVER_LOOP_H_

#include <functional>

namespace fallout {

struct Object;

// Fixed-timestep headless simulation loop (SERVER_LOOP_DESIGN.md). This is the
// keystone that decouples the sim from animation/render/frame timing and
// dissolves the four timing couplings that defeated the instant-animation
// retrofit into the frame-driven probe loop (see REWRITE_PLAN Phase 2 status).
//
// Activation is INTERLOCKED and done as a coherent whole (the pieces are
// mutually load-bearing — each partial step breaks on its own):
//   * sim_clock feeds tickersExecute (input.cc) when serverLoopActive() — sim
//     time = tick count * kServerTickDelta, no longer getTicks() call-count;
//   * NullPresenter installed (the deadlocking HUD end-button loops become
//     no-ops), InstantAnimationScheduler installed (animations drain per pump);
//   * gameMoviePlay is guarded headless (marks seen, skips playback);
//   * combat_ui's _combat_input/_combat_turn_run take the server branch
//     (auto-end-turn, pump w/o render/throttle).
// serverRun() owns installing/restoring the presenter + scheduler + clock and
// the active flag; the caller supplies the per-tick intent drain.

// True while serverRun() is executing. Read by the interlocked seams
// (input.cc clock feed, combat_ui.cc combat driver, game_movie.cc guard) to
// select server behavior; false everywhere else (the client is unaffected).
bool serverLoopActive();

// True for the whole duration of a headless probe run — BOTH the legacy
// F2_PROBE_ACTIONS pump and the F2_SERVER_LOOP tick loop (serverLoopActive() is
// the narrower subset, true only inside serverRun()). Modal UI drivers that
// have no headless backing for their window/render/real-time pacing — e.g. the
// pipboy rest loop, which would draw to a never-created window — gate that
// pacing on this so the real modal loop's SIM runs on either probe path while
// the UI is skipped. Set once at probe entry (main.cc); always false in the
// real client, so the client is unaffected.
bool headlessProbeActive();

// ►► IS A CO-OP FEATURE ENABLED? Features are ON BY DEFAULT — a normal dedicated-server
// launch should need no env vars to get combat presentation, recorded animation, smooth
// walking, live dialogue, travel or cutscenes. Those are BASIC BEHAVIOUR, not experiments,
// and requiring six opt-ins to reach a playable server was backwards (owner ruling
// 2026-07-25: "goldens should be forcing feature disabling, not server typical launch").
//
// Resolution order:
//   `F2_X=0`            -> OFF. The explicit kill switch, matching the numeric form
//                          serverActionGateEnabled() already used.
//   `F2_X=<anything>`    -> ON, explicitly.
//   unset, on a SERVER   -> ON. The point of this function.
//   unset, under the
//   HEADLESS PROBE       -> OFF. The probe is the vanilla-baseline oracle: it exists to
//                          reproduce single-player deterministically, so anything that
//                          changes sim or presentation behaviour must be opt-IN there.
//                          This is how the goldens "force disabling" — once, here, rather
//                          than as six env vars repeated across forty harness invocations.
//                          A golden that WANTS a feature still sets it explicitly.
//
// Read the result through a `static` initializer at each call site as the existing gates
// do: these are launch-time switches, never live inputs.
bool serverFeatureEnabled(const char* name);
void headlessProbeSetActive(bool active);

// True only inside a REAL dedicated-server run (f2_server), i.e. the server loop
// minus the headless golden probe, which drives the same loop out of
// fallout2-ce's mainHeadlessProbe.
//
// ►► Use this — NOT serverLoopActive() — for rules that exist because a server
// HOSTS OTHER PLAYERS, as opposed to rules about how the sim is driven. The
// motivating case is the player-death survival rule (MP_PROPOSAL.md Ch 9): a
// dedicated server must never terminate because a player died, but the golden
// probe is not a dedicated server — it is a single-player sim harness whose
// pinned traces legitimately END when the dude dies, exactly as vanilla does.
// Gating that rule on serverLoopActive() suppressed the vanilla endgame in the
// probe too, which silently extended four combat goldens by thousands of ticks
// of post-death AI (measured: arvillag_restfight/gunfight/aimshot +
// klatoxcv_combat, the four whose dude reaches hp=0).
bool serverDedicatedActive();

// Run one server tick (SERVER_LOOP_DESIGN.md §1 ordered steps):
//   (1) intentsDrain(tick) — apply this tick's scheduled intents by calling
//       core entry points directly (no key/mouse events);
//   (2) simClockAdvance(kServerTickDelta);
//   (3) _process_bk() — tickers (scripts/timed-events, object animation w/ the
//       instant scheduler draining to completion, dude fidget);
//   (4) scriptsHandleRequests() — combat entry / map switch requests;
//   (5) mapHandleTransition().
// Reusing _process_bk (vs an explicit call list) preserves the exact intra-pump
// order the RNG stream depends on.
//
// advanceSim=false FREEZES the simulation for this beat: intentsDrain STILL runs
// (so a persistent server with no players can still accept a connection and log a
// player in — the thing that un-freezes it), but steps (2)-(5) and the frame emit
// are skipped, so the game clock, scripts, NPCs and the object-id budget do not
// advance while nobody is watching. Used by the keepalive dedicated server when the
// last client leaves; the default (true) is every existing caller unchanged.
void serverTick(int tick, const std::function<void(int)>& intentsDrain, bool advanceSim = true);

// Bridge f2_server-only control-plane state into f2_core: the resumable-combat
// turn barrier (combat.cc, core) must know whether a wire client currently holds
// the control claim, but server_control.cc is not linked into the client/probe.
// f2_server installs the query at boot; unset (client/probe/goldens) → no
// claimant, so the barrier never waits on a connection that cannot exist.
void serverSetClaimantQuery(bool (*query)());

// Install the player-initiated combat-start latch consumer (server_control.cc's
// serverControlConsumePendingCombatStart). Null on every non-server path. Called
// once by server_main alongside serverSetClaimantQuery.
void serverSetCombatStartConsumer(int (*consumer)());
bool serverClaimantConnected();

// Which session controls the player actor in `slot`, or 0 when unbound (and
// always 0 where no control plane is installed). Installed by f2_server;
// consumed by the roster emit and, from M3, by the per-actor combat turn
// barrier (MP_PROPOSAL.md Ch 6.1/8.3).
void serverSetSlotSessionQuery(int (*query)(int slot));
int serverSessionForSlot(int slot);

// ►► Install the server-authored HOLODISK announcer, called from serverEmitBaseline so
// custom disks re-announce on join / rebaseline / map change (which is what lets them
// skip persistence — see pipboy.h). A HOOK rather than a direct call because the builder
// needs f2_server-only state (the display name, the platform, the crew) and this TU is
// f2_core: core must not name an f2_server symbol at link time (the P5 stub rule).
// Unset on single-player and every golden, so the emit does not exist there.
void serverSetHolodiskAnnouncer(std::function<void()> announcer);
// Installed by f2_server: (re)sends worldmap knowledge with every baseline.
void serverSetWorldmapBaseline(std::function<void()> emitter);
void serverSetWorldmapBeat(std::function<void()> emitter);

// Install the in-combat interaction executor (server_control.cc's
// serverControlRunCombatInteract). Same bridge idiom as the queries above, and
// needed for the same reason: the combat pump lives in f2_core (combat_drain.cc)
// while the interaction verbs, their target re-resolution and their outcome
// bodies live in the f2_server-only control plane. Null everywhere else, where
// a COMBAT_INTENT_INTERACT cannot exist in the first place — nothing but the
// wire produces one — so the runner reporting "did nothing" is the honest answer
// rather than a silently skipped action.
void serverSetCombatInteractRunner(bool (*runner)(Object* actor, int verb, int targetNetId, int arg));
bool serverRunCombatInteract(Object* actor, int verb, int targetNetId, int arg);

// Does `slot` currently hold an open in-combat inventory screen? Installed by
// f2_server (serverControlInventorySessionOpen); false everywhere else.
//
// The turn machine needs this because vanilla's answer to "the player is in
// their pack" is to BLOCK THE ENTIRE GAME LOOP, which a server with N players
// cannot do. What it can do is refuse to end that one actor's turn while the
// screen is up: spending your last AP to open the inventory would otherwise trip
// the out-of-AP auto-end and hand your turn away while you were still standing
// in the screen, with the fight moving on behind it. The idle deadline remains
// the cap, so an abandoned screen cannot stall the fight forever.
void serverSetSlotModalQuery(bool (*query)(int slot));
bool serverSlotInModal(int slot);

// Broadcast the player-actor roster. Called at every baseline tail; the control
// plane also calls it whenever a claim is granted or released so viewers can
// re-derive which actor is theirs without waiting for a rebaseline.
void serverEmitPlayerRoster();

// Resumable-combat idle-deadline pacing (COMBAT_CLIENT_DESIGN.md §6 S6). The AI turns
// that precede the player's turn are dispatched in a burst the client still has to
// ANIMATE before the human even sees their turn, so a flat idle deadline can time the
// player out before their turn is on screen. The emit path (server_anim move stamp +
// combat attackResult) accumulates an estimate of that AI-only presentation backlog in
// sim-ms; the player barrier TAKES (reads + clears) it at turn-begin and adds it on top
// of the flat human budget. Only non-player actions accumulate (the player's own moves/
// attacks are already on screen), so a take at the player's turn-begin is exactly the
// backlog since their last turn. No-op off the resumable path (nothing accumulates, the
// value is never read) → goldens byte-identical.
void serverAddPresentationCostMs(unsigned int ms);
unsigned int serverTakePresentationCostMs();

// STEP 5 mid-stream join: ask the loop to re-walk netIds and broadcast a fresh
// blob + baseline to ALL clients at the end of the current beat (C.4 — the walk
// resets the whole-stream netId domain, so everyone must resync, not just the
// joiner). Coalesces: N joins in one beat = one rebaseline.
void serverRequestRebaseline();
// Installed by f2_server: while it answers true a requested rebaseline waits (a new world
// closes the screens of two players who are trading).
void serverSetRebaselineHold(bool (*hold)());

// Install the interlocked server-loop state, run `ticks` server ticks, then
// restore the previous presenter/scheduler. `intentsDrain` may be empty.
void serverRun(int ticks, const std::function<void(int)>& intentsDrain);

// Open-ended "serve" loop — the dedicated-server shape (P5-A, [[p5-server-plan]]).
// Unlike serverRun's fixed tick count, this drains beats until the caller's
// `keepServing(tick)` predicate returns false: the seam a real networked server
// fills with "until a shutdown command arrives / no clients remain". v1 has no
// I/O, so the caller supplies BOTH the per-beat command drain and the stop
// condition (e.g. "the game hasn't requested quit, and a safety tick cap hasn't
// been hit"). Installs/restores the SAME interlocked state as serverRun; the
// predicate is evaluated AFTER each beat's serverTick so at least one beat runs.
// simGate (optional): asked each beat AFTER intentsDrain and before the sim — return
// false to FREEZE the sim that beat (the drain has run, and a viewer that connected is
// still sent its join snapshot; see serverTick's advanceSim). The keepalive dedicated
// server passes "is anybody bound to a body", so a server nobody is playing on idles
// frozen instead of ticking the world with nobody at the controls. Null = always
// advance (every pre-keepalive caller unchanged).
void serverServe(const std::function<void(int)>& intentsDrain,
    const std::function<bool(int)>& keepServing,
    const std::function<bool()>& simGate = nullptr);

// ── THE SCRIPTED INPUT LOCK (game_ui_disable/game_ui_enable) ──────────────────
// Vanilla keeps ONE boolean for "the player's controls are locked", and BOTH the
// scripts and the engine flip it: a script's game_ui_disable sets it, and the engine
// clears it when the thing the script kicked off finishes — actionExplode's tail,
// combat ending, a dialog closing. Six shipped scripts rely on exactly that and never
// call game_ui_enable at all (CIMine, the Navarro minefield, is one — bugs/016).
//
// Splitting that boolean across the wire is what broke them: the SCRIPT's set was sent
// to the viewer while the ENGINE's clear ran on the server, where gameUiDisable and
// gameUiEnable were no-ops, so the lock leaked and the player never got their controls
// back. This is the one place the flag lives now, and it puts both edges on the wire.
//
// EDGE-TRIGGERED, exactly like vanilla's own `if (!gGameUiDisabled)` guards: a second
// lock while locked emits nothing, so actionExplode's own gameUiDisable(1) on top of a
// script's lock stays silent and its closing gameUiEnable() is the edge that frees you.
//
// The ADDRESSEE is remembered from the lock and NOT re-derived at unlock time. The
// mine's explosion is queued by the script and drained a beat later by the server's own
// tick, outside the walking player's scope, so asking "who is acting now" when the
// unlock comes would credit the host and leave whoever actually stepped on it locked.
void serverUiLockSet(bool locked, int actorNetId);

// A scene the whole party watches: everybody's controls are locked, and the server
// refuses orders until the scene's script gives the controls back, the map changes, or
// two minutes have passed.
void serverPartySceneBegin();
bool serverPartySceneActive();

// True while a scripted input lock is outstanding (vanilla's gameUiIsDisabled).
bool serverUiLockActive();

} // namespace fallout

#endif /* FALLOUT_SERVER_LOOP_H_ */
