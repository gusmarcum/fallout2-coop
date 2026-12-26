# 141: one player gives up to a mutant and the others stay behind

**Status**: FIXED (2026-12-26), checked over the wire with two bot players in Fallout Et Tu.
**File**: `src/interpreter_extra.cc` (`opOverrideMapStart`).

## Symptom
In Et Tu's Military Base a mutant offers to take you to the Lieutenant. When one player gave up, only
that player was taken, to another floor, and the other one was left alone behind the force fields.

## Root cause
A script that moves a player moves everybody, but only when it uses `move_to`. This mutant's script
uses `override_map_start`, which is meant for the moment a map opens, where the other players
are seated afterwards. In the middle of play nobody did that.

## Fix
`override_map_start` in the middle of play brings the other players and their companions along, the same way
`move_to` does. While a map is opening nothing changes. Fallout 2's own scripts only use it there.
