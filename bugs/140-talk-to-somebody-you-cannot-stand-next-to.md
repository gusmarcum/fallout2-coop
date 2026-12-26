# 140: you cannot talk to somebody you cannot stand next to

**Status**: FIXED (2026-12-26), checked over the wire with two bot players in Fallout Et Tu.
**File**: `src/server_control.cc` (`interactionTalkAcross`).

## Symptom
Talking to Et Tu's Overseer only said "You cannot get there." He sits on a chair that is walled in on
all sides, and the nearest place to stand is 3 hexes away. He takes the water chip and gives the last two
quests, so the main story could not go on.

## Root cause
Bug 001 made a talk wait until the player stands next to the person, because it used to open while the
player was still running. For somebody who cannot be reached, that moment never comes. The original
only asks for a clear line and fewer than 9 hexes.

## Fix
The player still walks up first. If the walk is over, or there is no way at all, and the person is
fewer than 9 hexes away with a clear line, the talk opens from where the player stands. A trade between
players still needs them next to each other.
