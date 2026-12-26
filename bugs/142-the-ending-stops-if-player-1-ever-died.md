# 142: Et Tu's countdown and ending stop if player 1 ever died

**Status**: FIXED (2026-12-26), checked over the wire with two bot players in Fallout Et Tu.
**Files**: `src/critter.cc` (`critterKill`), `src/combat.cc` (the end of a fight's damage).

## Symptom
Player 1 falls in a fight and the other player revives them. From then on the Cathedral's countdown never
starts, and the game's ending stops after the Overseer has talked. Loading a save brings both back.

## Root cause
A critter that dies loses its script. Alone that never matters for the player, because the game is
over. On a server the player can be revived, or lie there while the others go on, and nothing gave the script
back. Et Tu runs its countdown and its last scenes as timers on player 1's script. Fallout 2's own player
script has a few small timers there too.

## Fix
On a server a player who dies keeps the script. Everybody else still loses theirs.

## Check
The same save on both servers, in Vault 13 right before the ending:

| Player 1 | Before | After |
|---|---|---|
| never died | ending plays | ending plays |
| died and was revived | stops after the talk | ending plays |
| lies dead the whole time | not tried | ending plays |
