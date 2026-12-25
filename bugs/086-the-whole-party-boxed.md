# 086: The whole party boxed

**Status**: FIXED (2026-12-24), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_script_rules.cc` (the match), `src/server_players.cc`
(`scriptContextDude`), `src/combat.cc` (`combatSessionPlayerTurnBegin`), `src/scripts.cc`,
`src/interpreter_extra.cc`, `tools/issue_wire_proof.py` (`boxring`, `boxear`, `boxdeath`).

## Symptom
GitHub issues 50 and 51: every player is moved into the ring in New Reno and gets turns. The
ear the Masticator bites off is in one player's pack and the lost Charisma is another's.

## Root cause
A script that moves "the player" moves the party (relocation rule). And a script that says
"the player" means whoever is nearest or acted last, which in a ring with an audience changes
from one line to the next.

## Fix
A match has one fighter, from the moment Stuart Little's script starts its first timer until
its last. For the three scripts of the match "the player" is that fighter. Nobody else is
moved. The others' turns are passed over as long as the fighter is getting turns. A fighter
who dies counts as lying down for those scripts, so the match ends as lost, and Stuart's
closing talk opens for somebody who is alive.

The original takes the victim's hit points off the chance of an ear: somebody with 300 hit
points never loses one.
