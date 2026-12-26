#ifndef FALLOUT_SERVER_ADMIN_H_
#define FALLOUT_SERVER_ADMIN_H_

#include <functional>
#include <string>

namespace fallout {

struct Object;

// ADMIN verbs for the dedicated server's control channel (F2_SERVER_CMD) —
// save, load, slot listing, world selection. Distinct from the debug verbs in
// command.cc for two concrete reasons, not as a matter of taste:
//
//   * They ANSWER. `saves` prints a listing to the operator, so they need the
//     reply sink CommandListener hands the line callback. commandDispatch has
//     no reply path — it pokes the sim and logs to the server's stderr.
//   * Their arguments are not integers. `Command` is {name, arg, arg2} ints, so
//     `save 2 before the boss fight` cannot ride it. Widening Command for one
//     caller would disturb the shared probe/server dispatch contract.
//
// Server-side only (f2_server, not f2_core): the client has screens for all of
// this and no control channel to serve.

// One deferred world-lifecycle request. `load`/`new` cannot act inline — they
// have to run between serve loops, not from inside a poll callback nested in
// one — so the verb records the intent and main() acts on it.
struct ServerAdminRequest {
    enum Kind {
        kNone,
        kLoadSlot, // restore SAVEGAME\SLOTnn and serve it
        kNewWorld, // boot a fresh world on `map`
        kQuit,
    };

    Kind kind = kNone;
    int slot = -1; // 0-based, as savegameSetSlot wants it
    std::string map;
};

// Handle one control-channel line. Returns true if it was an admin verb and has
// been answered through `reply`; false means "not mine" and the caller should
// fall through to the debug commandDispatch chain.
//
// `worldLoaded` tells the handler which verbs are legal right now: `save` needs
// a world, `load`/`new` are lobby-only (see the note on serverAdminTakeRequest).
bool serverAdminLine(const char* line,
    const std::function<void(const char* text)>& reply,
    bool worldLoaded);

// Collect a pending world-lifecycle request, clearing it. Returns false if none.
//
// ⚠ Only the LOBBY consumes these today. Swapping the world under a running
// serve loop would re-mint every netId beneath connected viewers and free
// objects the presenter still references, so `load` is refused while a world is
// up rather than half-supported.
bool serverAdminTakeRequest(ServerAdminRequest& out);

// `quit` was given and nobody has taken it yet. The loops that hold the beat (a
// conversation, a trade, a movie, the travel map) end on it, and the serve loop stops.
bool serverAdminQuitPending();

// Render the slot listing (the body of `saves`) to the reply sink. Exposed so
// the lobby can greet a connecting operator with it unprompted.
void serverAdminWriteSlotListing(const std::function<void(const char* text)>& reply);

// F6 / F7 from a wire client (server_control.cc): latch a quicksave, or a
// quickload of the dedicated quick slot (SLOT16), for the requesting registry
// slot. Returns nullptr when latched, else a refusal to show that player. Never
// performs the work — see serverAdminDrainWorldRequests.
const char* serverAdminRequestQuick(bool load, int requesterSlot);

// Run the latched world requests: quicksave, quickload, a live `load <n>`.
// MAIN-PHASE ONLY, outside any actor scope: the save writer serializes gDude, and
// a live load replaces every object under the connected viewers — the two things
// a verb's ServerActorScope and a modal pump cannot tolerate. Call once per beat
// after the inbound drain and BEFORE the login/presence drains, so a reloaded
// world is rebound and reattached in the same beat and the tick tail's
// map-change baseline carries the finished result. No-op when nothing is latched.
void serverAdminDrainWorldRequests();

// The player-death policy body (server_players.h playerActorSetDiedHook), installed
// by server_main. When the last living player goes down it LATCHES a party wipe;
// serverAdminDrainWorldRequests then tells every viewer to play the death screen
// and reloads the most recently written save (any slot, by file time). With no save
// to load, the party is stood back up where it fell instead. May run mid-beat
// inside combat resolution, so it only latches.
void serverAdminNotePlayerDied(Object* actor);

// A player's client finished the death screen (`wipeack`, by registry slot). The
// reload runs once every connected player has acked, or when the wait times out.
void serverAdminNoteWipeAck(int slot);

// A world is about to start: from this save slot, or a new one (-1). Saves already on disk
// belong to other journeys, and a party that dies is not sent into them.
void serverAdminNoteJourney(int loadedSlot);

// Names the most recently written save of this journey (its time and slot), -1 with none.
long long serverAdminNewestSave();

// Periodic unattended save into the dedicated autosave slot (SLOT11).
// F2_AUTOSAVE_SECS sets the cadence (default 300; 0 disables); an extra save
// fires on the first safe beat after each map change. Call once per MAIN-PHASE
// beat only — never from a modal pump. Refuses (and stays latched) while the
// world is unsettled: combat, a pending transition, dialog/barter/worldmap/
// movie, or an unsaveable map.
void serverAutosaveTick();

} // namespace fallout

#endif /* FALLOUT_SERVER_ADMIN_H_ */
