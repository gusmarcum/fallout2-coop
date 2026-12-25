# 102: The oil rig countdown ends and nothing happens

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_script_rules.cc` (`serverRigBlows`, `serverCountdownAfterWipe`),
`src/interpreter_extra.cc` (`opPlayGameMovie`), `src/server_admin.cc`,
`tools/issue_wire_proof.py` (`rigblows`).

## Symptom
The party was still on the rig when the time ran out. The explosion movie played over and
over and nothing else happened.

## Root cause
The map scripts signal the end of the game at that point, and a dedicated server does not
end. They ask again on every update.

## Fix
When one of the six rig maps' scripts signals the end with the countdown expired, the living
players are killed and the ordinary party wipe reloads the last save. The movie is not
played again while nobody is alive. If the loaded save has less than five minutes left after
such a wipe, the countdown is set back to five and the players are told.

## Note
The variable number (498) means something else in another game, which is why the hook checks
the script's name before anything.
