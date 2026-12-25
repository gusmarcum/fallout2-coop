# 100: Storing a spare takes the one that is in use

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_control.cc` (`serverControlLootMove`, the loot verbs),
`src/server_trade.cc` (`findItemByPid`), `src/inventory_ui.cc`
(`_steal_find_item_by_pid`), `tools/issue_wire_proof.py` (`wornput`, `lootgear`,
`lockedbox`).

## Symptom
Putting a second copy of a worn armor or held weapon into a locker, body or pocket took the
one in use, and the armor's protection stayed. Armor taken off a dead player left them its
protection. Take All picked up creatures' built-in weapons. A modified client could empty a
locked container.

## Root cause
The verbs name an item by proto id and took the first match. A plain `itemMove` does not
undo armor statistics, and nothing checked hidden items or locks.

## Fix
`put` and planting skip equipped copies. A trade offer prefers a spare. Loot moves that take
worn armor off a player's body also remove its statistics and redraw the body bare. Take All
skips hidden items. A locked container is refused.

## Note
Vanilla never shows equipped or hidden items on these screens. A server verb has to apply
the same filters itself.
