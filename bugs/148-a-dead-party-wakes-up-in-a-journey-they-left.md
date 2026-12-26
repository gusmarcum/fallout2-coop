# 148: A dead party wakes up in a journey they had left

**Seen:** a server started from an older save, with newer saves still on disk. Everybody died a few minutes
later, before the first autosave, and the party woke up in the newest save on disk. That one belonged to the
journey the host had just gone back from. The same happens after loading an older save while playing. A new
world with old saves beside it was worse: the party woke up in the old world.

**Cause:** when everybody is dead, the server loads the save with the newest file time
(`newestSaveSlot` in `server_admin.cc`). It never asked whether the party had anything to do with it.

**Fix:** when a world starts and when somebody loads a save, the server notes which saves are already there.
After that only the save it was started from and the ones written since then count. Dying again and again
([130](130-a-party-that-dies-right-after-a-save-dies-there-forever.md)) can go back to the save it was started from
too, even one from an earlier evening. With no save of its own the party gets back up where it fell, as before.

**Checked:** `oldjourney` in `tools/issue_wire_proof.py`: started from an older save, loaded an older one while
playing, and a new world beside old saves. 2.0.4 goes to the wrong save in all three.
