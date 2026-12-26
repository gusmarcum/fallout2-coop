# 146: Sonora stops the party for a scene that is not in it

**Seen:** Fallout Sonora, travelling after day 35. The party lands on an empty map, nobody can do
anything for two minutes, then you can walk off it and go on.

**Cause:** Fallout 2 shows Frank Horrigan and a family at a farm on the first trip after 35 days
(`worldmap.cc`). The engine does it in every game. Sonora has nothing on that map, so the scene never ends and
the server gives the controls back only when its own time limit is up.

**Fix:** `disable_horrigan=1` in the settings file we add for Sonora
(`dist/extras/sonora/data/config/game#patch.cfg`). It counts for a running world too.
