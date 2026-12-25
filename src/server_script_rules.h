#ifndef FALLOUT_SERVER_SCRIPT_RULES_H_
#define FALLOUT_SERVER_SCRIPT_RULES_H_

#include "interpreter.h"
#include "obj_types.h"

namespace fallout {

// Server-side co-op RULES expressed as taps on the interpreter's public opcode
// hook seam (interpreter.h). Policy lives HERE, in f2_server; the interpreter
// only provides the mechanism.
//
// Installed once at server boot. Nothing is registered on the client, the
// headless probe or any golden path — those never call this — so script
// behavior there is unchanged by construction.
void serverScriptRulesInstall();

// THE BOXING RING IS FOR ONE PLAYER (GitHub issues 50 and 51). The match is run by timers of
// Stuart Little's script and the announcer's, and by the boxer's own script, and none of them
// knows which player asked for it. From the bell to Stuart's last word these say who it is.
//
// The player in the ring if `program` is one of the match's scripts, otherwise nullptr.
Object* serverMatchFighterFor(Program* program);
// The player in the ring, nullptr when there is no match on.
Object* serverMatchFighter();
// Is there a match on that `actor`, a player, only watches? Their turns are passed over.
bool serverMatchSitsOut(Object* actor);
// A timer of the script behind `program` has run. Stuart's closing one ends the match.
void serverMatchTimerRan(Program* program, int param);
// `player` is not in the game any more. If they were in the ring, the others may act again.
void serverMatchPlayerLeft(Object* player);
// A conversation with `speaker` starts. If it is Stuart's talk after a match, the player who
// boxed, and the match is forgotten; otherwise nullptr.
Object* serverMatchTalk(Object* speaker);

} // namespace fallout

#endif /* FALLOUT_SERVER_SCRIPT_RULES_H_ */
