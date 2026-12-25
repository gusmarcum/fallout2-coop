# 119: Watchers of a San Francisco duel get turns

**Status**: Fixed in 2.0.2, covered by check `duel`.
**Files**: `src/server_script_rules.cc` (`serverMatchWatched`, `serverMatchSitsOut`),
`src/combat.cc` (`combatSessionPlayerTurnBegin`), `tools/issue_wire_proof.py` (`duel`).

## Symptom
The players watching the Dragon's or Lo Pan's duel could act in the challenger's fight.

## Root cause
`combatSessionPlayerTurnBegin` passes over watchers only while the fighter is on the combat
list, and it looked for `serverMatchFighter`. That is the boxer, so in a duel there was none.

## Fix
`serverMatchWatched` returns the duel's challenger or the boxer, and the turn check looks for
that one. Merk's fight is left out, since Lenny goes for anyone in the basement.
