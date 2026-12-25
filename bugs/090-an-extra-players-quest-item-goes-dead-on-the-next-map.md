# 090: An extra player's quest item goes dead on the next map

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/party_member.cc` (`_partyMemberPrepLoad`, `_partyMemberPrepItemSaveAll`,
`partyOtherPlayersRepairItemScripts`), `src/object.cc` (`_obj_load_obj`),
`src/player_sheet.cc`, `tools/issue_wire_proof.py` (`itemscript`).

## Symptom
An item with a script of its own, such as Dr. Henry's serum, carried by player 2 or later,
answers "That does nothing." after a change of map. It can also act as another item.

## Root cause
The engine keeps the scripts of the dude's and the companions' items over a map change. The
other players' packs were not in that list. Their scripts went with the old map, and the
script number left on the item could belong to something else on the new one.

## Fix
The other players' items are saved and recovered with the dude's, nested containers
included. `_partyMemberItemSave` also writes the script's index into the item. A number that
leads nowhere, or to a script whose `ownerId` is another object, is dropped, and the script
is made again from the proto or from that index. The loader applies the same owner test on a
dedicated server.

## Note
Worlds saved before 2.0.2 are repaired on load by `partyOtherPlayersRepairItemScripts`.
