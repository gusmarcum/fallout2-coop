# 138: Et Tu's Night Person works for one player only

**Status**: FIXED (2026-12-25), checked over the wire with three bot players in Fallout Et Tu.
**Files**: `src/server_script_rules.cc` (`serverNightSwitchGet`, `serverScreenChangedForOthers`,
`serverBeforeLevelUp`), `src/sfall_script_hooks.cc`, `src/sfall_global_scripts.cc`, `src/stat.cc`.
**Test**: `tools/client_screen_proof.py nighttwo` and `modtrait` (they need a folder with Et Tu)

## Symptom
The trait gives 2 Perception and 2 Intelligence at night, and 2 more skill points a level. With two
players who both have it, only one of them got any of it.

## Root cause
Et Tu's script (`gl_fo1mechanics`) does this itself. It keeps "the points of the night are given" in
one global variable (4988) for the whole game, and it looked at one player only: the one it had
first changed the numbers of. The skill points a level are not saved, and after a load the script
gave them back to one player.

## Fix
That variable is kept for each player, and saved with the world. A world from an older version keeps
what it had, for the player it was about. After a change of screen the script's two steps about a
player's traits run for every player who is there, and once more right before somebody gains a
level, so a load in between costs nobody their skill points.
