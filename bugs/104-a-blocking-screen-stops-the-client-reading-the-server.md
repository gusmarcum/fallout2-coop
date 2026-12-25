# 104: A blocking screen stops the client reading the server

**Status**: FIXED (2026-12-25), proven on a sandbox with the real client; not yet confirmed in
live play.
**Files**: `src/client_net.cc` (`viewerServiceTicker`, `onMovieBegin`, `onMovieStop`,
`clientViewerPlayPendingMovie`, `showPendingEncounterPrompt`), `src/main.cc`,
`src/worldmap_ui.cc`, `tools/client_screen_proof.py` (`elevator`, `movies`).

## Symptom
Behind the elevator panel the world stood still and nothing could close it. Another player's
skip did not end a movie for you.

## Root cause
These screens run their own loops. The wire is only serviced there for the modes in
`kViewerModalMask`, and the elevator was not one. The movie was played from inside the
network pump, which cannot be entered again, so the stop message was read only afterwards.

## Fix
The elevator mode is in the mask. It closes when a fight starts, the map changes or you die.
A movie is now only latched when its message arrives, and the main loop or world map plays
it under `GameMode::kViewerHold`, where the ticker only reads the wire. A box over the plain
map uses the same mode.

## Note
A new blocking screen on the client needs a mode in that mask, or it freezes.
