# 112: The pulse of Gecko's sabotaged reactor hurts one player

**Status**: Fixed in 2.0.2, covered by check `mapharm`.
**Files**: `src/scripts.cc` (`scriptExecProc`), `src/interpreter_extra.cc`
(`scriptHarmReplay`, `scriptHarmStep`, `scriptHarmStoreVar`), `tools/issue_wire_proof.py`
(`mapharm`).

## Symptom
The pulse of the sabotaged reactor hit one player, also with the replay of note 096 in place.

## Root cause
The script pulses on every third count and then starts the count over. The other players'
replay ran after the real run, so it read a counter that had already moved on.

## Fix
The replays run before the real run. Map and global variables they store count for as long as
the replay lasts and are put back after it.
