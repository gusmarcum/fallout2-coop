# 144: a player who arrives dead in a town is cleared away like an old corpse

**Status**: FIXED (2026-12-26), checked over the wire with two bot players, before and after.
**File**: `src/map.cc` (`_map_age_dead_critters`).

## Symptom
Player 2 died on the way, the party travelled on and came to a town nobody had seen for more than six
days. Player 2 could be revived there, but the bag was empty. Everything lay on the ground where the
party had arrived, the story's items too (a full bot run lost the tanker's FOB that way).

## Root cause
A map that is opened again after six days replaces its dead bodies with blood stains and drops what they
carried. The player's own body was left out (`obj != gDude`), but that is only player 1. The others who
arrived dead with the party were taken for old corpses of that map.

## Fix
No player is an old corpse of a map. Everybody else's body goes as before.

## Checked
A town visited, left, ten days later: player 2 dies on the way there. v2.0.3 before the fix: FOB, G.E.C.K.
and money on the ground, bag empty after the revive. With it: nothing on the ground, the bag is whole.
A player killed by a rocket keeps the bag in both.
