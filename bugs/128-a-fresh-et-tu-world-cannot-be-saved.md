# 128: A fresh Fallout Et Tu world cannot be saved

**Status**: Fixed in 2.0.2. Shown by saving in a fresh folder with the build before and after the fix.
No automatic check: once a folder has been saved in, the fault cannot appear there again.
**Files**: `src/savegame.cc` (`savegameEnsureAutomapDb`).

## Symptom
On a server started in a new Et Tu folder every save failed, the autosave included, until
something in that folder had run the normal game once.

## Root cause
A save copies the loose file `MAPS\AUTOMAP.DB` and makes an empty one when there is none. Whether
there is one was asked through the game's file system, which also looks into archives. One of Et
Tu's archives carries that file, so none was made and the copy found nothing.

## Fix
The question is asked of the loose file.
