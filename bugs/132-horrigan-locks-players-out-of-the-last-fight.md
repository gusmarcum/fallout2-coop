# 132: Frank Horrigan locks players out of the last fight

**Status**: FIXED (2026-12-25), checked over the wire with two bot players.
**Files**: `src/server_script_rules.cc` (`serverLastFightDoor`).

## Symptom
Oil rig, entrance hall (`encfite`), after the sergeant's squad has opened the door of
Horrigan's room. The first player to step in is spoken to, the door shuts and locks, and
everybody who had not come through yet stands behind it for the whole fight. "Use" on the
door costs action points and does nothing, and no lock can be picked in a fight. When he
saw somebody through the open doorway, all the players were outside: nobody could get in
until the reactor went up.

## Root cause
`QCFRANK.ssl` closes and locks door 19280 in `talk_p_proc`, which runs the moment
`obj_can_see_obj(self_obj, dude_obj)` is true. In the original that is one person on their
way in.

## Fix
A rule on the script command `obj_lock`: when `qcfrank` locks that door, every player on
that floor who is still in the hall is placed on a free hex just inside the room, with
their companions, and is told "The door locks behind you.". The hall and the room share no
hex (checked on the map file with the door shut), column 80 is the door, so "still in the
hall" is exact. With one player, or with everybody already inside, nothing changes.
