#include "wire_defs.h"
#include "coop_data.h"
#include "server_loop.h"

#include <climits> // INT_MAX — an absent damage cap, see the CombatStartData note below
#include <cstring>

#include <functional>

#include <cstdlib>
#include <vector>

#include "animation_scheduler.h"
#include "db.h"
#include "barter_intent.h"
#include "script_settings.h"
#include "sfall_global_scripts.h"
#include "worldmap_intent.h"
#include "client_net.h" // clientViewerActive/SetActive — core-reachable role flag
#include "combat.h"
#include "combat_intent.h"
#include "critter.h" // critterIsDead — cstart dead-actor guard
#include "dialog_intent.h"
#include "game.h" // GameMode — cstart modal-state guard
#include "game_movie.h" // gameMoviesSeenData/MOVIE_COUNT — co-op movie-seen world-state sync
#include "input.h"
#include "invariants.h"
#include "inventory.h" // stealSessionTarget
#include "map.h"
#include "object_delta.h"
#include "player_sheet.h"
#include "presenter.h"
#include "presenter_narrate.h"
#include "presenter_network.h"
#include "proto.h" // protoPlayerActorsUpdateLook — co-op vault-suit re-derive
#include "scripts.h"
#include "server_players.h"
#include "sim_clock.h"
#include "game_dialog.h"
#include "script_request_handler.h"
#include "worldmap.h" // wmMapMusicStart — baseline music re-announce
#include "object.h"
#include "party_member.h" // objectIsPartyMember — companions ride the baseline (§C domain)
#include "tile.h" // tileDistanceBetween — F2_TRACE_PARTY heartbeat roster line

