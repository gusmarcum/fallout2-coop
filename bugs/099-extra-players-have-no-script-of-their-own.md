# 099: Extra players have no script, so the G.E.C.K. is not seen

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_script_rules.cc` (`ServerPlayerScript`, `serverPartyCarrier`),
`src/proto_instance.cc` (`objectDrop`, `objectUseItemOnInternal`), `src/scripts.cc`,
`src/interpreter_extra.cc`, `tools/issue_wire_proof.py` (`geck`, `modself`).

## Symptom
With another player carrying the G.E.C.K. nobody got the experience and the game did not
record it as found. Players 2 and up could drop it. With the Restoration Project, books,
maps, holodisks and food used on oneself did nothing special for them.

## Root cause
`obj_dude` is the script of the first player's object alone. The extra bodies have no script,
and `obj_dude` looks only in that one pack.

## Fix
`ServerPlayerScript` lends the first player's script to an extra player while they drop
something or use something on themselves, with them as its owner, and puts the owner back.
Timers armed there remember the borrower. When `obj_dude` asks who carries the G.E.C.K.
(proto 366), any player who has it counts. A companion carrying it does not, as in the
original.

## Note
Other engine paths that run a player's own script need the same wrapper.
