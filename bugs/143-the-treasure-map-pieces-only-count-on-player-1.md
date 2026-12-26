# 143: Sonora's treasure map stays in pieces when two players carry them

**Seen:** v2.0.3, Fallout Sonora. The treasure at the lighthouse needs four pieces of a map. With two
pieces on player 1 and two on player 2 nothing happens, however long they wait. With all four on
player 1 the message comes within seconds and the pieces are used up.

**Cause:** the count is in the player's own script (`obj_dude`, `map_update_p_proc`), which only the
first player has: `obj_is_carrying_obj_pid(dude_obj, 447) >= 4`. The man who has the last piece
(`afgold`) asks the same of the player he talks to, with 3.

**Fix:** `serverPartyGatherPieces` (`server_script_rules.cc`), called before a script counts. For the
two scripts above, once the players together have enough, the one who is asked gets them all. The
script then counts, shows its message and takes the pieces away, as in single player. Fewer pieces
stay where they are. No other script or item is touched.

**Checked:** two bots, a new Sonora game, pieces split 2 and 2: nothing on v2.0.3 after 27 s, the whole
map at once with the fix, nobody has a piece left.
