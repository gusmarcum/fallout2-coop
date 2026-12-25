# 097: A fighter who leaves or dies breaks a match or a duel

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_script_rules.cc` (`serverMatchCloseLeft`, `serverMatchHoldsBody`,
`serverDuelThings`, `duelGiveBack`), `src/server_control.cc`, `src/server_players.cc`,
`tools/issue_wire_proof.py` (`boxdrop`, `boxaway`, `duel`).

## Symptom
A boxer who disconnected left the next round starting against an empty corner, and the fight
never ended. After the Dragon's or Lo Pan's duel the challenger's things could go to another
player, or stay in the box if the challenger died or left.

## Root cause
The scripts mean "the player" at every step, and only give things back to somebody who is
still standing there.

## Fix
For a boxer who leaves, the fight is ended, the match is marked lost and the announcer's own
cleanup timer runs at once with the absent boxer as player. Their body stays in the world
until that is done. A living player hears the closing talk. A duel remembers its challenger
from the moment their things are put away: the duel scripts act for them, the others sit
out, and death or leaving returns the things immediately and clears the script's box
variable.

## Note
The timer numbers and variable slots used here are read from the shipped scripts.
