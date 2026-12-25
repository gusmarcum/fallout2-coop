# 092: Input from one connection can crash or stall the server

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_net.cc` (`SocketByteSink::pollInbound`,
`CommandListener::pollCommands`), `src/worldmap.cc` (`wmPartyInitWalking`),
`tools/issue_wire_proof.py` (`dupkick`, `flood`, `wmclamp`).

## Symptom
A second login under a name already in play could crash the server if that connection
closed at once. A client sending without pause froze the game. A world map destination off
the map was accepted.

## Root cause
`pollInbound` assumed that handling a line never changes the client list, but a duplicate
login is kicked from inside it, and a send can drop a stalled reader. The read loop ran for
as long as the socket had data. The destination was used unchecked as a place on the tile
table.

## Fix
After each line the client is checked with `hasSession`, and after the loop it is found again
by session id before the index moves on. Both listeners read at most `kMaxReadPerPoll` bytes
from one connection per poll and leave the rest in the socket. `wmPartyInitWalking` clamps
the destination to the map.

## Note
Anything called from `onLine` may remove clients. No reference or index into `_clients` may
be held across it.
