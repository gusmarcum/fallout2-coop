# 085: Stealing stopped the world for everybody

**Status**: FIXED (2026-12-24), proven on a sandbox with wire players and the real client;
not yet confirmed in live play.
**Files**: `src/inventory_ui.cc` (`stealSessionOpen`, `stealSessionTick`, `stealSessionMove`),
`src/client_net.cc`, `src/server_control.cc`, `src/scripts.cc`, `src/server_loop.cc`,
`tools/issue_wire_proof.py` (`stealalone`, `stealends`, `stealcaught`),
`tools/client_screen_proof.py` (`stealgear`, `corpseloot`).

## Symptom
GitHub issues 17 and 27: one player steals, the steal screen opens for everybody, and nobody
can do anything until it is closed.

## Root cause
By design: the session ran inside the script request, waiting for the thief's next move, as
a trade does. The server does nothing else while it waits.

## Fix
The session is a record the server looks at once a beat. Only the thief's client is given the
screen. The victim's scripts do not run while it is open, so they stand still. What the
victim wears and holds stays on them, and is left out of the thief's list by the client. The
session ends by itself when the two are too far apart, a fight or a conversation starts, the
map changes, either is gone or dead, or nothing has been moved for a long time.

## Note
The dice start from the same number each time a server starts. Seven runs of one proof in a
row are one throw, not seven. Give `F2_SERVER_SEED` different numbers to measure odds.
