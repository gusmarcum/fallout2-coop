# 129: The first player's body is killed while they are away

**Status**: Fixed in 2.0.2, covered by check `hostaway`.
**Files**: `src/server_players.cc` (`playerActorAway`), `src/combat.cc`, `src/combat_ai.cc`,
`src/interpreter_extra.cc`, `tools/issue_wire_proof.py` (`hostaway`).

## Symptom
The first player quit and the others played on. The first player's character stayed standing on
the map, enemies attacked it, and it was dead when its player came back.

## Root cause
The body of any other player who leaves is taken off the map. The engine needs the first one where
it is, so it stays. Nothing told the fight code that nobody was behind it.

## Fix
While the first player has no connection and somebody else does, the body is left out: enemies do
not pick it, blasts and stray shots do nothing to it, it does not keep a fight open and it does not
count as a living player. Everything is as before once the player is back. Poison and radiation run
on, as they do for the others.
