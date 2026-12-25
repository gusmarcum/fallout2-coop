# 125: The game overs of Et Tu and Sonora do nothing

**Status**: Fixed in 2.0.2, covered by check `lostgame` (run on Fallout Et Tu).
**Files**: `src/server_script_rules.cc` (`serverStoryLost`), `src/server_worldmap.cc`
(`worldmapServerDriver`), `tools/issue_wire_proof.py` (`lostgame`).

## Symptom
In Fallout Et Tu the water ran out, Vault 13 was overrun, the Military Base or the Cathedral blew
up around the party, or a player joined the Master, and the game went on as if nothing had
happened. In Sonora the same was true of two explosions.

## Root cause
The scripts end the game with `signal_end_game`. A dedicated server ignores that signal, because a
won game sends it too and the players may go on after the slides.

## Fix
The scripts that send the signal for a loss are listed by name. For those the party dies and the
newest save is loaded, as after any party wipe. If that save leads to the same end by itself, the
party is spared the second time and told so, or it would never stop. The check covers Et Tu's
water, countdown and invasion. The radscorpion cave, the Master, the Lieutenant and Sonora's tank
use the same rule and were not driven.
