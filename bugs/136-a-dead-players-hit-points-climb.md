# 136: A dead player's hit points climb while the others travel

**Status**: FIXED (2026-12-25), checked over the wire with two bot players.
**Files**: `src/combat.cc` (`_set_new_results`), `src/party_member.cc` (`_partyMemberRestingHeal`).

## Symptom
A player died in a fight on the road and the other one walked on without a revive. The dead
player's counter went from 6 to 129 hit points on the way, and they were still dead.

## Root cause
Two things that cannot happen in the original, where the death of the player ends the game.
A critical can kill outright: it marks the target as dead and takes only its own damage, so
hit points can be left over. And the healing for every three hours on the road or at rest went
to every player, the dead ones too.

## Fix
A player who is marked as dead in a fight has no hit points left, and the dead do not heal.
A revive gives one hit point, as before.
