# 121: A newcomer sees the first player's screen, or nothing, and is not told why

**Status**: Fixed in 2.0.2, covered by check `joinwait`.
**Files**: `src/server_control.cc` (`serverControlDrainPendingLogins`, `serverControlRefuseFull`,
`serverControlAnnounceWaiting`), `src/server_loop.cc` (`serverSetRebaselineHold`), `src/main.cc`
(`viewerDrawHeld`), `tools/issue_wire_proof.py` (`joinwait`).

## Symptom
Somebody who joined during a fight saw the first player's bar and nothing they clicked worked.
Somebody who joined while two players traded closed the trade for them. A ninth name in a world
got no answer at all and could only watch.

## Root cause
A login is held until the fight is over, but only the server's log said so. The world was sent
to the new game anyway, with the first player as its own. A join also asks for a fresh copy of
the world for everybody, and that closes the screens of a trade. A login that found no free
character ended in a line in the log.

## Fix
A game whose character is not in the world yet covers the screen and says what it waits for. The
others get one line with the name. The fresh copy of the world waits until a trade is over, and
the trade's own time limit bounds that. A name with no free character gets account state 2, a box
says so and the game closes. An older game ignores that state and is closed after two seconds.
