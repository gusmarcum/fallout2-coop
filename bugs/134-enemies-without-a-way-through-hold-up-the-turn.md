# 134: Enemies without a way through hold up the turn

**Status**: FIXED (2026-12-25), timed with the real client on the old and the new server.
**Files**: `src/server_anim.cc` (`serverAnimDeferredWalkStands`), `src/combat.cc`
(`combatMoveRecordClose`), `src/pres_record.cc`.

## Symptom
In a crowded fight (the aliens in the hold of the tanker, a corridor, a doorway) the enemies'
turn goes on for a second or two with nothing happening on screen. Timed in the tanker's hold
with the players surrounded: 15.2 s a round, 14.0 s after the fix.

## Root cause
An enemy who has points left and no free way to a player tries again, up to ten times a turn.
In the original each try fails in the same instant and nobody sees it. Here every walk in a
fight is recorded and sent, also one of no steps, and each game puts it in the queue it has to
show before the next turn. Seven aliens that could not get through made 70 of the 79 messages
of a round.

## Fix
Before a recorded walk of a critter is sent, the server works out how many steps it has, with
the same path and the same stop short that the walk itself will use. A walk of no steps, or one
whose first step is taken by somebody else, with nothing else in its sequence and no turn to
show, is not sent. A player's own walk is always sent.
