# 108: Pack lines and resting treat everybody as one player

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_control.cc` (`refusedWhileOthersBusy`), `src/server_players.h`
(`PlayerInteractionNameScope`), `src/party_member.cc` (`otherPlayersMaxWound`),
`src/item.cc`, `src/proto_instance.cc`, `src/rest.cc`, `tools/issue_wire_proof.py`
(`useline`, `restparty`, `restbusy`).

## Symptom
Everybody read "You read the book" as their own. "Rest until party healed" passed no time
while only a teammate was hurt. A player could rest or read while another was talking or
trading.

## Root cause
Inventory verbs named no acting player for the lines they printed. The healing test looked
at companions only. The original never needs to guard time against another player's screen.

## Fix
Inventory verbs run under a name scope, and map update scripts run under an empty one. The
others are told that somebody is reading. The rest test includes living, connected players
who can heal. Rest and books are refused during another's conversation or trade, with the
name. The healing rest stops after 240 rounds or at death, since poison could keep it going
for ever.
