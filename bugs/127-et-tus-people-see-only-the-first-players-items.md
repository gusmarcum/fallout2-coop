# 127: Et Tu's people see only the first player's quest items

**Status**: Fixed in 2.0.2, covered by check `ettuitems` (run on Fallout Et Tu).
**Files**: `src/sfall_opcodes.cc` (`op_party_member_list`), `tools/issue_wire_proof.py`
(`ettuitems`).

## Symptom
Cabbot did not see the holodisk, and others did not see the urn, the farm parts or the motivator,
when the second or a later player carried it, even when that player was the one talking.

## Root cause
The scripts look through sfall's `party_member_list`, which held the first player and the
companions.

## Fix
Inside the two script procedures that look for an item and take it, the list holds every living,
connected player, with the one who acts first. Every other use of the list counts or changes
companions and sees what it saw before.
