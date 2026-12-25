# 110: A death keeps a drug's change for good, or stops what would wear off

**Status**: Fixed in 2.0.2, covered by check `drugdeath`.
**Files**: `src/item.cc` (`drugEffectEventsEndForDeath`, `drugEffectEndForDeath`),
`src/critter.cc` (`critterKill`), `src/combat.cc` (`_set_new_results`),
`tools/issue_wire_proof.py` (`drugdeath`).

## Symptom
A player who died while a drug worked and was revived kept its gain or loss for ever. After a
death in a fight, withdrawal and radiation sickness could stay on the player.

## Root cause
The engine drops a dead critter's timers, since the dead do not get up. A player does. The
timers that would have undone a drug went with them, and `_set_new_results` removed every
timer of the body.

## Fix
On a dedicated server a dying player gets the drug changes that are still to come at once,
without the random healing and poison part. A death in a fight removes only the knockout,
poison and script timers besides the drug ones. The others stay, as in other deaths.

## Note
The check compares stats. It does not look at the withdrawal or radiation timers. Characters
already changed by this stay as they are.
