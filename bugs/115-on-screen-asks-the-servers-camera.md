# 115: "Is it on screen" asks the server's camera

**Status**: Fixed in 2.0.2, covered by check `onscreen`.
**Files**: `src/interpreter_extra.cc` (`playersSee`, `tileIsVisible`, `opObjectOnScreen`),
`tools/issue_wire_proof.py` (`onscreen`).

## Symptom
Scenes that wait to be seen never started far from the map's entrance. Near the entrance they
ran with nobody there.

## Root cause
The scripts' visibility questions used the server's own view, which stays where the party
came in and is nobody's screen.

## Fix
On a dedicated server a tile or object is on screen if it falls in a 640 by 380 view around a
connected, living player. The dead count only when no living player is left. An object with
no tile of its own is on nobody's screen.
