# 137: The pariah dog's bad luck lands on the wrong player

**Status**: FIXED (2026-12-25), checked over the wire with two bot players, in Fallout 2 and in
the Restoration Project.
**Files**: `src/server_script_rules.cc` (`serverJinxedPlayer`), `src/interpreter_extra.cc`,
`src/sfall_opcodes.cc` (`setScriptStat`).
**Test**: `tools/issue_wire_proof.py pariah`

## Symptom
The dog joins a player and takes their luck down to 1 until it dies. When another player killed
it, that player got the luck and the one with the curse kept it for good. In the Restoration
Project the first player could lose the luck in place of the one the dog had joined.
Sometimes the dog also stood still for ever after it had looked at somebody.

## Root cause
The script (`ECPARIAH`) writes to `dude_obj` every time. When the dog joins, that is the player it
looks at; when it dies, it is the player who killed it. The Restoration Project's version uses
sfall's `set_pc_base_stat`, which wrote to the first player whoever it was about.

The dog that stood still was an error in the script: it asks `tile_num_in_direction` for a tile
beside `dude_obj`, and passes the player instead of the player's tile. The engine ended the script
there. `ECDOGMET` has the same line.

## Fix
What this script does to luck, the Jinxed perk and the traits goes to the player who has the
perk, or who had it last. `set_pc_base_stat` and the three like it are about the player the script
runs for. `tile_num_in_direction` gives -1 for something that is not a tile, and the script goes on.
