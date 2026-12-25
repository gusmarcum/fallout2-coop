# 106: A mismatched or lost server closes the game without a word

**Status**: FIXED (2026-12-25), proven on a sandbox with the real client; not yet confirmed in
live play.
**Files**: `src/coop_data.cc`, `src/client_net.cc` (`onServerInfo`, `applyBlobOrFail`),
`src/main.cc` (`viewerTellWhyItEnded`), `src/server_loop.cc`,
`tools/client_screen_proof.py` (`lostbox`, `otherrelease`, `otherdata`, `otherfiles`,
`badworld`, `waitword`).

## Symptom
The window just vanished when the connection ended. A friend with another mod sat on a black
screen or got in with other data. Joining during world travel looked like a hang.

## Root cause
Nothing told the client which release or game data the server had, and no exit path showed a
reason.

## Fix
Ahead of the join data the server sends its release, a checksum of the list files both sides
must agree on, and the game's name. Another release or another game ends in a box, before
character creation. The same game with other files gets in with one line of warning. A world
that does not load ends in a box. After five seconds of waiting, the black screen says why.

## Note
`F2_ANY_GAME_DATA` switches the data check off. `F2_SERVER_RELEASE`, `F2_SERVER_GAME_NAME`
and `F2_SERVER_BAD_WORLD` are test hooks.
