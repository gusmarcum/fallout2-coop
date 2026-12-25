# 103: Exits, elevators and travel perks assume one player

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/script_request_handler_server.cc` (`townMap`), `src/elevator_data.cc`,
`src/proto_instance.cc`, `src/server_exit.cc`, `src/server_control.cc`,
`src/party_member.cc` (`partyGetBestPerkRank`), `src/worldmap.cc`,
`tools/issue_wire_proof.py` (`townexit`, `rideparty`, `askladder`, `travelperk`).

## Symptom
Exits marked "town map" did nothing. Companions of other players stayed behind on a lift.
A floor picked late moved the party from another map or out of a fight. Ladders ignored "ask
before leaving". Pathfinder, Scout and other travel perks only worked for the first player.

## Root cause
The server dropped the town map request. The elevator offer remembered no place. Only exit
grids asked the party, and the world map read the perks of `gDude`.

## Fix
A town map exit opens the world map. An elevator pick is refused if the rider is dead, in a
fight, or has left the spot. A ride within a map syncs the companions. A player's own climb
or ride to another map goes through the exit question, a script's does not. Travel perks use
the best rank among the living, connected players.
