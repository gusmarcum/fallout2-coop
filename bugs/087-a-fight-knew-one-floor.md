# 087: A fight knew one floor

**Status**: FIXED (2026-12-24), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/combat.cc` (`combatSpansFloors`, `combatRosterCreate`,
`combatRosterAddNewFloors`, `combatFloorChangeEndsFight`), `src/combat_ai.cc`,
`src/object.cc`, `src/presenter_network.cc`, `tools/issue_wire_proof.py` (`twofloors`).

## Symptom
GitHub issue 98: with the party on two floors of a map, a player on the other floor is not
in the fight, or enemies are "adjacent" to somebody a floor above them.

## Root cause
The engine has one player, so a fight has one floor: the one that player is on. The roster,
the distances and the check that ends a fight all assume it. With several players it was the
floor of whoever changed floors last.

## Fix
With more than one player, everybody on every floor a living player is on is on the roster. A
floor a player walks to in mid-fight is added between two rounds. Two people on different
floors are out of each other's reach for everything. Alone, nothing has changed.