namespace fallout {

// See server_loop.h for the activation contract.

// Set for the duration of a server loop (serverRun() or serverServe(), via the
// shared serverInstall()/serverRestore()); the interlocked seams branch on it.
static bool gServerLoopActive = false;

bool serverLoopActive()
{
    return gServerLoopActive;
}

// The scripted input lock. See server_loop.h for why this exists and why the
// addressee is remembered rather than re-derived.
static bool gUiLocked = false;
static int gUiLockedForNetId = 0;

// A scene the whole party watches (Horrigan's, issue 48): the lock is everyone's, and
// the server turns down orders while it lasts. Bounded, so a scene that never says it
// is over cannot hold the party for good.
static bool gPartyScene = false;
static unsigned int gPartySceneSinceMs = 0;
static constexpr unsigned int kPartySceneMaxMs = 120000;

void serverPartySceneBegin()
{
    // The scene's own script takes the lock from inside the map load, for the one player
    // it is running for, and nothing is sent during a load. So the lock is taken over
    // here for everyone and said again, held already or not.
    gUiLocked = true;
    gUiLockedForNetId = 0;
    gPartyScene = true;
    gPartySceneSinceMs = getTicks();
    if (getenv("F2_TRACE_WORLD") != nullptr) {
        fprintf(stderr, "[world] input lock TAKEN for the whole party\n");
    }
    presenter()->screenInputLock(true, 0);
}

bool serverPartySceneActive()
{
    if (gPartyScene && getTicksSince(gPartySceneSinceMs) > kPartySceneMaxMs) {
        serverUiLockSet(false, 0);
    }
    return gPartyScene;
}

void serverUiLockSet(bool locked, int actorNetId)
{
    if (locked) {
        if (gUiLocked) {
            return; // already held: vanilla's own guard emits nothing here either
        }
        gUiLocked = true;
        gUiLockedForNetId = actorNetId;
        if (getenv("F2_TRACE_WORLD") != nullptr) {
            fprintf(stderr, "[world] input lock TAKEN for netId=%d\n", actorNetId);
        }
        presenter()->screenInputLock(true, actorNetId);
        return;
    }

    if (!gUiLocked) {
        return;
    }
    gUiLocked = false;
    gPartyScene = false;
    int owner = gUiLockedForNetId;
    gUiLockedForNetId = 0;
    if (getenv("F2_TRACE_WORLD") != nullptr) {
        fprintf(stderr, "[world] input lock RELEASED for netId=%d\n", owner);
    }
    presenter()->screenInputLock(false, owner);
}

bool serverUiLockActive()
{
    return gUiLocked;
}

// The client-viewer counterpart of the loop flag: set once for the lifetime of a
// network viewer process (mainClientViewer, main.cc). It lives HERE, in f2_core,
// not in client-only client_net.cc, because core code branches on it too — e.g.
// object.cc's combat-mirror guards (COMBAT_CLIENT_DESIGN.md §5.1), which the
// server build links. Declared in client_net.h. Always false on server/probe
// paths (never set there), so those seams keep their original behavior.
static bool gClientViewerActive = false;

void clientViewerSetActive(bool active)
{
    gClientViewerActive = active;
}

bool clientViewerActive()
{
    return gClientViewerActive;
}

// The same question, answerable from the first line of main: the flag above only
// goes up when the viewer loop starts, which is after game init has already run.
// A process started with F2_CLIENT_CONNECT never becomes anything but a viewer
// (main.cc), so the environment is the answer.
bool clientViewerRequested()
{
    static const bool requested = getenv("F2_CLIENT_CONNECT") != nullptr;
    return requested;
}

// Control-plane claim query, installed by f2_server (server_control.cc). Null on
// every client/probe/golden path → serverClaimantConnected() reports false.
static bool (*gClaimantQuery)() = nullptr;

void serverSetClaimantQuery(bool (*query)())
{
    gClaimantQuery = query;
}

bool serverClaimantConnected()
{
    return gClaimantQuery != nullptr && gClaimantQuery();
}

// Per-slot binding query, installed by f2_server (server_control.cc). Same
// bridge idiom as the claim query above — f2_core cannot call into the control
// plane directly, so it reads bindings through a pointer that is null on every
// client/probe/golden path (→ every slot reports UNBOUND, sessionId 0, which is
// the honest answer when there is no control plane at all).
static int (*gSlotSessionQuery)(int slot) = nullptr;

void serverSetSlotSessionQuery(int (*query)(int slot))
{
    gSlotSessionQuery = query;
}

int serverSessionForSlot(int slot)
{
    return gSlotSessionQuery != nullptr ? gSlotSessionQuery(slot) : 0;
}

// In-combat interaction executor, installed by f2_server (server_control.cc).
static bool (*gCombatInteractRunner)(Object*, int, int, int) = nullptr;

void serverSetCombatInteractRunner(bool (*runner)(Object* actor, int verb, int targetNetId, int arg))
{
    gCombatInteractRunner = runner;
}

bool serverRunCombatInteract(Object* actor, int verb, int targetNetId, int arg)
{
    return gCombatInteractRunner != nullptr
        ? gCombatInteractRunner(actor, verb, targetNetId, arg)
        : false;
}

// Open-inventory-screen query, installed by f2_server (server_control.cc).
static bool (*gSlotModalQuery)(int slot) = nullptr;

void serverSetSlotModalQuery(bool (*query)(int slot))
{
    gSlotModalQuery = query;
}

bool serverSlotInModal(int slot)
{
    return gSlotModalQuery != nullptr && gSlotModalQuery(slot);
}

// Player-initiated combat-start latch consumer, installed by f2_server
// (server_control.cc, fed by the cstart verb). Same bridge idiom as the claim
// query: server_control.cc is f2_server-only, so f2_core reaches it through a
// pointer that is null on every client/probe/golden path (→ no combat-start).
static int (*gCombatStartConsumer)() = nullptr;

void serverSetCombatStartConsumer(int (*consumer)())
{
    gCombatStartConsumer = consumer;
}

// Registry slot of the player asking to start a fight this beat, or -1 for none.
static int serverConsumePendingCombatStart()
{
    return gCombatStartConsumer != nullptr ? gCombatStartConsumer() : -1;
}

// Estimated AI-only combat presentation backlog in sim-ms, accumulated by the emit
// path (server_loop.h contract). Never read outside the resumable player barrier.
static unsigned int gPresentationCostMs = 0;

void serverAddPresentationCostMs(unsigned int ms)
{
    gPresentationCostMs += ms;
}

unsigned int serverTakePresentationCostMs()
{
    unsigned int v = gPresentationCostMs;
    gPresentationCostMs = 0;
    return v;
}

// Set once at probe entry (main.cc mainHeadlessProbe); never cleared for the
// life of the process. See server_loop.h for the contract.
static bool gHeadlessProbeActive = false;

bool headlessProbeActive()
{
    return gHeadlessProbeActive;
}

bool serverFeatureEnabled(const char* name)
{
    const char* value = getenv(name);
    if (value != nullptr) {
        return strcmp(value, "0") != 0;
    }
    return !headlessProbeActive();
}

bool serverDedicatedActive()
{
    return serverLoopActive() && !headlessProbeActive();
}

void headlessProbeSetActive(bool active)
{
    gHeadlessProbeActive = active;
}

// The map-load generation the last baseline described. 0 = none emitted yet
// (mapGetLoadGeneration is >=1 once any map has loaded).
//
// Generation, NOT map index (map.h): re-entering the SAME map tears down and
// rebuilds every object — with netId 0 — while the index stays put, so an
// index-equality check silently skips the rebaseline the wire depends on.
// Measured on a same-index re-entry without this: matched=2 not_in_dump=2864.
static unsigned int gBaselineGeneration = 0;

// crc32 (IEEE 802.3, reflected) over the join blob — a fail-loud wire guard (§2).
// Table-free bitwise form; the blob is emitted at most once per baseline, so speed
// is irrelevant.
static unsigned int joinBlobCrc32(const unsigned char* data, int length)
{
    unsigned int crc = 0xFFFFFFFFu;
    for (int i = 0; i < length; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            unsigned int mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

// The party's kills by creature type. No object or sheet carries them, so they are
// said outright: with every baseline, and again when one changes.
static void ifaceTagsEmit(bool always)
{
    static unsigned int sent[kCoopTagSlots];
    if (always || memcmp(sent, gCoopIfaceTags, sizeof(sent)) != 0) {
        memcpy(sent, gCoopIfaceTags, sizeof(sent));
        presenter()->ifaceTags(gCoopIfaceTags, kCoopTagSlots);
    }
}

static void killCountsEmit(bool always)
{
    static int sent[KILL_TYPE_DEFAULT_COUNT];
    int counts[KILL_TYPE_DEFAULT_COUNT];
    bool changed = always;
    for (int type = 0; type < KILL_TYPE_DEFAULT_COUNT; type++) {
        counts[type] = killsGetByType(static_cast<KillType>(type));
        changed = changed || counts[type] != sent[type];
    }
    if (changed) {
        memcpy(sent, counts, sizeof(sent));
        presenter()->killCounts(counts, KILL_TYPE_DEFAULT_COUNT);
    }
}

// STEP-4 join blob (CLIENT_JOIN_DESIGN.md §B/§2): serialize the live map+dude via
// the save pipeline and stream it (BLOB_BEGIN/CHUNK/END) so a joining viewer loads
// it and becomes fully present. Skipped entirely unless the presenter wants it
// (null/narrate return false) → every golden path is inert. Runs from
// serverEmitBaseline, AFTER objectDeltaReset has (re)assigned the netIds, so the
// walk the client reproshapes matches this blob's object set (§C).
static void serverEmitJoinBlob()
{
    if (!presenter()->wantsSnapshotBlob()) {
        return;
    }


    // mapSaveToStream stamps the saved bit and _map_save_file rewrites darkness /
    // elevation flags / var counts on gMapHeader — a live-state perturbation on the
    // RUNNING server (nit #6). Snapshot and restore the header around it.
    MapHeader savedHeader = gMapHeader;

    // ►► RAM, NOT /tmp. This used to write the blob to a scratch file and immediately read
    // it straight back, only because there was no in-memory File to write into — leaving a
    // file behind on every baseline and making two servers on one box fight over the path
    // (F2_JOIN_TMP existed to work around exactly that). fileOpenMemoryWrite is that missing
    // half; the bytes come out with fileMemoryData and there is nothing to clean up.
    File* out = fileOpenMemoryWrite();
    if (out == nullptr) {
        gMapHeader = savedHeader;
        return;
    }
    int mapBodyLen = 0;
    int rc = mapSaveToStream(out, &mapBodyLen);
    int totalLen = (int)fileTell(out);
    int mapSaveVersion = gMapHeader.version;
    gMapHeader = savedHeader;

    if (rc == -1 || totalLen <= 0) {
        fileClose(out);
        return;
    }

    const unsigned char* written = fileMemoryData(out);
    if (written == nullptr || fileMemorySize(out) < totalLen) {
        fileClose(out);
        return;
    }
    std::vector<unsigned char> blob(written, written + totalLen);
    fileClose(out);

    // dudeBlobLen is the whole post-map APPENDIX (dude + any extra actors); the
    // sections self-delimit, and actorCount tells the viewer how many to read.
    unsigned int worldIdHigh;
    unsigned int worldIdLow;
    coopWorldId(&worldIdHigh, &worldIdLow);
    const char* release = getenv("F2_SERVER_RELEASE"); // tests pretend to be another release
    const char* game = getenv("F2_SERVER_GAME_NAME"); // tests pretend to run another game
    unsigned int gameData = getenv("F2_ANY_GAME_DATA") != nullptr ? 0 : coopDataFingerprint() + (game != nullptr ? 1 : 0);
    presenter()->serverInfo(release != nullptr ? release : kCoopRelease, worldIdHigh, worldIdLow,
        gameData, game != nullptr ? game : coopDataName());
    killCountsEmit(true);
    ifaceTagsEmit(true);

    presenter()->snapshotBlobBegin(mapGetCurrentMap(), gElevation,
        gDude != nullptr ? gDude->netId : 0, gameTimeGetTime(),
        mapSaveVersion, mapBodyLen, totalLen - mapBodyLen,
        joinBlobCrc32(blob.data(), totalLen) ^ (getenv("F2_SERVER_BAD_WORLD") != nullptr ? 1u : 0u), // test hook
        playerActorCount());

    const int kChunk = 32768; // within the u16 event-len ceiling (0xFFFB)
    for (int off = 0; off < totalLen; off += kChunk) {
        int n = totalLen - off;
        if (n > kChunk) {
            n = kChunk;
        }
        presenter()->snapshotBlobChunk(blob.data() + off, n);
    }
    presenter()->snapshotBlobEnd();
}

// Announce slot → (netId, owning session, alive) to every viewer
// (MP_PROPOSAL.md Ch 5.4). Called at the baseline tail — netIds are re-minted on
// every rebaseline, so a roster is only meaningful for the generation it rides —
// and again from the control plane whenever a binding changes.
//
// Pure read + a presenter call that is a no-op everywhere but the network
// presenter, so every golden path stays byte-identical.
void serverEmitPlayerRoster()
{
    PlayerRosterRow rows[kMaxPlayerActors];
    int rowCount = 0;

    for (int slot = 0; slot < playerActorCount() && rowCount < kMaxPlayerActors; slot++) {
        Object* actor = playerActorAt(slot);
        if (actor == nullptr) {
            continue;
        }
        // A despawned (offline) body is off-map with a stale netId — a row for
        // it would point viewers at nothing. No row is the "vacant" signal.
        if (!playerActorOnline(slot)) {
            continue;
        }

        PlayerRosterRow& row = rows[rowCount++];
        row.slot = slot;
        row.actorNetId = actor->netId;
        row.sessionId = serverSessionForSlot(slot);
        row.alive = !critterIsDead(actor);
    }

    presenter()->playerRoster(rows, rowCount);
}

// Emit the ground-truth baseline for the CURRENT map: one snapshotObject per
// object present, bracketed by snapshotBegin/snapshotEnd (MP_PROTOCOL.md §2/§7).
// The emitted set MIRRORS the state dump exactly — the objectFindFirst/Next tile
// walk skipping OBJECT_NO_SAVE, plus gDude explicitly (it is OBJECT_NO_SAVE but
// the one such object the dump lists). Pure read + no-op under the null/client/
// narrate presenters (none override the delimiters) → byte-identical.
//
// MUST be called after objectDeltaReset() has assigned netids, never before.
// Server-authored holodisk announcer, installed by f2_server (see server_loop.h).
static std::function<void()> gHolodiskAnnouncer;

void serverSetHolodiskAnnouncer(std::function<void()> announcer)
{
    gHolodiskAnnouncer = std::move(announcer);
}

// Worldmap-knowledge baseline emitter, installed by f2_server (server_worldmap.cc
// is server-only; this file also builds into the client's headless server loop).
static std::function<void()> gWorldmapBaseline;

void serverSetWorldmapBaseline(std::function<void()> emitter)
{
    gWorldmapBaseline = std::move(emitter);
}

static std::function<void()> gWorldmapBeat;

void serverSetWorldmapBeat(std::function<void()> emitter)
{
    gWorldmapBeat = std::move(emitter);
}

static void serverEmitBaseline()
{
    gBaselineGeneration = mapGetLoadGeneration();

    // Refresh every registered player's native look before serializing bodies.
    // The map initiator can be scoped as gDude during the vanilla gender update,
    // so slot 0 must be included even when another player triggered the movie.
    protoPlayerActorsUpdateLook();

    // STEP 4: the full-world blob rides its own frame(s) BEFORE the SNAPSHOT_OBJECT
    // baseline, which then serves as a per-object tripwire over the blob-loaded
    // world (§D). Inert unless a network consumer wants it.
    serverEmitJoinBlob();

    presenter()->snapshotBegin(mapGetCurrentMap(), gElevation);
    // Player actors first, in slot order — the same order objectAssignAllNetIds
    // numbered them and mapSaveToStream wrote them. With an empty registry this
    // is the single snapshotObject(gDude) it replaces. An OFFLINE (despawned)
    // body is skipped: it is off the map at tile -1, and a snapshot of it would
    // paint a ghost on every viewer. The join blob still carries the body (that
    // is persistence truth — a returning player's inventory lives on it), but
    // absent a snapshot the viewer never places it in the world.
    for (int slot = 0; slot < playerActorCount(); slot++) {
        if (!playerActorOnline(slot)) {
            continue;
        }
        presenter()->snapshotObject(playerActorAt(slot));
    }
    for (Object* obj = objectFindFirst(); obj != nullptr; obj = objectFindNext()) {
        // The NO_SAVE test already skips player actors (they carry the flag, as
        // the dude always has); !playerActorIs states the "emitted exactly once,
        // from the slot loop above" invariant in code rather than leaving it to
        // be inferred from a flag. Recruited party members are NO_SAVE too but ARE
        // in the sync domain (blob map body + netId walk + delta layer), so they
        // must be snapshotted here as well — the client's onSnapshotObject tripwire
        // then scores them ok against the same body it built from the blob.
        if (((obj->flags & OBJECT_NO_SAVE) == 0 || objectIsPartyMember(obj)) && !playerActorIs(obj)) {
            presenter()->snapshotObject(obj);
        }
    }
    presenter()->snapshotEnd();

    // The clock and the light level, said outright. A viewer's own map load puts the
    // light at full day (mapLoad), and the map script that darkens it at night runs
    // only here; after that the level travels as a delta, sent only when it CHANGES,
    // and a map load rebaselines that diff silently (objectDeltaReset). So a party
    // that changed maps at night, or a player who joined at night, stood in full
    // daylight until dawn moved the level again (GitHub issue 37, bugs/071). Dedicated
    // server only: the probes' streams, and so the goldens, are unchanged.
    if (serverDedicatedActive()) {
        presenter()->worldDelta(WORLD_DELTA_GAMETIME | WORLD_DELTA_LIGHT | WORLD_DELTA_DIFFICULTY);
        presenter()->floorLight();
    }

    // Re-announce the map's music. EVENT_MUSIC_PLAY is a transient cue, not state
    // carried in the blob, so a viewer that joined after the track started would
    // hear nothing until the next map change — which in co-op is EVERY joiner but
    // the first. The wire is broadcast, so this reaches viewers already playing it
    // too; they de-duplicate on the track name rather than restart mid-listen
    // (backgroundSoundLoad has no "already playing" check of its own).
    wmMapMusicStart();

    if (getenv("F2_TRACE_EVENTS") != nullptr) {
        for (int slot = 0; slot < playerActorCount(); slot++) {
            Object* a = playerActorAt(slot);
            fprintf(stderr, "[actors] srv slot=%d obj=%p netId=%d pid=0x%X tile=%d elev=%d flags=0x%X fid=0x%X invLen=%d\n",
                slot, (void*)a, a ? a->netId : -1, a ? a->pid : 0, a ? a->tile : -1,
                a ? a->elevation : -1, a ? a->flags : 0, a ? a->fid : 0,
                a ? a->data.inventory.length : -1);
        }
    }

    serverEmitPlayerRoster();
    scriptSettingsSendAll();

    // Whoever loads the map of a scene the party is watching is part of it too.
    if (serverPartySceneActive()) {
        presenter()->screenInputLock(true, 0);
    }

    // Co-op WORLD-STATE: ship the movie SEEN ledger so a late joiner's local ledger
    // matches the world's. The client's own _proto_dude_update_gender derives its
    // dude + inventory art from gameMovieIsSeen(MOVIE_VSUIT); a viewer that joined
    // after the vault-suit movie never marked it seen and rendered itself tribal on
    // its OWN screen (while others saw it correctly off the wire). No-op under the
    // null/file presenter, so goldens are unaffected. [[vault-suit-appearance-gap]]
    presenter()->movieSeenState(gameMoviesSeenData(), MOVIE_COUNT);
    if (gWorldmapBaseline) {
        gWorldmapBaseline();
    }
    gvarDeltaEmitAll(); // quest/karma variables for the joiner (deltas alone never catch it up)

    // Server-authored holodisks (SERVER INFORMATION). Re-announced with every baseline,
    // which is why they need no persistence — see server_control.cc serverEmitHolodisks.
    if (gHolodiskAnnouncer) {
        gHolodiskAnnouncer();
    }
}

// A map LOAD wholesale-replaces the object set AND recycles every netId:
// objectDeltaScan → objectDeltaReset → objectAssignAllNetIds resets the counter to
// 1 and re-walks the new map (object.cc:4489). So after a load, every netId a
// consumer already holds means a DIFFERENT object. Keyed on the load GENERATION so a
// same-index re-entry (which rebuilds every object too) is not missed. mapTransition tells it to drop
// its world; this delivers the replacement. Skipping it does not leave the stream
// incomplete — it leaves it LYING (MP_PROTOCOL.md §7d).
//
// Detected here rather than inside objectDeltaScan so the delta tracker stays a
// pure field-diff and SESSION/baseline concerns stay owned by the server loop.
static void serverEmitBaselineIfMapChanged()
{
    if (mapGetLoadGeneration() != gBaselineGeneration) {
        serverEmitBaseline();
    }
}

// Mid-stream join (STEP 5): set by the transport's accept poll, consumed at the
// tail of the same beat. Broadcast because C.4: the netId re-walk invalidates
// every client's map, so a "targeted" blob is impossible without netIds on the
// wire (rejected sidecar) — existing viewers pay a world-reload hitch per join.
static bool gRebaselineRequested = false;
static bool gTradeHoldSaid = false;
static bool (*gRebaselineHold)() = nullptr; // f2_server: two players are trading

void serverSetRebaselineHold(bool (*hold)())
{
    gRebaselineHold = hold;
}

void serverRequestRebaseline()
{
    gRebaselineRequested = true;
    gTradeHoldSaid = false;
}

// A rebaseline re-seeds every client's world from the join blob, but the blob
// (a save-pipeline snapshot) carries NO combat state — gCombatState and whose-
// turn are not in it. During an active fight that leaves a mid-combat joiner
// unaware it is combat, and it WIPES the existing viewers' combat mirror (the
// client clears it on every reload, COMBAT_CLIENT_DESIGN.md §3.0/risk-2), which
// DEADLOCKS the controller: its client reverts to free-roam `mv`, the server
// rejects that mid-combat, and the turn barrier stalls until the idle timer.
// Re-assert the combat framing through the normal presentation events so every
// client re-derives it — no state replay needed (HP/AP/positions already rode
// the blob + deltas), only the tiny in-combat/whose-turn framing. Emits land in
// the same frame as the blob, after it, so clients apply blob then re-derive. These
// are pure wire emits; no sim mutation. Gated on isInCombat() → only mid-fight
// joins pay for it (combat never spans a map change, so the map-change baseline
// never trips this).
static void serverReassertCombatFraming()
{
    if (!isInCombat()) {
        return;
    }
    Object* cur = _combat_whose_turn();
    presenter()->combatEnter(nullptr); // re-assert the in-combat bit (initiator unused)
    if (cur != nullptr) {
        presenter()->turnStart(cur, playerActorIs(cur), cur->data.critter.combat.ap, 0);
    }
}

void serverTick(int tick, const std::function<void(int)>& intentsDrain, bool advanceSim)
{
    if (intentsDrain) {
        intentsDrain(tick);
    }
    // FROZEN beat (persistent server, nobody bound to a body): the intent drain above
    // already ran — so a connection/login that arrived this beat is accepted, and a
    // login un-freezes the next one — but the sim itself does not move. No clock, no
    // scripts/NPCs, no id-budget burn, no delta scan.
    //
    // ►► A JOINER IS STILL OWED ITS WORLD ON A FROZEN BEAT (GitHub issue 32, bugs/058).
    // The real client connects, WAITS for the join snapshot, and only then sends
    // `login` (main.cc, "awaiting join snapshot"); the snapshot is this rebaseline. It
    // used to be "deferred to the first live beat", which was right while a frozen
    // server meant no client connected at all. Since the world stays frozen until a
    // slot is BOUND (issue 16, bugs/052), deferring it is a deadlock: the client waits
    // for the world, the server waits for the login, and the player looks at the black
    // loading backdrop for good. It hit every first player of a session, because
    // join.cmd's `account` probe is a connection of its own and took the one snapshot
    // the boot emits. So serve it here: the same netId re-walk, blob and baseline the
    // live tail sends, and the fight's framing if one is frozen mid-turn. All of it is
    // a read of the world as it stands; nothing advances, so the joiner still finds
    // the fight exactly where it was left (which is what issue 16 asked for).
    if (!advanceSim) {
        if (gRebaselineRequested) {
            gRebaselineRequested = false;
            objectDeltaReset();
            serverEmitBaseline();
            serverReassertCombatFraming();
            presenter()->beatEnd(tick);
        }
        return;
    }
    simClockAdvance(kServerTickDelta);
    _process_bk();
    // SFALL: MainLoopHook. A mod's scripts that run all the time, where the game's own main
    // loop runs them: after the background work, before the requests it raised.
    // A conversation holds the whole beat inside it, so none is going on here. One whose
    // script broke off before its end would leave the mode set, and with it every save refused.
    GameMode::exitGameMode(GameMode::kDialog);

    sfall_gl_scr_process_server(false);
    scriptSettingsSendChanges();
    // ─── Companion follow heartbeat (bugs/027) ──────────────────────────────
    // Out of combat, a companion only moves because its critter_p_proc measures
    // the distance to its leader and orders a run - and the engine services
    // critter procs ROUND-ROBIN, one script per background tick, shared with
    // every critter on the map (_script_chk_critters). Vanilla pumps that tick
    // every rendered frame; the server pumps it once per beat, so on a
    // 40-critter map a companion re-checks its follow every ~4 s instead of
    // well under a second, runs to where its leader WAS, and stands there until
    // its next turn in the cycle. That is the live report "companions lag
    // behind / don't come to exactly where I am".
    //
    // So party members get their own cadence on top of the round-robin: every
    // kCompanionHeartbeatBeats beats, fire each companion's critter_p_proc
    // directly, under the same gates the round-robin honours (no dialog, no
    // combat, no movie - critter procs must not run under a modal barrier).
    // Rapid refires are vanilla-safe: on a sparse map the round-robin already
    // reaches each critter many times a second, so companion scripts tolerate
    // it (distance checks + anim-busy guards). Wild critters keep the vanilla
    // round-robin cadence - aggro/perception pacing is untouched.
    {
        constexpr int kCompanionHeartbeatBeats = 5; // 500 ms at the default 100 ms pace
        if (tick % kCompanionHeartbeatBeats == 0
            && !_gdialogActive() && !isInCombat() && !gameMovieIsPlaying()) {
            // F2_TRACE_PARTY=1: one roster line per member every ~25 s - sid,
            // tile, distance to leader - to catch a member whose script is gone
            // (sid=-1 never follows) or whose follow loop never closes the gap
            // (the recurring "Cassidy won't follow" report needs this evidence).
            static bool traceParty = getenv("F2_TRACE_PARTY") != nullptr;
            static int heartbeats = 0;
            bool trace = traceParty && (heartbeats++ % 50 == 0);
            for (int index = 1; index < partyMemberCount(); index++) {
                Object* member = partyMemberAt(index);
                if (member == nullptr || ProtoId(member).objectType() != OBJ_TYPE_CRITTER) {
                    continue;
                }
                if ((member->flags & OBJECT_HIDDEN) != 0 || critterIsDead(member)
                    || member == stealSessionTarget()) { // stands still for it (scripts.cc)
                    continue;
                }
                if (trace) {
                    Object* leader = partyMemberLeader(member);
                    fprintf(stderr, "[party] %s sid=%d tile=%d elev=%d dist=%d%s\n",
                        critterGetName(member), member->sid, member->tile, member->elevation,
                        leader != nullptr ? tileDistanceBetween(member->tile, leader->tile) : -1,
                        member->sid == -1 ? " (NO SCRIPT - cannot follow)" : "");
                }
                if (member->sid == -1) {
                    continue;
                }
                scriptExecProc(member->sid, SCRIPT_PROC_CRITTER);
            }
        }
    }
    scriptsHandleRequests();
    // dialogue_system_enter (how scenery that talks starts its conversation:
    // the Gecko robot terminal, consoles, computers) parks a pending-dialog
    // game state plus gGameDialogSpeaker for the vanilla UI loop to pick up
    // (_gdialogSystemEnter, game_ui.cc). The dedicated server has no UI loop,
    // so the request sat there forever and the player only saw objectUse's
    // "You see: Computer". Service it here through the same handler the TALK
    // request uses, so the drive is attributed to the clicking player and the
    // nodes are streamed; mirror _gdialogSystemEnter's state bookkeeping.
    if (gameGetState() == GameState::DialogRequested && gGameDialogSpeaker != nullptr) {
        Object* speaker = gGameDialogSpeaker;
        gameUpdateState(); // 5 -> 4
        scriptRequestHandler()->dialogEnter(speaker);
        gameRequestState(GameState::DialogFinished);
        gameUpdateState(); // 3 -> 2
    }
    if (gWorldmapBeat) {
        gWorldmapBeat(); // city table to viewers when a script marked a town known
    }

    // Player-initiated combat start (cstart verb): honor the claimant's intent to
    // enter combat on the idle tick — the wire equivalent of vanilla's 'A' toggle
    // calling _combat(nullptr) (game_ui.cc). This is the ONLY safe combat-entry site
    // outside scripts/AI: right here, alongside where a SCRIPT_REQUEST_COMBAT would
    // have entered (scriptsHandleRequests just ran) and BEFORE the combatSessionActive
    // advance below, so a fight started this beat takes its first turn same-beat. We
    // always consume the latch (so it never lingers) but enter only if not already in
    // combat — if AI/a script started combat this same beat, the request is moot.
    // Wire-only: gPendingCombatStart is set exclusively by the cstart verb, so this is
    // a hard no-op on every probe/golden path (they never send it). _combat internally
    // routes to combatSessionBegin under the resumable flag, exactly like a script's.
    //
    // Latch hygiene (the one real hazard, per design review): the flag is consumed
    // UNCONDITIONALLY every tick it is set, so a cstart that raced an AI/script fight
    // (or any state below) is dropped this beat and can never resurface as a ghost
    // combat later. Entry is then refused unless it is genuinely safe: not already in
    // combat, not inside a modal driver (dialog/barter — vanilla can't toggle combat
    // mid-conversation), and the controlled actor is alive. (Actor is gDude in v1; the
    // forward-correct framing per [[mp-actor-architecture-principle]] is "the client's
    // bound actor requests combat, initiative credit to that actor" — the claimant gate
    // on the verb is a leash-era convenience, not a deep assumption.)
    int combatStartSlot = serverConsumePendingCombatStart();
    Object* combatInitiator = combatStartSlot >= 0 ? playerActorAt(combatStartSlot) : nullptr;
    if (combatStartSlot >= 0
        && !isInCombat()
        && !GameMode::isInGameMode(GameMode::kDialog | GameMode::kBarter)
        && combatInitiator != nullptr && !critterIsDead(combatInitiator)) {
        // INITIATIVE GOES TO WHOEVER PRESSED A. _combat_sequence_init places the
        // CombatStartData attacker at the head of the roster, so passing the
        // requesting actor is the whole fix for "P2 starts the fight and P1 moves
        // first" (owner-reported) — with a null csd the sequence falls through to
        // its place-the-dude branch and the host always led. The defender is
        // genuinely unknown here (this is the 'A' toggle, not an attack), and a
        // null defender is already the shape every consumer handles: the initial-
        // attack replay in the player-turn BEGIN no-ops on it.
        CombatStartData csd {};
        csd.attacker = combatInitiator;
        csd.defender = nullptr;
        // ►►►► maxDamage IS A CAP, AND ZERO MEANS ZERO. `_combat_attack` clamps
        // `_main_ctd.defenderDamage` down to `_gcsd->maxDamage` (combat.cc:4380) whenever
        // _gcsd is non-null, and _gcsd points at the combat session's copy of THIS struct
        // until it is cleared after the first turn. A zero-initialised CSD therefore caps
        // every attack in the opening turns at zero damage — owner-reported as "I munch
        // people with bare hands for no damage, no damage, no damage", and measured with
        // F2_TRACE_DAMAGE: a punch computing 2 and a shotgun computing 21 both landed for 0,
        // while an attack made later (after _gcsd had been cleared) kept its damage. The
        // narration was telling the truth the whole time; the damage really was gone.
        //
        // Vanilla never hits this because _gcsd is only non-null for a SCRIPTED attack
        // (attack_setup / op_attack_complex), and those set min/max deliberately. We
        // synthesise a CSD purely to seat initiative, so it has to express "no damage
        // override" — and the honest encoding of an absent upper bound is INT_MAX, not 0.
        csd.minDamage = 0;
        csd.maxDamage = INT_MAX;
        _combat(&csd);
    }

    // Resumable combat (F2_SERVER_RESUMABLE_COMBAT): advance the in-flight fight
    // one beat. AFTER scriptsHandleRequests so a fight started THIS beat takes its
    // first turn(s) same-beat (mirroring legacy timing); BEFORE mapHandleTransition
    // (its branches are !isInCombat()-gated and now wait for real combat beats).
    // Inert unless a session is active — never on the client/probe/golden paths.
    if (combatSessionActive()) {
        combatSessionAdvance();
    }

    mapHandleTransition();

    // Beat resolved: emit the batched fieldwise object deltas for everything
    // that changed this tick (MP_PROTOCOL.md §6.2). Side-effect-free + no-op
    // under the null presenter, so goldens are unaffected; auto-rebaselines on
    // the map change mapHandleTransition may have just performed.
    objectDeltaScan();

    // Ship the global variables that changed this beat (quest steps, karma, "you have
    // holodisk X"). Same discipline as objectDeltaScan — a shadow diff, no-op under the
    // null presenter — and the reason it must exist at all is that NOTHING streamed
    // gvars before, so every client froze its pipboy/character-screen state at its
    // baseline. See object_delta.h.
    gvarDeltaScan();
    killCountsEmit(false);
    ifaceTagsEmit(false);

    // Ship any per-actor sheet rows that changed this beat (chem stat mods, etc.).
    // Same discipline as objectDeltaScan: no-op off a network presenter, so
    // goldens are unaffected.
    playerSheetDeltaEmit();

    // Correctness self-check: the goldens pin determinism, not correctness.
    // Pure read on the success path (byte-identical); aborts non-zero with the
    // offending beat if a hard invariant breaks (invariants.cc).
    invariantsCheck(tick);

    // If mapHandleTransition changed maps this beat, objectDeltaScan has just
    // silently rebaselined — which RECYCLED every netId (see serverEmitBaseline).
    // Re-emit the baseline before the frame closes, so the beat that announces the
    // new world also carries it.
    bool baselineEmitted = mapGetLoadGeneration() != gBaselineGeneration;
    serverEmitBaselineIfMapChanged();

    // A viewer joined mid-stream this beat: re-walk netIds NOW (fresh tile order —
    // exactly what the joiner's blob-load walk reproduces; the live assignments
    // from the LAST reset are in stale tile order and would misalign, §C) and
    // broadcast blob + baseline. Skipped when a map-change baseline just went out:
    // that one already carried a fresh walk to everyone this beat.
    bool rebaselined = baselineEmitted;
    // Not while two players trade: a new world closes their screens. Whoever is waiting for
    // one (the only game with no world yet) is told why.
    if (gRebaselineRequested && gRebaselineHold != nullptr && gRebaselineHold()) {
        if (!gTradeHoldSaid) {
            gTradeHoldSaid = true;
            presenter()->accountState(0, kAccountStateTradeWait);
        }
    } else if (gRebaselineRequested) {
        gRebaselineRequested = false;
        if (!baselineEmitted) {
            objectDeltaReset();
            serverEmitBaseline();
            rebaselined = true;
        }
    }

    // The blob carries no combat state: give a rebaselined client the fight's framing
    // back, in this same frame (serverReassertCombatFraming says why).
    if (rebaselined) {
        serverReassertCombatFraming();
    }

    // Close the frame: the beat's accumulated events flush as one sequenced unit.
    // After invariantsCheck by design — an aborting beat emits no partial frame.
    presenter()->beatEnd(tick);
}

// Saved across serverInstall()/serverRestore() (paired, non-reentrant — the
// server loop is not nested). Previously locals of serverRun(); lifted to file
// scope so serverRun() and serverServe() share one install/restore.
static InstantAnimationScheduler gInstantScheduler;
static AnimationScheduler* gPreviousScheduler = nullptr;
static Presenter* gPreviousPresenter = nullptr;

// Install the interlocked state. The instant scheduler completes every
// terminating animation within a single _process_bk pass; the null presenter
// (base Presenter, all no-ops) drops the getTicks-gated HUD slide-in loops that
// would otherwise deadlock or crawl headless.
static void serverInstall()
{
    gPreviousScheduler = animationScheduler();
    gPreviousPresenter = presenter();

    simClockReset();
    combatIntentClear();
    dialogIntentClear();
    barterIntentClear();
    worldmapIntentClear();
    animationSchedulerSet(&gInstantScheduler);
    // Default to the null presenter (all no-ops) so goldens stay deterministic.
    // F2_NARRATE swaps in the narrating presenter, which prints the sim's
    // presentation calls (combat log, float text, errors) to stdout for a live
    // play-by-play. Off by default, so the golden gate is unaffected.
    // F2_NETSTREAM=<path> swaps in the NetworkPresenter, which serializes the sim's
    // event stream to the binary wire encoding (MP_PROTOCOL.md §2) — the dedicated
    // server's real outbound channel, and the thing tools/replay.py consumes via its
    // binary front-end. Checked BEFORE F2_NARRATE (both set = the wire wins; narrate
    // is the human-readable debug channel, the netstream is the product).
    // Off by default, so the golden gate is unaffected.
    // STEP 3: a socket sink pre-registered by f2_server (server_net.cc) wins over
    // everything — it is the dedicated server's live outbound channel, installed
    // here (before the baseline below) so a connect-at-start client is seeded.
    // presenterInstallNetworkSink is null-safe, so this is a no-op when no server
    // sink is registered (every golden run, and the F2_NETSTREAM file path).
    const char* netStreamPath = getenv("F2_NETSTREAM");
    if (presenterInstallNetworkSink(presenterServerSink())) {
        // socket wire installed
    } else if (netStreamPath != nullptr && presenterInstallNetwork(netStreamPath)) {
        // file wire installed
    } else if (getenv("F2_NARRATE") != nullptr) {
        presenterInstallNarrate();
    } else {
        presenterSet(nullptr);
    }
    gServerLoopActive = true;

    // Baseline the object-delta shadow against the freshly-loaded world (the map
    // is loaded before serverRun), so beat 0's changes diff against real initial
    // state rather than emitting the whole map as deltas. Also (re)assigns the
    // deterministic net ids that the snapshot below and the event stream carry.
    objectDeltaReset();
    gvarDeltaReset(); // ...and the gvar shadow, against the same freshly-loaded world

    // Emit the join baseline snapshot (MP_PROTOCOL.md §7): the ground-truth
    // position of every object already present, which no lifecycle event will
    // announce (the map loaded before this presenter installed). A stream consumer
    // (tools/replay.py, and later a joining network client) seeds its world from
    // these before applying the beat events. Pure read + no-op under the null
    // presenter (byte-identical); only the narrating presenter serializes it. The
    // set MIRRORS the state dump exactly: the tile-list walk skipping OBJECT_NO_SAVE
    // (objectFindFirst filters art-hidden types just like the dump walk), plus the
    // dude explicitly (it is OBJECT_NO_SAVE but the one such object the dump lists).
    // Runs at simClockNow()==0 (simClockReset above) → all lines carry [t=0].
    // Shared with the post-map-change re-emission (serverEmitBaselineIfMapChanged):
    // the join baseline and a mid-run rebaseline are the SAME mechanism, per the
    // "snapshot is ONE mechanism" cadence rule (MP_PROTOCOL.md §1).
    serverEmitBaseline(); // (re)sets gBaselineGeneration itself
}

static void serverRestore()
{
    gServerLoopActive = false;
    // Flush + close the wire before the presenter is swapped back out (no-op
    // unless F2_NETSTREAM installed one).
    presenterUninstallNetwork();
    presenterSet(gPreviousPresenter);
    animationSchedulerSet(gPreviousScheduler);
}

void serverRun(int ticks, const std::function<void(int)>& intentsDrain)
{
    serverInstall();

    for (int tick = 0; tick < ticks; tick++) {
        serverTick(tick, intentsDrain);
    }

    serverRestore();
}

void serverServe(const std::function<void(int)>& intentsDrain,
    const std::function<bool(int)>& keepServing,
    const std::function<bool()>& simGate)
{
    serverInstall();

    // Beat-paced open-ended loop: resolve one beat (serverTick), then ask the
    // caller whether to keep serving. No fixed tick bound — the loop shape is
    // the dedicated server's, ready for the network reader to feed intents and
    // a shutdown command to trip `keepServing`. The predicate runs AFTER the
    // beat, so serving ALWAYS resolves at least one beat (a server serves; this
    // is intentional, and unlike serverRun(ticks<=0)'s zero beats — the serve
    // driver only ever passes a positive safety cap). An empty predicate stops
    // after one beat (degenerate, but never spins).
    for (int tick = 0;; tick++) {
        // ►► THE DRAIN RUNS FIRST, THEN THE GATE IS ASKED (GitHub issue 16, bugs/052).
        // The gate's answer is "is anybody bound to a body", and the drain is where a
        // binding is dropped (a session that went away) or made (a login). Asking
        // before the drain made the beat that NOTICED the last player leave a live
        // one: their body was unbound by then, a body nobody is bound to has its
        // combat turn ended at once (combatSessionShouldWait), and the whole enemy
        // side took its turns in that single beat before the freeze set in. A player
        // who quit a fight on their own turn, which is where a fight nearly always
        // sits, came back a round behind. Asked after the drain, that beat is already
        // frozen and the turn is still theirs; and the beat a login arrives on is
        // already live, so the world it asked for goes out with no beat's delay.
        if (intentsDrain) {
            intentsDrain(tick);
        }
        bool advanceSim = !simGate || simGate();
        serverTick(tick, nullptr, advanceSim);
        if (!keepServing || !keepServing(tick)) {
            break;
        }
    }

    serverRestore();
}

} // namespace fallout
