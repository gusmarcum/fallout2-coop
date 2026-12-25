# 101: Friendly hits and charges count against the wrong player

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/combat.cc` (`combatPartyPairIgnored`, `_combat_should_end`),
`src/actions.cc` (`_report_explosion`), `src/queue.cc` (`explosionProcess`),
`src/proto_instance.cc` (`_obj_arm_explosive`), `tools/issue_wire_proof.py` (`teamhit`,
`charge`).

## Symptom
After one player hit or missed another, the fight often could not be ended with the enemies
dead. A player caught in another's blast attacked them. A charge set by player 2 counted as
the host's: no Demolition Expert, and the host was blamed.

## Root cause
The engine leaves its one player out of the grudge tests and never records hits between
party members. A charge's timer runs outside any player's turn, where `gDude` is the host.

## Fix
A hit between two of the party starts no grudge and keeps no fight open. Two players
fighting only each other carry on as before. A blast on a player by a player opens no fight
in their name. The explosion event carries the arming slot and runs with that player as
`gDude`.

## Note
A save does not keep the slot, so a charge still ticking after a load is the host's.
