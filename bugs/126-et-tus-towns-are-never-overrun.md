# 126: Et Tu's towns are never overrun

**Status**: Fixed in 2.0.2, covered by check `invasion` (run on Fallout Et Tu).
**Files**: `src/sfall_global_scripts.cc` (`sfall_gl_scr_process_server`,
`sfall_gl_scr_process_main`), `tools/issue_wire_proof.py` (`invasion`).

## Symptom
The mutants of Fallout Et Tu never took a town, however long the party travelled.

## Root cause
A global script says where it runs: on the map, on the travel map, in both, or in "input" mode,
which runs wherever keys are read. The server's own loop left the last kind out. Such scripts got
a slow turn on maps from the client's loop and none at all on the travel map, where the days pass.

## Fix
The server runs "input" scripts in both places at the game's rate, and the client's loop leaves
global scripts alone on a server. A world that is already past a town's day sees it fall on the
next trip.
