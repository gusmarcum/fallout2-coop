# 146: Sonora stops the party for a scene that is not in it

**Seen:** Fallout Sonora, travelling after day 35. The party lands on an empty map, nobody can do
anything for two minutes, then you can walk off it and go on.

**Cause:** Fallout 2 shows Frank Horrigan and a family at a farm on the first trip after 35 days
(`worldmap.cc`). The engine does it in every game. Sonora has nothing on that map, so the scene never ends and
the server gives the controls back only when its own time limit is up.

**Fix:** the engine's own switch for that scene is on when the game is Sonora (`sfall_callbacks.cc`), for a
new world and for one that is loaded. The settings file we add for Sonora says it as well
(`dist/extras/sonora/data/config/game#patch.cfg`), but nobody has to copy it again.

**Checked:** two bots, the same save, day 53, the settings file of 2.0.2: 129 seconds on the empty map before,
straight to Flagstaff in 30 seconds with the fix.
