# 139: a mod's elevators lead to Fallout 2's floors

**Status**: FIXED (2026-12-26), checked over the wire with two bot players in Fallout Et Tu.
**Files**: `src/server_boot.cc`, `src/elevator_data.cc`.

## Symptom
In Et Tu every elevator took the players to a wrong map. The one in the vault under Necropolis, where
the water chip is, ended in the Los Angeles Adytum. The one in Vault 13 ended in the Glow, so nobody
could reach the Overseer and the main story stopped there.

## Root cause
Where each button leads is a table. A mod can bring its own in the file that `ElevatorsFile` in
`ddraw.ini` names, and Et Tu does. The game window reads that file when it starts, but in co-op the
server moves the riders, and the server never read it. It went by the table of Fallout 2.

## Fix
The server reads the file when it starts, the same way the game window does. Without such a file (Fallout 2,
the Restoration Project) nothing changes.
