# 084: The first player never counts as gone

**Status**: FIXED (2026-12-24) for the two places it mattered, proven on a sandbox with wire
players; not yet confirmed in live play.
**Files**: `src/server_control.cc` (where a slot is released), `src/inventory_ui.cc`
(`stealSessionTick`), `src/server_script_rules.cc` (`serverMatchPlayerLeft`),
`tools/issue_wire_proof.py` (`stealends`).

## Symptom
The first player opens somebody's pockets and closes the game. The steal session stayed
open for good, and the victim stood still for it.

## Root cause
`playerActorOnline(0)` is always true. The first player's body is the engine's own player
object and never leaves the map, so nothing that asks "is slot 0 online" ever hears no.

## Fix
What only one player can finish is ended where the server releases that player's slot, and
not by asking later. Anything new that waits for one player needs the same.
