# 089: Goods on a trade table are destroyed by a map change

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/map.cc` (`mapSetBeforeUnloadHook`, `mapRunBeforeUnloadHook`, `mapLoad`),
`src/savegame.cc`, `src/server_worldmap.cc`, `src/server_main.cc`, `src/server_admin.cc`,
`tools/issue_wire_proof.py` (`tradekeep`).

## Symptom
Two players are trading and somebody takes the party to another map, or a save is loaded.
Everything on the two tables is gone.

## Root cause
Offered items are in nobody's pack while the trade is open. They are freed with the rest of
the world when it is torn down. The operator's `save` could also run during a trade, which
left the tables out of the save.

## Fix
The server installs a before-unload hook that cancels the trade, so everything goes back to
its owner. It runs in `mapLoad` ahead of the point where messages to the clients are
switched off, and in `lsgLoadGameInSlot`. `worldmapServerDriver` calls it itself, because it
frees the map's objects before `mapLoad` is reached. The operator's `save` is refused while a
trade is open.

## Note
Anything new that holds items outside an inventory needs the same hook, and any new path
that frees the world has to call `mapRunBeforeUnloadHook`.
