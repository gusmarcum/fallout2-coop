# 133: An opened door stays shut on screen while the person who opened it walks on

**Status**: FIXED (2026-12-25), checked with the real client (old one next to new one).
**Files**: `src/client_net.cc` (`presentationPump`, gate 1d and the recorded sequence case).

## Symptom
Somebody opens a door and keeps walking. In another player's game the door is drawn shut,
and people walk through it, until that person stands still for a moment. Nobody is blocked:
the door is open on the server.

## Root cause
Opening a door sends two recorded sequences with the same actor: the hand motion, then the
door's slide. Both wait until the actor's walk has been drawn, so that they are not shown
before the actor has reached the door. The wait had no end. Somebody who walks on right
away starts the next walk before the first sequence was let through, and the door waits for
that walk too, and for the next one.

The first try put a limit on the "is walking" wait alone. The door stayed shut just the same,
because the next check ("this actor is still busy with an animation") is true for a walk as well.

## Fix
Out of combat the wait ends after one second. A sequence that moves nobody but the walker
(the hand motion) is let go, since they have left the spot it belongs to; one that does not
move the walker (the door) is played. When the hand motion was shown, the door behind it
slides right after it. In a fight, and for sequences that move the walker and something else
(picking up, throwing), nothing changes.
