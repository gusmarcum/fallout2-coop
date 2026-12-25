# 091: A party that is all dead gets saved, or waits for ever

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_admin.cc` (`partyWiped`, `connectedAllDead`, `watchForAbandonedDead`,
`serverAutosaveTick`, `performQuickSave`), `tools/issue_wire_proof.py` (`wipesave`,
`abandoned`).

## Symptom
After a party wipe the server went back to a save in which everybody was already dead. When
the last living player left, the dead players stayed dead for good.

## Root cause
The autosave could run while the death screens were up. The wipe only started on a death,
and "somebody is alive" counted players who had left.

## Fix
`partyWiped` is true when nobody is alive, or when everybody connected is dead. Autosave,
quicksave and the operator's `save` refuse then. When a living player leaves and only dead
ones remain, they are told, warned again at 30 seconds, and the wipe runs after 120
seconds (`F2_WIPE_ABANDONED_SECS` shortens it for tests). A living player who comes back
cancels it. The count does not fire during a map change, a waiting new player or a boxing
match.

## Note
A dead player who is simply the first to reconnect starts no countdown, or every return
would reload the same save. They are told how to get on instead.
