# 116: A companion who joins by itself gets the wrong owner

**Status**: Fixed in 2.0.2, covered by check `dogowner`.
**Files**: `src/server_script_rules.cc` (`serverCompanionNoteOwner`, `serverCompanionOwner`,
`serverLaddiePromised`), `src/interpreter_extra.cc` (`opCreateObject`, `opPartyAdd`,
`opPartyRemove`), `tools/issue_wire_proof.py` (`dogowner`).

## Symptom
The repaired Navarro dog (K-9), Laddie and Goris putting himself back into the party followed
the first player, or whoever stood closest.

## Root cause
These join from their own script at a later moment, when no player is acting.

## Fix
The server remembers an owner: whoever's action created the critter, whoever Balthas promised
Laddie to, or whoever had the companion when a script took it out of the party. `opPartyAdd`
uses that player when nobody is acting and they are connected.

## Note
The check covers the repaired dog only, not Laddie or Goris. The remembered owners are not
written into the save.
