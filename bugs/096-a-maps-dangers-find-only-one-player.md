# 096: A map's dangers find only one player

**Status**: FIXED (2026-12-25), proven on a sandbox with wire players; not yet confirmed in
live play.
**Files**: `src/scripts.cc` (`scriptExecProc`), `src/interpreter_extra.cc` (`scriptHarmStep`,
`scriptHarmReplay`), `src/interpreter.cc` (`programRunSandboxed`, `programOpcodeIsPlain`),
`tools/issue_wire_proof.py` (`mapharm`).

## Symptom
Sierra Army Depot's self-destruct and the hazard in its yard, the gas in the Broken Hills
mine and the radiation of the toxic waste encounter hit one player only.

## Root cause
A map script knows one `dude_obj` and runs once.

## Fix
After a map script's `map_enter`, `map_update` or timed procedure, it is run again for every
other living, connected player with that player as `dude_obj`, in a sandbox.
`critter_dmg`, `radiation_inc` and `poison` run only when aimed at that player. Questions run.
Deeds already done the first time (messages, variables, timers, explosions, experience) have
their arguments popped and are skipped. Stores to script variables are undone. Any other
opcode ends the run.

## Note
The list in `scriptHarmStep` is an allow list. A danger behind an unlisted opcode reaches
only one player, and `debugPrint` names the script and the opcode.
