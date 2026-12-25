# 118: A save during a fight forgets whose the put away things are

**Status**: Fixed in 2.0.2, covered by check `boxsave`.
**Files**: `src/server_script_rules.cc` (`serverMatchHoldsThings`), `src/server_admin.cc`
(`serverAutosaveTick`, `serverAdminLine`, `performQuickSave`), `tools/issue_wire_proof.py`
(`boxsave`, `lenny`).

## Symptom
A game saved during boxing, a San Francisco duel or Merk's fight and then loaded no longer
knew who the things in the box belonged to.

## Root cause
The fighter is remembered by the running server only, not in the save, and nothing stopped a
save while the things were away.

## Fix
Autosave, quicksave and the operator's `save` wait or refuse while `serverMatchHoldsThings`
is true, with a line that says why.
