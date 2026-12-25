# 095: Dynamite cannot be used on the things that need it

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_control.cc` (`useitemon` in `serverControlLine`),
`tools/issue_wire_proof.py` (`cartcharge`).

## Symptom
Using dynamite or plastic explosive on the mine cart at the Military Base entrance, or on a
door that takes a charge, answered "Arm the explosive and drop it instead." The way through
that the script offers was closed.

## Root cause
The server rejected every explosive sent with `useitemon`, on the idea that explosives only
have the arm and drop path. In the original, using a charge on an object asks that object's
script, and several scripts take it.

## Fix
The rejection is removed. Explosives go through the same interaction as any other item used
on something: walk up, then ask the target's script. Using a charge on a thing never opens
the timer box, so this cannot arm one by mistake. Arming and dropping is unchanged.

## Note
A server side rule that refuses a whole class of item should first be checked against the
map scripts that expect that item. An object script's `use_obj_on_p_proc` is where such
demands live, and nothing in the engine lists them.
