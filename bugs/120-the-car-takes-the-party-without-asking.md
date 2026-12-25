# 120: The car takes the party away without asking

**Status**: Fixed in 2.0.2, covered by check `askcar`.
**Files**: `src/proto_instance.cc` (`objectUse`), `src/server_exit.cc` (`holdExit`, `go`,
`carStillHere`, `serverExitTick`), `src/map.cc` (`mapExitGateHolds`),
`tools/issue_wire_proof.py` (`askcar`).

## Symptom
With "ask before leaving" on, a player who used the car moved the whole party to the travel
map at once.

## Root cause
Using the car runs its script, which orders the trip, and trips a script orders do not ask.

## Fix
`objectUse` asks the exit question before the car's script runs, if the car is repaired and
has fuel. On a yes the car is used again. On a no nothing has happened. The question is
dropped if the car or the player who used it is gone.
