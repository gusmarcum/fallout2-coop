# 114: The operator's quit is ignored under a conversation or on the travel map

**Status**: Fixed in 2.0.2, covered by check `quitwait`.
**Files**: `src/server_admin.cc` (`serverAdminQuitPending`), `src/server_main.cc` (the server
pumps in `main`), `tools/issue_wire_proof.py` (`quitwait`).

## Symptom
`quit` answered "shutting down" and the server kept running while a conversation was open or
the party was on the travel map.

## Root cause
`quit` is a pending request that the serve loop takes. A conversation, a trade, a movie, the
travel map and an encounter prompt each hold the beat in their own pump, and those only
looked at `gameTerminalQuitRequested`.

## Fix
Those pumps also end on `serverAdminQuitPending`.

## Note
The check covers the conversation and the travel map, not the trade, the movie or the
encounter prompt.
