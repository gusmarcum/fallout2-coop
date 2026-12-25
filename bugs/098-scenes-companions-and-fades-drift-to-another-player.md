# 098: Scenes, companions and fades drift to another player

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/server_script_rules.cc` (`serverSceneTimerArmed`, `serverSceneTimerBegin`),
`src/scripts.cc` (`scriptEventProcess`), `src/interpreter_extra.cc` (`opAddTimerEvent`,
`opRemoveTimerEvent`, `opPartyAdd`, `opGameFadeIn`), `tools/issue_wire_proof.py`
(`gruthar`, `wedding`).

## Symptom
A scene started by an answer happened to whoever stood closest. Miria, Dogmeat and others
followed the first player. The later attack on Vault 13 was lost when another player
reported the computer fixed. A faded screen could stay black.

## Root cause
A timer forgets who started it. Only the first player has a script, so a timer "on the
player" armed for anybody else went nowhere. `party_add` read `gDude`, and a fade out and its
fade in can run in different procedures that disagree on the player.

## Fix
A timer of up to 100 ticks armed during a conversation remembers its player, and so do the
timers it arms, to a depth of 64. A timer on a player without a script goes on the first
player's. A recruit belongs to the player the script means. Faded slots are recorded, and
`gfade_in` lights those.
