#ifndef FALLOUT_SERVER_SCRIPT_RULES_H_
#define FALLOUT_SERVER_SCRIPT_RULES_H_

#include "interpreter.h"
#include "obj_types.h"
#include "proto_types.h"

namespace fallout {

// Server-side co-op RULES expressed as taps on the interpreter's public opcode
// hook seam (interpreter.h). Policy lives HERE, in f2_server; the interpreter
// only provides the mechanism.
//
// Installed once at server boot. Nothing is registered on the client, the
// headless probe or any golden path — those never call this — so script
// behavior there is unchanged by construction.
void serverScriptRulesInstall();

// Who names the newest save on disk (serverAdminNewestSave; this file is in the client too).
void serverScriptRulesSetNewestSave(long long (*newestSave)());

// THE BOXING RING IS FOR ONE PLAYER (GitHub issues 50 and 51). The match is run by timers of
// Stuart Little's script and the announcer's, and by the boxer's own script, and none of them
// knows which player asked for it. From the bell to Stuart's last word these say who it is.
//
// The player in the ring if `program` is one of the match's scripts, otherwise nullptr.
Object* serverMatchFighterFor(Program* program);
// The player in the ring, nullptr when there is no match on.
Object* serverMatchFighter();
// The player the others are watching fight (a boxing match, a duel, Lenny), or nullptr.
Object* serverMatchWatched();
// Is there a match on that `actor`, a player, only watches? Their turns are passed over.
bool serverMatchSitsOut(Object* actor);
// Is somebody boxing right now, and still standing?
bool serverMatchInRing();
// Does a move by `program` take the fighter alone, leaving the other players where they are?
bool serverMatchMovesAlone(Program* program);
// Are a fighter's things put away right now? Nothing is saved then: a loaded game has
// forgotten whose they are.
bool serverMatchHoldsThings();
// Merk's talk after Lenny is dead is for the one who fought, whoever would have had it.
Object* serverLennyTalk(Object* speaker);
// A timer of the script behind `program` has run. Stuart's closing one ends the match.
void serverMatchTimerRan(Program* program, int param);
// `player` is not in the game any more. If they were in the ring, the others may act again.
void serverMatchPlayerLeft(Object* player);
// The body of a boxer who left stays in the world until the match is closed, once a beat.
bool serverMatchHoldsBody(int slot);
void serverMatchCloseLeft(int listenerSlot);
// A conversation with `speaker` starts. If it is Stuart's talk after a match, the player who
// boxed, and the match is forgotten; otherwise nullptr.
Object* serverMatchTalk(Object* speaker);

// WHO A CONVERSATION BELONGS TO. Whoever asks for one says so, with the speaker, at the
// moment of asking: the player whose own action this is (`actor`, else the one being carried
// out now, else the script's own source), or nobody. Every request overwrites the last one.
void serverDialogNoteOpener(Program* program, Object* speaker, Object* actor = nullptr);
Object* serverDialogTakeOpener(Object* speaker);
// The player the open conversation belongs to, nullptr when none is open.
void serverDialogSetPlayer(Object* player);

// THE SCENE A PLAYER'S ANSWER STARTS. A short script timer armed in a conversation, or by
// such a timer while it runs, keeps that player as "the player".
void serverSceneTimerArmed(int sid, int param, int delay);
// The player `scriptEventProcess` acts for while this timer runs, or nullptr.
Object* serverSceneTimerBegin(int sid, int param);
void serverSceneTimerEnd();
// ONLY THE FIRST PLAYER HAS A SCRIPT OF THEIR OWN (obj_dude). While one of these lives, an
// extra player who does something to themselves (drops a thing, uses one on themselves, or a
// scene that started that way goes on) has it too, as their self_obj.
class ServerPlayerScript {
public:
    // `player` may be any object, or nullptr. Only an extra player borrows.
    explicit ServerPlayerScript(Object* player);
    ~ServerPlayerScript();
    ServerPlayerScript(const ServerPlayerScript&) = delete;
    ServerPlayerScript& operator=(const ServerPlayerScript&) = delete;
    // The script to run for `player`: their own, or the borrowed one. -1 for none.
    int sid() const { return _sid; }

private:
    int _sid;
    bool _borrowed = false;
    Object* _owner = nullptr;
    Object* _source = nullptr;
    Object* _previous = nullptr;
};

// THE G.E.C.K. IS THE PARTY'S. obj_dude looks for it in the first player's pack only. Whose
// pockets to look in for this question: `object`, or the player who has it.
Object* serverPartyCarrier(Program* program, Object* object, ProtoId protoId);

// THE PIECES OF ONE THING ARE THE PARTY'S (bugs/143). A script that counts them on one player
// never sees them when they are split up. Once the party has enough, `object` gets them all.
void serverPartyGatherPieces(Program* program, Object* object, ProtoId protoId);

// WHOSE COMPANION. Some join from their own script, where nobody is acting: K-9 on its first
// heartbeat after the repair, Laddie at a later map update, Goris when he puts himself back.
// The player to remember for `companion`, and the one remembered (nullptr: nobody).
void serverCompanionNoteOwner(Object* companion, Object* player);
Object* serverCompanionOwner(Program* program, Object* companion);

// Metzger, Big Jesus Mordino and Barkus buy companions from whoever talks to them. Those of
// another player are not in the party as far as these three are concerned.
bool serverCompanionNotForSale(Program* program, Object* companion);
int serverCompanionsNotForSale(Program* program);
// THE PARIAH DOG'S BAD LUCK IS ONE PLAYER'S. The dog takes the luck of the player it joins and
// gives it back when it dies, to dude_obj both times, and that is the one who killed it. The
// cursed player has the Jinxed perk. That player if `program` is the dog's and `object` is any
// player, otherwise `object`.
Object* serverJinxedPlayer(Program* program, Object* object);

// ET TU'S NIGHT PERSON IS EACH PLAYER'S OWN. Its script keeps "has the points of the night" in
// one global variable. False: not that script and variable, or not a co-op world.
bool serverNightSwitchGet(Program* program, int var, int* value);
bool serverNightSwitchSet(Program* program, int var, int value);
// Is `program` that script?
bool serverScriptIsEtTuMechanics(Program* program);
// It has run for `done` after a change of screen: do its steps about one player for the others.
void serverScreenChangedForOthers(Program* program, Object* done);
// The skill points and perks of a level hang on two of its traits, which a load forgets until
// the next change of screen: look at them for the one who is about to gain a level.
void serverBeforeLevelUp(Object* player);

// Drop all of the above (the world is being replaced).
void serverScriptRulesForget();

// A player has died. If they were in a San Francisco duel, their things go back to them.
// (serverMatchPlayerLeft does the same for one who leaves.)
void serverMatchPlayerDied(Object* player);

// Called after the reload that follows a party wipe: if the oil rig killed them and the loaded
// save has no time left to get away, they get five minutes.
void serverCountdownAfterWipe();

} // namespace fallout

#endif /* FALLOUT_SERVER_SCRIPT_RULES_H_ */
