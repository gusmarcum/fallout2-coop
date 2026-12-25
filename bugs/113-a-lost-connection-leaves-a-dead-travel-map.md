# 113: A lost connection leaves the client on a dead travel map

**Status**: Fixed in 2.0.2, covered by check `lostmap`.
**Files**: `src/client_net.cc` (`viewerServiceTicker`), `tools/client_screen_proof.py`
(`lostmap`).

## Symptom
The server stopped while the travel map was open. Nothing closed the map and the game had to
be killed.

## Root cause
The ticker closes a screen by sending it Esc. On the streamed travel map Esc only asks the
server to close it, and there was no server any more.

## Fix
When the pump fails on the travel map, `gWorldmapStreaming` is cleared, which ends the screen
without a keystroke. The lost connection box of note 106 then follows.
