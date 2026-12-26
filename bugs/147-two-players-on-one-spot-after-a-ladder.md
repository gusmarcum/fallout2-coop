# 147: Two players stand on the same spot after a ladder

**Seen:** Fallout Sonora, the Rangers' base and the fort at Puerto Penasco. Both players climb the same
ladder, and both end up on the same hex.

**Cause:** a ladder or a stair that stays on the map puts its user on one fixed hex
(`useLadderUp`, `useLadderDown`, `useStairs` in `proto_instance.cc`) without looking who stands there. Alone
nobody ever does. Elevators and changing maps already looked for a free hex, these did not. Fallout 2
has ladders like that too.

**Fix:** if somebody stands on that hex, a player on a server steps off on the nearest free one that can be
walked to. Nothing changes for one player, for other characters, or without a server.

**Checked:** the fort's ladders from the same save, four climbs with both players: on the same hex four times before, never
with the fix, and both walk on afterwards.
