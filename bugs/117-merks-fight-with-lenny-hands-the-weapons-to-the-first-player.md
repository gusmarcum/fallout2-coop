# 117: Merk's fight with Lenny hands the weapons to the first player

**Status**: Fixed in 2.0.2, covered by check `lenny`.
**Files**: `src/server_script_rules.cc` (`serverLennyThings`, `serverLennyBegins`,
`serverLennyTalk`, `duelGiveBack`, `serverMatchMovesAlone`),
`src/script_request_handler_server.cc`, `tools/issue_wire_proof.py` (`lenny`).

## Symptom
A second player took the fight, and their weapons ended up with the first player.

## Root cause
Merk's script puts the fighter's weapons in his box and gives them back to "the player" in a
talk that opens by itself after Lenny is dead. The server gave that talk to the first player.

## Fix
The fight is remembered like a duel, from `attack_setup` on. The closing talk goes to the
fighter. Death or leaving gives the weapons back at once and shows the hidden companions.
Merk still moves the whole party to the basement and back.
