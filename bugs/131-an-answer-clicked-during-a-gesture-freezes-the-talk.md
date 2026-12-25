# 131: An answer clicked while your character is still in a gesture freezes the talk

**Status**: FIXED (2026-12-25), checked over the wire with two bot players.
**Files**: `src/server_control.cc` (busy gate).

## Symptom
Rebecca at the Squat (Vault 15) takes the players to her tent, both figures play a short
gesture and the next page opens. An answer picked in that first moment did nothing. On a
player's screen the talk then stood still: every further click was ignored, and only
Escape got out of it, which also ended the talk. Server log:
`control dsay dropped (actor busy, session 1)`.

## Root cause
Outside a fight, a player's next action is refused until the animation of their figure is
over. The answers of a talk went through the same gate. The player's client sends the
answer and then waits for the next page before it takes another one
(`gClientDialogWaitingForResponse`), so a dropped answer left it waiting for a page that
could not come. The page itself was opened while the gesture still ran, so a fast reader
could hit this in any talk where a script moves or animates the player first.

## Fix
`dsay`, `dend`, `dbarter` and `dparty` join the gate's bypass list, like `elev` in
bugs/028. They answer a page the server itself has open, nothing is acted out, and the
talk's own checks (who may answer, is a page open) still follow. The original does not
make an answer wait for an animation either.
