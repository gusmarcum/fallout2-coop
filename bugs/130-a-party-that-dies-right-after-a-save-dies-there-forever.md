# 130. A party that dies right after a save dies there forever

**What happened.** Walking into a random encounter saves the game. When everybody died in that encounter, the server went back to the newest save, which was the first moment of the same ambush. If the fight could not be won, the party came back in front of the same guns every time. The person who runs the server can load an older save by hand, but players on a dedicated server cannot.

**How it was found.** Two test players met an Enclave patrol on the way to San Francisco and died in it nine times in a row.

**The fix.** The party gets two tries from each save. After that the server goes back one save further, and tells the players which one. A new save starts the count again. Only saves written since the server started are used, and only ones whose game clock is not ahead of the newest, so an old slot with a different world is never loaded by this rule. (`wipeReloadSlot` in `src/server_admin.cc`.)

**Checked.** Five deaths in a row on a test server: newest save twice, the one before it twice, then the one before that, and after a new save the newest one again.
