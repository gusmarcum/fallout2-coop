# 124: Players are placed behind a wall

**Status**: Fixed in 2.0.2, covered by check `placewalk`.
**Files**: `src/server_players.cc` (`playerActorFindFreeTileNear`), `src/server_boot.cc`,
`src/elevator_data.cc`, `tools/issue_wire_proof.py` (`placewalk`).

## Symptom
With a big party some players arrived outside a cave, in a closed corner or in the next room, and
could not walk to the others. With eight players it happened on 17 arrival points of Fallout 2 and
on 23 of the Restoration Project. With four players it was rare.

## Root cause
The place for the second and every later player was the first free tile on six straight lines
around the first player, up to six tiles out. Nothing asked whether one can walk there.

## Fix
The search now goes outward from the first player one step at a time over tiles one can walk. An
unlocked door counts as open and a creature takes its tile without closing the way past it. When
no such tile is free, the player shares the first one's tile. Login, map changes, elevators and
the encounter maps use the same search.
