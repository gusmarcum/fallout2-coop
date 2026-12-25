#ifndef LOAD_SAVE_GAME_H
#define LOAD_SAVE_GAME_H

namespace fallout {

enum class LoadSaveMode : int {
    FromMainMenu, // Special case - loading game from main menu.
    Normal, // Normal (full-screen) save/load screen.
    Quick, // Quick load/save.
};

void _InitLoadSave();
int lsgSaveGame(LoadSaveMode mode);
int lsgLoadGame(LoadSaveMode mode);
void lsgDevSetLoadGameSlot(int slot);
int lsgGetTotalSlotCount();
bool _isLoadingGame();
int mapIdBeingLoaded();
int MapDirErase(const char* path, const char* extension);

// `_ResetLoadSave` and `lsgInit` now live in savegame.h (core).

} // namespace fallout

#endif /* LOAD_SAVE_GAME_H */
