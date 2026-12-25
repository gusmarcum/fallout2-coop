# 088: A failed save destroys the save that was in the slot

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/savegame.cc` (`lsgPerformSaveGame`, `slotPutBackBackups`, `slotDropBackups`,
`savegameRecoverSlot`), `src/platform_compat.cc`, `src/server_admin.cc`, `src/server_boot.cc`,
`tools/issue_wire_proof.py` (`failsave`, `powercut`, `staleback`).

## Symptom
A full disk, a locked or read-only file or a crash in the middle of a save left the slot
empty or unloadable.

## Root cause
The quicksave and autosave erased the slot before writing into it. Several write and close
errors were ignored, and a save carried on after its backup had failed.

## Fix
No caller erases a slot first. The old files are set aside, and if that fails nothing is
written. The new save is written as `SAVE.TMP`, synced to disk and renamed to `SAVE.DAT`
last, so a `SAVE.DAT` that exists is a whole save. `savegameRecoverSlot` puts the backups
back when a slot has none, at boot and before a slot is read, listed or written. `SAVE.DAT`
is the first file set aside and the last put back. A backup that cannot be deleted, even
after its read-only bit is cleared (`compat_remove_readonly`), refuses the save: it would
later be put back over newer files.
