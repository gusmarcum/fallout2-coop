# 135: Damage that nobody dealt reads "<None> attacks you."

**Status**: FIXED (2026-12-25), checked over the wire with two bot players.
**Files**: `src/combat_drain.cc` (`combatNarrateAttackHeader`).

## Symptom
Walking over an electric floor printed "<None> attacks you." in front of the line that tells
what the shock did.

## Root cause
Co-op names the attacker in a line of its own before each hit, so that everybody can follow a
fight. Damage from a script or a blast goes through the same code with a stand-in object as the
attacker. It has no proto, and so no name.

## Fix
No line about the attacker when there is none. The hit itself is told as always.
