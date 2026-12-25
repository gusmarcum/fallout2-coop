#ifndef FALLOUT_SERVER_EXIT_H_
#define FALLOUT_SERVER_EXIT_H_

namespace fallout {

struct Object;

// "Are you ready?" before the party leaves a map (F2_SERVER_ASK_EXIT=1, off by default).
//
// Any player who steps on an exit grid takes the whole party along. With the setting on,
// everybody else who is alive and connected first gets a yes/no box. Everyone ready: the
// trip happens. One "not yet": it does not, and stepping on the exit again asks again.
// Somebody who does not answer counts as ready after kAnswerSeconds, so a player who is
// away from the keyboard cannot hold the party in place. Stepping on the same exit is a yes.
//
// Exit grids, ladders, stairs, elevators and the car ask. A fight never does (running away
// must stay possible), and neither do trips a script orders.

// Read the setting and hook the exit grids. Call once, before the first beat.
void serverExitInit();

// `answer <promptId> <0|1>` from `actor`. True if it answered a live question of ours.
bool serverExitAnswer(Object* actor, int promptId, bool yes);

// True while `actor` stands on an exit waiting for the others.
bool serverExitWaiting(Object* actor);

// Timeouts and bail conditions, once per drain.
void serverExitTick();

} // namespace fallout

#endif /* FALLOUT_SERVER_EXIT_H_ */
