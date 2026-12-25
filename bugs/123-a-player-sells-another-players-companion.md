# 123: A player sells another player's companion

**Status**: Fixed in 2.0.2, covered by check `slavesale`.
**Files**: `src/server_script_rules.cc` (`serverCompanionNotForSale`), `src/interpreter_extra.cc`
(`opGetPartyMember`), `tools/issue_wire_proof.py` (`slavesale`).

## Symptom
Metzger, Big Jesus Mordino and Barkus bought any companion in the party from whoever talked to
them. The owner was not asked, and the companion was gone with everything they carried.

## Root cause
The three scripts ask `party_member_obj` for each companion they know. The party list holds the
companions of every player.

## Fix
For these three scripts a companion who follows another player is not in the party, and is not
counted in its size either. Other scripts see every companion as before. The check drives Mordino.
