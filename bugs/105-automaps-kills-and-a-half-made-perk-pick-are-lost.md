# 105: Automaps, the Kills list and a half made perk pick are lost

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players and the real client;
not yet confirmed in live play.
**Files**: `src/automap.cc` (`automapUseCoopFile`, `automapKeepExplored`),
`src/server_loop.cc` (`killCountsEmit`), `src/sheet_intent.cc` (`sheetEditAbandon`,
`sheetEditAfterLoad`), `src/ce_save_game.cc`, `tools/issue_wire_proof.py` (`kills`,
`perkdrop`), `tools/client_screen_proof.py` (`automapkeep`).

## Symptom
Automaps were empty after restarting the game. The Kills list stayed empty. Leaving or
loading while picking Tag! or Mutate! lost the pick.

## Root cause
The client kept automaps in the file a new game clears. Kill counts are in no object or
sheet, so they were never sent. The pending choice lived only in server memory.

## Fix
Each client keeps one automap file per world and character, and only adds to it. A world has
an id, saved in the appendix and sent ahead of the join data. Kill counts are sent with
every baseline and on change. A pending choice is saved, and is handed back as a perk to
pick after a load or when its player leaves.

## Note
The world id is a new tail section behind its own magic, so older saves still load.
