#include "savegame.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <algorithm>

#include "automap.h"
#include "combat.h"
#include "combat_ai.h"
#include "ce_save_game.h"
#include "critter.h"
#include "db.h"
#include "debug.h"
#include "display_monitor.h"
#include "file_utils.h"
#include "game.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "game_sound.h"
#include "interface.h"
#include "item.h"
#include "loadsave.h"
#include "map.h"
#include "map_state_guard.h"
#include "memory.h"
#include "message.h"
#include "object.h"
#include "party_member.h"
#include "perk.h"
#include "pipboy.h"
#include "platform_compat.h"
#include "player_sheet.h"
#include "preferences.h"
#include "character_editor.h"
#include "proto.h"
#include "queue.h"
#include "random.h"
#include "scripts.h"
#include "settings.h"
#include "sfall_callbacks.h"
#include "sfall_ext.h"
#include "sfall_global_scripts.h"
#include "sfall_global_vars.h"
#include "skill.h"
#include "stat.h"
#include "tile.h"
#include "trait.h"
#include "version.h"
#include "worldmap.h"
#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

namespace fallout {

#define LOAD_SAVE_SIGNATURE "FALLOUT SAVE FILE"

#define LS_PREVIEW_WIDTH 224
#define LS_PREVIEW_HEIGHT 133
#define LS_PREVIEW_SIZE ((LS_PREVIEW_WIDTH) * (LS_PREVIEW_HEIGHT))

// NOTE: The following are "normalized" path components for "proto/critters" and
// "proto/items". The original code does not use uniform case for them (as
// opposed to other path components like MAPS, SAVE.DAT, etc). It does not have
// effect on Windows, but it's important on Linux and Mac, where filesystem is
// case-sensitive.

#define PROTO_DIR_NAME "proto"
#define CRITTERS_DIR_NAME "critters"
#define ITEMS_DIR_NAME "items"
#define PROTO_FILE_EXT "pro"

static int _DummyFunc(File* stream);
static int _PrepLoad(File* stream);
static int _EndLoad(File* stream);
static int _GameMap2Slot(File* stream);
static int _SlotMap2Game(File* stream);
static int _mygets(char* dest, File* stream);
static int _copy_file(const char* existingFileName, const char* newFileName);
static int _SaveBackup();
static void slotPath(char* path, size_t size, const char* name);
static bool slotDropBackups();
static void slotPutBackBackups();
static bool slotSync();
static int _RestoreSave();
static int _LoadObjDudeCid(File* stream);
static int _SaveObjDudeCid(File* stream);

typedef int LoadGameHandler(File* stream);
typedef int SaveGameHandler(File* stream);

// 0x5193EC
static SaveGameHandler* _master_save_list[LOAD_SAVE_HANDLER_COUNT] = {
    _DummyFunc,
    _SaveObjDudeCid,
    scriptsSaveGameGlobalVars,
    _GameMap2Slot,
    scriptsSaveGameGlobalVars,
    _obj_save_dude,
    critterSave,
    killsSave,
    skillsSave,
    randomSave,
    perksSave,
    combatSave,
    aiSave,
    statsSave,
    itemsSave,
    traitsSave,
    automapSave,
    preferencesSave,
    characterEditorSave,
    wmWorldMap_save,
    pipboySave,
    gameMoviesSave,
    skillsUsageSave,
    partyMembersSave,
    queueSave,
    interfaceSave,
    _DummyFunc,
};

// 0x519458
static LoadGameHandler* _master_load_list[LOAD_SAVE_HANDLER_COUNT] = {
    _PrepLoad,
    _LoadObjDudeCid,
    scriptsLoadGameGlobalVars,
    _SlotMap2Game,
    scriptsSkipGameGlobalVars,
    _obj_load_dude,
    critterLoad,
    killsLoad,
    skillsLoad,
    randomLoad,
    perksLoad,
    combatLoad,
    aiLoad,
    statsLoad,
    itemsLoad,
    traitsLoad,
    automapLoad,
    preferencesLoad,
    characterEditorLoad,
    wmWorldMap_load,
    pipboyLoad,
    gameMoviesLoad,
    skillsUsageLoad,
    partyMembersLoad,
    queueLoad,
    interfaceLoad,
    _EndLoad,
};

static const char* _patches = nullptr;
static int _slot_cursor = 0;
// The slot's two proto folders (party-member and party-item protos). Vanilla's save
// backup covers SAVE.DAT, the map .SAVs and the automap, and NOT these, although
// _GameMap2Slot writes them before the step that can fail. A failed save therefore
// left a slot whose SAVE.DAT and maps were restored but whose protos belonged to the
// world that failed to save, which the loader trusts and crashes on (bugs/020).
static const char* const kSlotProtoDirs[2] = {
    PROTO_DIR_NAME "\\" CRITTERS_DIR_NAME,
    PROTO_DIR_NAME "\\" ITEMS_DIR_NAME,
};
static const char* const kSlotProtoBackupExt = "prb";

// Rename every SAVEGAME\SLOTxx\<dir>\*.<fromExt> to .<toExt>; returns how many, or -1.
static int slotProtoRenameAll(int dirIndex, const char* fromExt, const char* toExt)
{
    char pattern[COMPAT_MAX_PATH];
    snprintf(pattern, sizeof(pattern), "%s\\%s%.2d\\%s\\*.%s", "SAVEGAME", "SLOT", _slot_cursor + 1, kSlotProtoDirs[dirIndex], fromExt);

    char** fileList;
    int fileListLength = fileNameListInit(pattern, &fileList);
    if (fileListLength == -1) {
        return -1;
    }

    int renamed = 0;
    for (int index = 0; index < fileListLength; index++) {
        char from[COMPAT_MAX_PATH];
        char to[COMPAT_MAX_PATH];
        snprintf(from, sizeof(from), "%s\\%s\\%s%.2d\\%s\\%s", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1, kSlotProtoDirs[dirIndex], fileList[index]);
        _strmfe(to, from, toExt);
        compat_remove(to);
        if (compat_rename(from, to) != 0) {
            fileNameListFree(&fileList, 0);
            return -1;
        }
        renamed++;
    }
    fileNameListFree(&fileList, 0);
    return renamed;
}

static void slotProtoEraseAll(int dirIndex, const char* ext)
{
    char dir[COMPAT_MAX_PATH];
    snprintf(dir, sizeof(dir), "%s\\%s%.2d\\%s\\", "SAVEGAME", "SLOT", _slot_cursor + 1, kSlotProtoDirs[dirIndex]);
    MapDirErase(dir, ext);
}

// A fresh DEDICATED world has no MAPS\AUTOMAP.DB: the automap is client presentation
// (automap.cc lives in f2_client, the server stubs automapSaveCurrent), and vanilla's
// client creates the file at game init. _GameMap2Slot copies that file into the slot
// and fails without it, so a server started on a fresh map could not save at all until
// a client in the same folder happened to create it (bugs/020). Write the same empty
// database automapCreate writes: version byte 1, size 1925, one offset per map and
// elevation, the first three maps -1 and the rest 0, exactly _defam.
static int savegameEnsureAutomapDb()
{
    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s\\%s", "MAPS", "AUTOMAP.DB");

    // The loose file is what _GameMap2Slot copies. A mod's archive may carry one too (Fallout
    // Et Tu's mountain maps do), which fileOpen would find.
    char loose[COMPAT_MAX_PATH];
    snprintf(loose, sizeof(loose), "%s\\%s", settings.system.master_patches_path.c_str(), path);
    compat_windows_path_to_native(loose);
    FILE* existing = compat_fopen(loose, "rb");
    if (existing != nullptr) {
        fclose(existing);
        return 0;
    }

    File* stream = fileOpen(path, "wb");
    if (stream == nullptr) {
        debugPrint("\nLOADSAVE: ** Error creating an empty automap database! **\n");
        return -1;
    }

    const int mapCount = 160; // AUTOMAP_MAP_COUNT
    const int elevationCount = 3; // ELEVATION_COUNT
    int rc = 0;
    if (fileWriteUInt8(stream, 1) == -1 || fileWriteInt32(stream, 1925) == -1) {
        rc = -1;
    }
    for (int map = 0; rc == 0 && map < mapCount; map++) {
        for (int elevation = 0; elevation < elevationCount; elevation++) {
            if (fileWriteInt32(stream, map < 3 ? -1 : 0) == -1) {
                rc = -1;
                break;
            }
        }
    }
    fileClose(stream);
    if (rc == 0) {
        debugPrint("\nLOADSAVE: created an empty automap database for a headless world.\n");
    }
    return rc;
}
static bool _loadingGame = false;
static int _loadingMapId = -1;
// kSaveSlotSpace, not 10: indices 10.. (directories SLOT11..) are the
// dedicated-server AUTOSAVE ROTATION window (server_admin.cc). They sit past
// everything the vanilla client's save/load screens enumerate (SLOT01..10),
// which is precisely what makes a periodic unattended save unable to clobber a
// real one. See savegame.h for why it is a window and not a single slot.
static LoadSaveSlotData _LSData[kSaveSlotHeaderCount];
static unsigned char* _snapshotBuf = nullptr;
static char _gmpath[COMPAT_MAX_PATH];
static char _str[COMPAT_MAX_PATH];
static char _str0[COMPAT_MAX_PATH];
static char _str1[COMPAT_MAX_PATH];
static char _str2[COMPAT_MAX_PATH];
static File* _flptr;
static int _ls_error_code;

void savegameSetSlot(int slot)
{
    _slot_cursor = slot;
}

int savegameGetSlot()
{
    return _slot_cursor;
}

void savegameSetPreviewBuffer(unsigned char* buffer)
{
    _snapshotBuf = buffer;
}

LoadSaveSlotData* savegameSlotData(int slot)
{
    return &(_LSData[slot]);
}

void savegameRefreshPatchesPath()
{
    _patches = settings.system.master_patches_path.c_str();
}

int savegameGetErrorCode()
{
    return _ls_error_code;
}

void savegameResetErrorCode()
{
    _ls_error_code = 0;
}

// Moved here from loadsave.cc with its only caller. The browser build's save
// files live in an IndexedDB-backed filesystem that has to be synced explicitly
// or the write is lost on reload, so the sync belongs with the writer, not with
// the slot-picker screen it used to sit next to.
#if defined(__EMSCRIPTEN__)
// clang-format off
EM_ASYNC_JS(void, do_save_idbfs_loadsave, (), {
    await new Promise((resolve, reject) => FS.syncfs(err => err ? reject(err) : resolve()))
});
// clang-format on
#endif

// 0x47D88C
int lsgPerformSaveGame()
{
    itemInitializePlayerAddictions();
    _ls_error_code = 0;
    gameMouseSetCursor(MOUSE_CURSOR_WAIT_PLANET);

    backgroundSoundPause();

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s", _patches, "SAVEGAME");
    compat_mkdir(_gmpath);

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s\\%s%.2d", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1);
    compat_mkdir(_gmpath);

    strcat(_gmpath, "\\" PROTO_DIR_NAME);
    compat_mkdir(_gmpath);

    char* protoBasePath = _gmpath + strlen(_gmpath);

    strcpy(protoBasePath, "\\" CRITTERS_DIR_NAME);
    compat_mkdir(_gmpath);

    strcpy(protoBasePath, "\\" ITEMS_DIR_NAME);
    compat_mkdir(_gmpath);

    savegameRecoverSlot(_slot_cursor);
    if (!slotDropBackups()) {
        fprintf(stderr, "LOADSAVE: slot %d has an old backup file that cannot be deleted (open in another program?), not saving over it\n", _slot_cursor + 1);
        backgroundSoundResume();
        return -1;
    }

    // Without the whole old save set aside there is nothing to go back to: do not
    // write over it.
    if (_SaveBackup() == -1) {
        debugPrint("\nLOADSAVE: ** Error backing up the save slot **\n");
        slotPutBackBackups();
        backgroundSoundResume();
        return -1;
    }

    // Written under another name and renamed when everything else is on disk, so a
    // SAVE.DAT that exists is a whole save.
    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s%.2d\\", "SAVEGAME", "SLOT", _slot_cursor + 1);
    strcat(_gmpath, "SAVE.TMP");

    debugPrint("\nLOADSAVE: Save name: %s\n", _gmpath);

    _flptr = fileOpen(_gmpath, "wb");
    if (_flptr == nullptr) {
        debugPrint("\nLOADSAVE: ** Error opening save game for writing! **\n");
        _RestoreSave();
        _partyMemberUnPrepSave();
        backgroundSoundResume();
        return -1;
    }

    long pos = fileTell(_flptr);
    if (lsgSaveHeaderInSlot(_flptr, _slot_cursor) == -1) {
        debugPrint("\nLOADSAVE: ** Error writing save game header! **\n");
        debugPrint("LOADSAVE: Save file header size written: %ld bytes.\n", fileTell(_flptr) - pos);
        fileClose(_flptr);
        _RestoreSave();
        _partyMemberUnPrepSave();
        backgroundSoundResume();
        return -1;
    }

    for (int index = 0; index < LOAD_SAVE_HANDLER_COUNT; index++) {
        long pos = fileTell(_flptr);
        SaveGameHandler* handler = _master_save_list[index];
        if (handler(_flptr) == -1) {
            debugPrint("\nLOADSAVE: ** Error writing save function #%d data! **\n", index);
            fileClose(_flptr);
            _RestoreSave();
            _partyMemberUnPrepSave();
            backgroundSoundResume();
            return -1;
        }

        debugPrint("LOADSAVE: Save function #%d data size written: %ld bytes.\n", index, fileTell(_flptr) - pos);
    }

    debugPrint("LOADSAVE: Total save data written: %ld bytes.\n", fileTell(_flptr));

    // Co-op tail: the extra player actors' bodies + sheets, after the 27 vanilla
    // handlers. Writes nothing (not even a magic) when there are no extras, so a
    // single-player save stays byte-identical to vanilla. No version bump — a
    // stock build still loads this as a host-only game (owner ruling 2026-07-21).
    if (playerActorAppendixSave(_flptr) == -1) {
        debugPrint("\nLOADSAVE: ** Error writing co-op actor appendix! **\n");
        fileClose(_flptr);
        _RestoreSave();
        _partyMemberUnPrepSave();
        backgroundSoundResume();
        return -1;
    }

    if (fileClose(_flptr) != 0) {
        debugPrint("\nLOADSAVE: ** Error finishing the save file (disk full?) **\n");
        _RestoreSave();
        _partyMemberUnPrepSave();
        backgroundSoundResume();
        return -1;
    }

    // SFALL: Save sfallgv.sav.
    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s%.2d\\", "SAVEGAME", "SLOT", _slot_cursor + 1);
    strcat(_gmpath, "sfallgv.sav");

    _flptr = fileOpen(_gmpath, "wb");
    bool sfallSaved = false;
    if (_flptr != nullptr) {
        sfallSaved = sfallSaveGameData(_flptr);
        sfallSaved = fileClose(_flptr) == 0 && sfallSaved;
    }
    if (!sfallSaved) {
        _RestoreSave();
        backgroundSoundResume();
        return -1;
    }

    char ceSavePath[COMPAT_MAX_PATH];
    snprintf(ceSavePath, sizeof(ceSavePath), "%s\\SAVEGAME\\SLOT%.2d\\ce.sav", _patches, _slot_cursor + 1);
    if (!ceSaveGameData(ceSavePath)) {
        debugPrint("LOADSAVE (CE): ** Error saving %s **\n", ceSavePath);
        _RestoreSave();
        backgroundSoundResume();
        return -1;
    }

    // Commit the rest and stat sections together, after the other save files.
    char sfallDbPath[COMPAT_MAX_PATH];
    char sfallDbTempPath[COMPAT_MAX_PATH];
    snprintf(sfallDbPath, sizeof(sfallDbPath), "%s\\SAVEGAME\\SLOT%.2d\\sfalldb.sav", _patches, _slot_cursor + 1);
    snprintf(sfallDbTempPath, sizeof(sfallDbTempPath), "%s\\SAVEGAME\\SLOT%.2d\\sfalldb.tmp", _patches, _slot_cursor + 1);
    snprintf(_gmpath, sizeof(_gmpath), "SAVEGAME\\SLOT%.2d\\sfalldb.tmp", _slot_cursor + 1);
    File* overridesStream = fileOpen(_gmpath, "wb");
    bool overridesSaved = false;
    if (overridesStream != nullptr) {
        overridesSaved = wmRestOverridesSave(overridesStream) && critterSavePersistentStats(overridesStream);
        overridesSaved = fileClose(overridesStream) == 0 && overridesSaved;
    }
    if (!overridesSaved || compat_rename(sfallDbTempPath, sfallDbPath) != 0) {
        compat_remove(sfallDbTempPath);
        debugPrint("LOADSAVE (SFALL): ** Error saving rest or critter stat overrides **\n");
        _RestoreSave();
        backgroundSoundResume();
        return -1;
    }

    char savePath[COMPAT_MAX_PATH];
    char saveTempPath[COMPAT_MAX_PATH];
    slotPath(savePath, sizeof(savePath), "SAVE.DAT");
    slotPath(saveTempPath, sizeof(saveTempPath), "SAVE.TMP");
    if (!slotSync() || compat_rename(saveTempPath, savePath) != 0) {
        debugPrint("\nLOADSAVE: ** Error putting SAVE.DAT in place **\n");
        _RestoreSave();
        backgroundSoundResume();
        return -1;
    }

#ifndef _WIN32
    slotPath(savePath, sizeof(savePath), "");
    compat_sync(savePath); // the rename itself
#endif

    slotDropBackups();

    // The "game saved" notification is raised by the caller: it reads the
    // slot-picker screen's message list, which a headless writer never loads.
    //
    // The IndexedDB flush is NOT part of that, and stays here. Upstream added it
    // next to the notification, so the carve-out reads as one deleted block and
    // takes both away with it; but syncing the browser's filesystem is what makes
    // the bytes this function just wrote survive a reload, and it belongs with the
    // write rather than with the screen that announces it. Every caller would
    // otherwise have to remember it, and upstream's own two callers do not.
#if defined(__EMSCRIPTEN__)
    do_save_idbfs_loadsave();
#endif

    backgroundSoundResume();

    return 0;
}

// 0x47DC60
bool _isLoadingGame()
{
    return _loadingGame;
}

// Moved here with lsgLoadGameInSlot, which is the only writer. Leaving the
// variable behind in loadsave.cc would have left two statics of this name: the
// one the load path sets, and the one mapIdBeingLoaded() reads. Nothing fails to
// link when that happens, game.cc just compares the map being loaded against a
// number that is always -1.
int mapIdBeingLoaded()
{
    return _loadingMapId;
}

// 0x47DC68
int lsgLoadGameInSlot(int slot)
{
    savegameRecoverSlot(slot);

    // Upstream's bound, sized to OUR array. Upstream added this check against
    // saveLoadTotalSlots, which is 100 for their paged slot screen; _LSData here
    // is kSaveSlotSpace entries because our extra slots are the server's autosave
    // rotation, not pages. The merge took upstream's line cleanly, since our side
    // had no check at all to conflict with, and the result read as a bounds check
    // while admitting slots 16..99 into a 16-element array. command.cc reaches
    // this with a console argument, so the index is externally chosen.
    if (slot < 0 || slot >= kSaveSlotHeaderCount) {
        return -1;
    }
    assert(slot == _slot_cursor);

    mapRunBeforeUnloadHook();

    _loadingGame = true;

    if (isInCombat()) {
        interfaceBarEndButtonsHide(false);
        _combat_over_from_load();
        gameMouseSetCursor(MOUSE_CURSOR_WAIT_PLANET);
    }

    // SFALL: Call "before start" event
    sfallOnBeforeGameStart();

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s%.2d\\", "SAVEGAME", "SLOT", _slot_cursor + 1);
    strcat(_gmpath, "SAVE.DAT");

    _flptr = fileOpen(_gmpath, "rb");
    if (_flptr == nullptr) {
        debugPrint("\nLOADSAVE: ** Error opening load game file for reading! **\n");
        _loadingGame = false;
        return -1;
    }

    long pos = fileTell(_flptr);
    if (lsgLoadHeaderInSlot(_flptr, slot) == -1) {
        debugPrint("\nLOADSAVE: ** Error reading save  game header! **\n");
        // ►► ALSO stderr: on the dedicated server debugPrint goes nowhere, so a failed
        // load reported ONE line ("boot failed for slot N") and named neither the
        // section nor the file. Which of these three branches fired is the entire
        // diagnosis, and it costs nothing to say on a path that is already fatal.
        fprintf(stderr, "LOADSAVE: slot %d FAILED reading the HEADER of '%s'\n", slot + 1, _gmpath);
        fileClose(_flptr);
        gameReset();
        _loadingGame = false;
        return -1;
    }

    LoadSaveSlotData* ptr = &(_LSData[slot]);
    _loadingMapId = _LSData[slot].map;
    debugPrint("\nLOADSAVE: Load name: %s\n", ptr->description);

    debugPrint("LOADSAVE: Load file header size read: %ld bytes.\n", fileTell(_flptr) - pos);

    for (int index = 0; index < LOAD_SAVE_HANDLER_COUNT; index += 1) {
        long pos = fileTell(_flptr);
        LoadGameHandler* handler = _master_load_list[index];
        if (handler(_flptr) == -1) {
            debugPrint("\nLOADSAVE: ** Error reading load function #%d data! **\n", index);
            fprintf(stderr, "LOADSAVE: slot %d FAILED in load handler #%d at byte %ld of '%s'\n",
                slot + 1, index, pos, _gmpath);
            int v12 = fileTell(_flptr);
            debugPrint("LOADSAVE: Load function #%d data size read: %ld bytes.\n", index, fileTell(_flptr) - pos);
            fileClose(_flptr);
            gameReset();
            _loadingGame = false;
            _loadingMapId = -1;
            return -1;
        }

        debugPrint("LOADSAVE: Load function #%d data size read: %ld bytes.\n", index, fileTell(_flptr) - pos);
    }

    _loadingMapId = -1;

    debugPrint("LOADSAVE: Total load data read: %ld bytes.\n", fileTell(_flptr));

    // Co-op tail: reconstruct the extra player actors and apply every actor's
    // sheet. Reached with the map present (_SlotMap2Game loaded it inside the
    // handler loop) and the host restored (_obj_load_dude), which is what the
    // extras are placed on and sheet slot 0 aliases. A no-op (returns 0) on a
    // vanilla/single-player save, which ends right here at EOF.
    if (playerActorAppendixLoad(_flptr) == -1) {
        debugPrint("\nLOADSAVE: ** Error reading co-op actor appendix! **\n");
        fprintf(stderr, "LOADSAVE: slot %d FAILED in the co-op actor APPENDIX at byte %ld of '%s'\n",
            slot + 1, fileTell(_flptr), _gmpath);
        fileClose(_flptr);
        gameReset();
        _loadingGame = false;
        return -1;
    }

    fileClose(_flptr);

    // SFALL: Load sfallgv.sav.
    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s%.2d\\", "SAVEGAME", "SLOT", _slot_cursor + 1);
    strcat(_gmpath, "sfallgv.sav");

    _flptr = fileOpen(_gmpath, "rb");
    if (_flptr != nullptr) {
        bool loaded = sfallLoadGameData(_flptr);
        fileClose(_flptr);
        if (!loaded) {
            return -1;
        }
    }

    // SFALL: The drug pids of the loaded drug effects (from sfallgv.sav, else
    // found by the effects).
    drugEffectEventsRestorePids();

    char ceSavePath[COMPAT_MAX_PATH];
    snprintf(ceSavePath, sizeof(ceSavePath), "%s\\SAVEGAME\\SLOT%.2d\\ce.sav", _patches, _slot_cursor + 1);
    ceLoadGameData(ceSavePath);

    snprintf(_str, sizeof(_str), "%s\\", "MAPS");
    MapDirErase(_str, "BAK");
    _proto_dude_update_gender();

    // The "game loaded" notification is raised by the caller, for the same
    // reason as the "game saved" one above.

    _loadingGame = false;

    // Both the vanilla host queue and all appendix-owned queues are now loaded.
    itemInitializePlayerAddictions();

    // SFALL: Start global scripts.
    sfall_gl_scr_exec_start_proc();
    // SFALL: Call "after start" event
    sfallOnAfterGameStarted();
    gGameLoaded = true;

    return 0;
}

// 0x47DF10
int lsgSaveHeaderInSlot(File* stream, int slot)
{
    _ls_error_code = 4;

    LoadSaveSlotData* ptr = &(_LSData[slot]);
    strncpy(ptr->signature, LOAD_SAVE_SIGNATURE, 24);

    if (fileWrite(ptr->signature, 1, 24, stream) != 24) {
        return -1;
    }

    short temp[3];
    temp[0] = VERSION_MAJOR;
    temp[1] = VERSION_MINOR;

    ptr->versionMinor = temp[0];
    ptr->versionMajor = temp[1];

    if (fileWriteInt16List(stream, temp, 2) == -1) {
        return -1;
    }

    ptr->versionRelease = VERSION_RELEASE;
    if (fileWriteUInt8(stream, VERSION_RELEASE) == -1) {
        return -1;
    }

    char* characterName = critterGetName(gDude);
    strncpy(ptr->characterName, characterName, 32);

    if (fileWrite(ptr->characterName, 32, 1, stream) != 1) {
        return -1;
    }

    if (fileWrite(ptr->description, 30, 1, stream) != 1) {
        return -1;
    }

    time_t now = time(nullptr);
    struct tm* local = localtime(&now);

    temp[0] = local->tm_mday;
    temp[1] = local->tm_mon + 1;
    temp[2] = local->tm_year + 1900;

    ptr->fileDay = temp[0];
    ptr->fileMonth = temp[1];
    ptr->fileYear = temp[2];
    ptr->fileTime = local->tm_hour + local->tm_min;

    if (fileWriteInt16List(stream, temp, 3) == -1) {
        return -1;
    }

    if (_db_fwriteLong(stream, ptr->fileTime) == -1) {
        return -1;
    }

    int month;
    int day;
    int year;
    gameTimeGetDate(&month, &day, &year);

    temp[0] = month;
    temp[1] = day;
    temp[2] = year;
    ptr->gameTime = gameTimeGetTime();

    if (fileWriteInt16List(stream, temp, 3) == -1) {
        return -1;
    }

    if (fileWriteUInt32(stream, ptr->gameTime) == -1) {
        return -1;
    }

    ptr->elevation = gElevation;
    if (fileWriteInt16Enum<MapElevation>(stream, ptr->elevation) == -1) {
        return -1;
    }

    ptr->map = mapGetCurrentMap();
    if (fileWriteInt16Enum<Map>(stream, ptr->map) == -1) {
        return -1;
    }

    char mapName[128];
    strcpy(mapName, gMapHeader.name);

    // NOTE: Uppercased from "sav".
    char* v1 = _strmfe(_str, mapName, "SAV");
    strncpy(ptr->fileName, v1, 16);
    if (fileWrite(ptr->fileName, 16, 1, stream) != 1) {
        return -1;
    }

    // The preview thumbnail is grabbed off the screen, so a headless writer has
    // none. The block is still part of the format, so emit it blank rather than
    // skipping it — a save written without a preview must stay loadable.
    if (_snapshotBuf != nullptr) {
        if (fileWrite(_snapshotBuf, LS_PREVIEW_SIZE, 1, stream) != 1) {
            return -1;
        }
    } else {
        unsigned char blank[64];
        memset(blank, 0, sizeof(blank));
        for (int remaining = LS_PREVIEW_SIZE; remaining > 0;) {
            int chunk = std::min(remaining, static_cast<int>(sizeof(blank)));
            if (fileWrite(blank, chunk, 1, stream) != 1) {
                return -1;
            }
            remaining -= chunk;
        }
    }

    memset(mapName, 0, 128);
    if (fileWrite(mapName, 1, 128, stream) != 128) {
        return -1;
    }

    _ls_error_code = 0;

    return 0;
}

// 0x47E2E4
int lsgLoadHeaderInSlot(File* stream, int slot)
{
    _ls_error_code = 3;

    LoadSaveSlotData* ptr = &(_LSData[slot]);

    if (fileRead(ptr->signature, 1, 24, stream) != 24) {
        return -1;
    }

    if (strncmp(ptr->signature, LOAD_SAVE_SIGNATURE, 18) != 0) {
        debugPrint("\nLOADSAVE: ** Invalid save file on load! **\n");
        _ls_error_code = 2;
        return -1;
    }

    short v8[3];
    if (fileReadInt16List(stream, v8, 2) == -1) {
        return -1;
    }

    ptr->versionMinor = v8[0];
    ptr->versionMajor = v8[1];

    if (fileReadUInt8(stream, &(ptr->versionRelease)) == -1) {
        return -1;
    }

    if (ptr->versionMinor != 1 || ptr->versionMajor != 2 || ptr->versionRelease != 'R') {
        debugPrint("\nLOADSAVE: Load slot #%d Version: %d.%d%c\n", slot, ptr->versionMinor, ptr->versionMajor, ptr->versionRelease);
        _ls_error_code = 1;
        return -1;
    }

    if (fileRead(ptr->characterName, 32, 1, stream) != 1) {
        return -1;
    }

    if (fileRead(ptr->description, 30, 1, stream) != 1) {
        return -1;
    }

    if (fileReadInt16List(stream, v8, 3) == -1) {
        return -1;
    }

    ptr->fileMonth = v8[0];
    ptr->fileDay = v8[1];
    ptr->fileYear = v8[2];

    if (_db_freadInt(stream, &(ptr->fileTime)) == -1) {
        return -1;
    }

    if (fileReadInt16List(stream, v8, 3) == -1) {
        return -1;
    }

    ptr->gameMonth = v8[0];
    ptr->gameDay = v8[1];
    ptr->gameYear = v8[2];

    if (fileReadUInt32(stream, &(ptr->gameTime)) == -1) {
        return -1;
    }

    if (fileReadInt16Enum<MapElevation>(stream, &(ptr->elevation)) == -1) {
        return -1;
    }

    if (fileReadInt16Enum<Map>(stream, &(ptr->map)) == -1) {
        return -1;
    }

    if (fileRead(ptr->fileName, 1, 16, stream) != 16) {
        return -1;
    }

    if (fileSeek(stream, LS_PREVIEW_SIZE, SEEK_CUR) != 0) {
        return -1;
    }

    if (fileSeek(stream, 128, 1) != 0) {
        return -1;
    }

    _ls_error_code = 0;

    return 0;
}

// 0x47F48C
static int _DummyFunc(File* stream)
{
    return 0;
}

// 0x47F490
static int _PrepLoad(File* stream)
{
    gameReset();

    // Restore after reset and before _SlotMap2Game executes map scripts, so
    // they see the saved overrides and their changes are not overwritten.
    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s\\SAVEGAME\\SLOT%.2d\\ce.sav", _patches, _slot_cursor + 1);
    const auto counterFormat = ceSaveObjectIdCounterFormat(path);
    snprintf(path, sizeof(path), "SAVEGAME\\SLOT%.2d\\sfallgv.sav", _slot_cursor + 1);
    File* globalsStream = fileOpen(path, "rb");
    if (globalsStream != nullptr) {
        sfallReserveSavedObjectIds(globalsStream, counterFormat);
        fileClose(globalsStream);
    }

    snprintf(path, sizeof(path), "SAVEGAME\\SLOT%.2d\\sfalldb.sav", _slot_cursor + 1);
    File* restStream = fileOpen(path, "rb");
    if (restStream != nullptr) {
        bool loaded = wmRestOverridesLoad(restStream) && critterLoadPersistentStats(restStream);
        fileClose(restStream);
        if (!loaded) {
            debugPrint("LOADSAVE (SFALL): ** Error loading rest or critter stat overrides **\n");
            return -1;
        }
    }

    gameMouseSetCursor(MOUSE_CURSOR_WAIT_PLANET);
    gMapHeader.name[0] = '\0';
    gameTimeSetTime(_LSData[_slot_cursor].gameTime);
    return 0;
}

// 0x47F4C8
static int _EndLoad(File* stream)
{
    wmMapMusicStart();
    dudeSetName(_LSData[_slot_cursor].characterName);
    interfaceBarRefresh();
    indicatorBarRefresh();
    tileWindowRefresh();
    if (isInCombat()) {
        scriptsRequestCombat(nullptr);
    }
    return 0;
}

// 0x47F510
static int _GameMap2Slot(File* stream)
{
    if (savegameEnsureAutomapDb() == -1) {
        return -1;
    }

    if (_partyMemberPrepSave() == -1) {
        return -1;
    }

    if (_map_save_in_game(false) == -1) {
        return -1;
    }

    // The slot gets a copy of every working file found below; one erased behind the
    // server's back would be missing from this save and from every save after it.
    mapStateGuardRestoreMissing();

    for (int index = 1; index < gPartyMemberDescriptionsLength; index += 1) {
        const ProtoId protoId = gPartyMemberProtoIds[index];
        if (!protoId.valid()) {
            continue;
        }

        char path[COMPAT_MAX_PATH];
        if (_proto_list_str(protoId, path) != 0) {
            continue;
        }

        const char* critterItemPath = protoId.objectType() == OBJ_TYPE_CRITTER
            ? PROTO_DIR_NAME "\\" CRITTERS_DIR_NAME
            : PROTO_DIR_NAME "\\" ITEMS_DIR_NAME;
        snprintf(_str0, sizeof(_str0), "%s\\%s\\%s", _patches, critterItemPath, path);
        snprintf(_str1, sizeof(_str1), "%s\\%s\\%s%.2d\\%s\\%s", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1, critterItemPath, path);
        if (fileCopyCompressed(_str0, _str1) == -1) {
            return -1;
        }
    }

    snprintf(_str0, sizeof(_str0), "%s\\*.%s", "MAPS", "SAV");

    char** fileNameList;
    int fileNameListLength = fileNameListInit(_str0, &fileNameList);
    if (fileNameListLength == -1) {
        return -1;
    }

    if (fileWriteInt32(stream, fileNameListLength) == -1) {
        fileNameListFree(&fileNameList, 0);
        return -1;
    }

    if (fileNameListLength == 0) {
        fileNameListFree(&fileNameList, 0);
        return -1;
    }

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s%.2d\\", "SAVEGAME", "SLOT", _slot_cursor + 1);

    if (MapDirErase(_gmpath, "SAV") == -1) {
        fileNameListFree(&fileNameList, 0);
        return -1;
    }

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s\\%s%.2d\\", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1);
    _strmfe(_str0, "AUTOMAP.DB", "SAV");
    strcat(_gmpath, _str0);
    compat_remove(_gmpath);

    for (int index = 0; index < fileNameListLength; index += 1) {
        char* string = fileNameList[index];
        if (fileWrite(string, strlen(string) + 1, 1, stream) != 1) {
            fileNameListFree(&fileNameList, 0);
            return -1;
        }

        snprintf(_str0, sizeof(_str0), "%s\\%s\\%s", _patches, "MAPS", string);
        snprintf(_str1, sizeof(_str1), "%s\\%s\\%s%.2d\\%s", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1, string);
        if (fileCopyCompressed(_str0, _str1) == -1) {
            fileNameListFree(&fileNameList, 0);
            return -1;
        }
    }

    fileNameListFree(&fileNameList, 0);

    _strmfe(_str0, "AUTOMAP.DB", "SAV");
    snprintf(_str1, sizeof(_str1), "%s\\%s\\%s%.2d\\%s", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1, _str0);
    snprintf(_str0, sizeof(_str0), "%s\\%s\\%s", _patches, "MAPS", "AUTOMAP.DB");

    if (fileCopyCompressed(_str0, _str1) == -1) {
        return -1;
    }

    snprintf(_str0, sizeof(_str0), "%s\\%s", "MAPS", "AUTOMAP.DB");
    File* inStream = fileOpen(_str0, "rb");
    if (inStream == nullptr) {
        return -1;
    }

    int fileSize = fileGetSize(inStream);
    if (fileSize == -1) {
        fileClose(inStream);
        return -1;
    }

    fileClose(inStream);

    if (fileWriteInt32(stream, fileSize) == -1) {
        return -1;
    }

    if (_partyMemberUnPrepSave() == -1) {
        return -1;
    }

    return 0;
}

// SlotMap2Game
// 0x47F990
static int _SlotMap2Game(File* stream)
{
    debugPrint("LOADSAVE: in SlotMap2Game\n");

    int fileNameListLength;
    if (fileReadInt32(stream, &fileNameListLength) == -1) {
        debugPrint("LOADSAVE: returning 1\n");
        return -1;
    }

    if (fileNameListLength == 0) {
        debugPrint("LOADSAVE: returning 2\n");
        return -1;
    }

    snprintf(_str0, sizeof(_str0), "%s\\", PROTO_DIR_NAME "\\" CRITTERS_DIR_NAME);

    if (MapDirErase(_str0, PROTO_FILE_EXT) == -1) {
        debugPrint("LOADSAVE: returning 3\n");
        return -1;
    }

    snprintf(_str0, sizeof(_str0), "%s\\", PROTO_DIR_NAME "\\" ITEMS_DIR_NAME);
    if (MapDirErase(_str0, PROTO_FILE_EXT) == -1) {
        debugPrint("LOADSAVE: returning 4\n");
        return -1;
    }

    snprintf(_str0, sizeof(_str0), "%s\\", "MAPS");
    if (MapDirErase(_str0, "SAV") == -1) {
        debugPrint("LOADSAVE: returning 5\n");
        return -1;
    }

    snprintf(_str0, sizeof(_str0), "%s\\%s\\%s", _patches, "MAPS", "AUTOMAP.DB");
    compat_remove(_str0);

    for (int index = 1; index < gPartyMemberDescriptionsLength; index += 1) {
        const ProtoId protoId = gPartyMemberProtoIds[index];
        if (protoId.valid()) {
            char protoPath[COMPAT_MAX_PATH];
            if (_proto_list_str(protoId, protoPath) == 0) {
                const char* basePath = protoId.objectType() == OBJ_TYPE_CRITTER
                    ? PROTO_DIR_NAME "\\" CRITTERS_DIR_NAME
                    : PROTO_DIR_NAME "\\" ITEMS_DIR_NAME;
                snprintf(_str0, sizeof(_str0), "%s\\%s\\%s", _patches, basePath, protoPath);
                snprintf(_str1, sizeof(_str1), "%s\\%s\\%s%.2d\\%s\\%s", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1, basePath, protoPath);

                if (_gzdecompress_file(_str1, _str0) == -1) {
                    debugPrint("LOADSAVE: returning 6\n");
                    return -1;
                }
            }
        }
    }

    for (int index = 0; index < fileNameListLength; index += 1) {
        char fileName[COMPAT_MAX_PATH];
        if (_mygets(fileName, stream) == -1) {
            break;
        }

        snprintf(_str0, sizeof(_str0), "%s\\%s\\%s%.2d\\%s", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1, fileName);
        snprintf(_str1, sizeof(_str1), "%s\\%s\\%s", _patches, "MAPS", fileName);

        if (_gzdecompress_file(_str0, _str1) == -1) {
            debugPrint("LOADSAVE: returning 7\n");
            return -1;
        }
    }

    // The slot's maps are the working copies now. Kept before the map load below,
    // which may erase the one it lands on (a random encounter is not persisted).
    mapStateGuardCaptureAll();

    const char* automapFileName = _strmfe(_str1, "AUTOMAP.DB", "SAV");
    snprintf(_str0, sizeof(_str0), "%s\\%s\\%s%.2d\\%s", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1, automapFileName);
    snprintf(_str1, sizeof(_str1), "%s\\%s\\%s", _patches, "MAPS", "AUTOMAP.DB");
    if (fileCopyDecompressed(_str0, _str1) == -1) {
        debugPrint("LOADSAVE: returning 8\n");
        return -1;
    }

    snprintf(_str1, sizeof(_str1), "%s\\%s", "MAPS", "AUTOMAP.DB");

    int v12;
    if (fileReadInt32(stream, &v12) == -1) {
        debugPrint("LOADSAVE: returning 9\n");
        return -1;
    }

    if (mapLoadSaved(_LSData[_slot_cursor].fileName) == -1) {
        debugPrint("LOADSAVE: returning 13\n");
        return -1;
    }

    return 0;
}

// 0x47FE14
static int _mygets(char* dest, File* stream)
{
    int index = 14;
    while (true) {
        int c = fileReadChar(stream);
        if (c == -1) {
            return -1;
        }

        index -= 1;

        *dest = c & 0xFF;
        dest += 1;

        if (index == -1 || c == '\0') {
            break;
        }
    }

    if (index == 0) {
        return -1;
    }

    return 0;
}

// 0x47FE58
static int _copy_file(const char* existingFileName, const char* newFileName)
{
    File* stream1;
    File* stream2;
    int length;
    int chunk_length;
    void* buf;
    int result;

    stream1 = nullptr;
    stream2 = nullptr;
    buf = nullptr;
    result = -1;

    stream1 = fileOpen(existingFileName, "rb");
    if (stream1 == nullptr) {
        goto out;
    }

    length = fileGetSize(stream1);
    if (length == -1) {
        goto out;
    }

    stream2 = fileOpen(newFileName, "wb");
    if (stream2 == nullptr) {
        goto out;
    }

    buf = internal_malloc(0xFFFF);
    if (buf == nullptr) {
        goto out;
    }

    while (length != 0) {
        chunk_length = std::min(length, 0xFFFF);

        if (fileRead(buf, chunk_length, 1, stream1) != 1) {
            break;
        }

        if (fileWrite(buf, chunk_length, 1, stream2) != 1) {
            break;
        }

        length -= chunk_length;
    }

    if (length != 0) {
        goto out;
    }

    result = 0;

out:

    if (stream1 != nullptr) {
        fileClose(stream1);
    }

    if (stream2 != nullptr) {
        fileClose(stream2);
    }

    if (buf != nullptr) {
        internal_free(buf);
    }

    return result;
}

// InitLoadSave
// 0x48000C
//
// Moved here from loadsave.cc (the slot-picker screen) with `_ResetLoadSave`:
// both are pure savegame-scratch cleanup built on MapDirErase, with no screen
// in them, and the headless sim reset has to run them too — a load that leaves
// stale MAPS\*.SAV behind reads those maps back instead of the save's.
void lsgInit()
{
    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s\\", "MAPS");
    MapDirErase(path, "SAV");
}

// 0x47B85C
void _ResetLoadSave()
{
    MapDirErase("MAPS\\", "SAV");
    MapDirErase(PROTO_DIR_NAME "\\" CRITTERS_DIR_NAME "\\", PROTO_FILE_EXT);
    MapDirErase(PROTO_DIR_NAME "\\" ITEMS_DIR_NAME "\\", PROTO_FILE_EXT);
}

// 0x480040
int MapDirErase(const char* relativePath, const char* extension)
{
    // The working copies erased on purpose (a new world, a load): the guard lets go
    // of them too, or it would put the old world's maps back under the new one.
    if (compat_stricmp(relativePath, "MAPS\\") == 0 && compat_stricmp(extension, "SAV") == 0) {
        mapStateGuardForgetAll();
    }

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s*.%s", relativePath, extension);

    char** fileList;
    int fileListLength = fileNameListInit(path, &fileList);
    while (--fileListLength >= 0) {
        snprintf(path, sizeof(path), "%s\\%s%s", _patches, relativePath, fileList[fileListLength]);
        compat_remove_readonly(path);
    }
    fileNameListFree(&fileList, 0);

    return 0;
}

// 0x480104
static int _SaveBackup()
{
    debugPrint("\nLOADSAVE: Backing up save slot files..\n");

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s\\%s%.2d\\", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1);
    strcpy(_str0, _gmpath);

    strcat(_str0, "SAVE.DAT");

    _strmfe(_str1, _str0, "BAK");

    File* stream1 = fileOpen(_str0, "rb");
    if (stream1 != nullptr) {
        fileClose(stream1);
        if (compat_rename(_str0, _str1) != 0) {
            return -1;
        }
    }

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s%.2d\\", "SAVEGAME", "SLOT", _slot_cursor + 1);
    snprintf(_str0, sizeof(_str0), "%s*.%s", _gmpath, "SAV");

    char** fileList;
    int fileListLength = fileNameListInit(_str0, &fileList);
    if (fileListLength == -1) {
        return -1;
    }

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s\\%s%.2d\\", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1);
    for (int index = fileListLength - 1; index >= 0; index--) {
        strcpy(_str0, _gmpath);
        strcat(_str0, fileList[index]);

        _strmfe(_str1, _str0, "BAK");
        if (compat_rename(_str0, _str1) != 0) {
            fileNameListFree(&fileList, 0);
            return -1;
        }
    }

    fileNameListFree(&fileList, 0);

    debugPrint("\nLOADSAVE: %d map files backed up.\n", fileListLength);

    for (int dirIndex = 0; dirIndex < 2; dirIndex++) {
        if (slotProtoRenameAll(dirIndex, PROTO_FILE_EXT, kSlotProtoBackupExt) == -1) {
            return -1;
        }
    }

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s%.2d\\", "SAVEGAME", "SLOT", _slot_cursor + 1);

    char* v1 = _strmfe(_str2, "AUTOMAP.DB", "SAV");
    snprintf(_str0, sizeof(_str0), "%s\\%s", _gmpath, v1);

    char* v2 = _strmfe(_str2, "AUTOMAP.DB", "BAK");
    snprintf(_str1, sizeof(_str1), "%s\\%s", _gmpath, v2);

    File* stream2 = fileOpen(_str0, "rb");
    if (stream2 != nullptr) {
        fileClose(stream2);

        if (_copy_file(_str0, _str1) == -1) {
            return -1;
        }
    }

    return 0;
}

static void slotPath(char* path, size_t size, const char* name)
{
    snprintf(path, size, "%s\\%s\\%s%.2d\\%s", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1, name);
}

// Write the new save through to the disk (SAVE.TMP, the maps, the protos), so that a
// power cut after the old one is dropped cannot leave empty files.
static bool slotSync()
{
    const char* const kDirs[3] = { "", kSlotProtoDirs[0], kSlotProtoDirs[1] };
    const char* const kPatterns[3] = { "*.SAV", "*." PROTO_FILE_EXT, "*." PROTO_FILE_EXT };

    char path[COMPAT_MAX_PATH];
    slotPath(path, sizeof(path), "SAVE.TMP");
    bool synced = compat_sync(path);

    for (int index = 0; index < 3; index++) {
        char pattern[COMPAT_MAX_PATH];
        snprintf(pattern, sizeof(pattern), "%s\\%s%.2d\\%s%s%s", "SAVEGAME", "SLOT", _slot_cursor + 1,
            kDirs[index], index != 0 ? "\\" : "", kPatterns[index]);

        char** fileList;
        int fileListLength = fileNameListInit(pattern, &fileList);
        if (fileListLength == -1) {
            return false;
        }

        for (int file = 0; file < fileListLength; file++) {
            snprintf(path, sizeof(path), "%s\\%s\\%s%.2d\\%s%s%s", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1,
                kDirs[index], index != 0 ? "\\" : "", fileList[file]);
            synced = compat_sync(path) && synced;
        }
        fileNameListFree(&fileList, 0);
    }

    return synced;
}

// Delete the set-aside copies. Only for a slot whose SAVE.DAT is whole, or has none.
static bool slotDropBackups()
{
    char path[COMPAT_MAX_PATH];
    slotPath(path, sizeof(path), "SAVE.DAT");
    if (compat_access(path, 0) != 0) {
        return true;
    }

    snprintf(path, sizeof(path), "%s\\%s%.2d\\", "SAVEGAME", "SLOT", _slot_cursor + 1);
    MapDirErase(path, "BAK");
    for (int dirIndex = 0; dirIndex < 2; dirIndex++) {
        slotProtoEraseAll(dirIndex, kSlotProtoBackupExt);
    }

    // One that will not go would be taken for this save's own if the save fails, and an
    // old file put back over a newer one.
    char pattern[3][COMPAT_MAX_PATH];
    snprintf(pattern[0], sizeof(pattern[0]), "%s*.%s", path, "BAK");
    for (int dirIndex = 0; dirIndex < 2; dirIndex++) {
        snprintf(pattern[1 + dirIndex], sizeof(pattern[0]), "%s%s\\*.%s", path, kSlotProtoDirs[dirIndex], kSlotProtoBackupExt);
    }
    for (int index = 0; index < 3; index++) {
        char** fileList;
        int fileListLength = fileNameListInit(pattern[index], &fileList);
        if (fileListLength != -1) {
            fileNameListFree(&fileList, 0);
        }
        if (fileListLength > 0) {
            return false;
        }
    }
    return true;
}

// Undo an unfinished save: drop what it wrote and give the set-aside files their names
// back. Never deletes a file that has no copy to take its place, and SAVE.DAT comes
// back last, so being cut off here too only means doing it again.
static void slotPutBackBackups()
{
    char from[COMPAT_MAX_PATH];
    char to[COMPAT_MAX_PATH];

    // SAVE.TMP exists only once everything old was set aside: what is under the
    // real names now is the unfinished save's.
    slotPath(from, sizeof(from), "SAVE.TMP");
    if (compat_access(from, 0) == 0) {
        savegameEraseSlot();
        compat_remove(from);
    }

    // SAVE.DAT is the first file set aside and the last put back: while it is there, the
    // save under the real names is whole.
    slotPath(from, sizeof(from), "SAVE.DAT");
    if (compat_access(from, 0) == 0) {
        return;
    }

    char pattern[COMPAT_MAX_PATH];
    snprintf(pattern, sizeof(pattern), "%s\\%s%.2d\\*.%s", "SAVEGAME", "SLOT", _slot_cursor + 1, "BAK");

    char** fileList;
    int fileListLength = fileNameListInit(pattern, &fileList);
    if (fileListLength != -1) {
        for (int index = 0; index < fileListLength; index++) {
            if (compat_stricmp(fileList[index], "SAVE.BAK") == 0) {
                continue;
            }
            slotPath(from, sizeof(from), fileList[index]);
            slotPath(to, sizeof(to), fileList[index]);
            char* dot = strrchr(to, '.');
            if (dot != nullptr) {
                strcpy(dot, ".SAV");
                compat_remove(to);
                compat_rename(from, to);
            }
        }
        fileNameListFree(&fileList, 0);
    }

    for (int dirIndex = 0; dirIndex < 2; dirIndex++) {
        slotProtoRenameAll(dirIndex, kSlotProtoBackupExt, PROTO_FILE_EXT);
    }

    slotPath(from, sizeof(from), "SAVE.BAK");
    slotPath(to, sizeof(to), "SAVE.DAT");
    if (compat_access(from, 0) == 0) {
        compat_remove(to);
        compat_rename(from, to);
    }
}

void savegameRecoverSlot(int slot)
{
    savegameRefreshPatchesPath();
    int previous = _slot_cursor;
    _slot_cursor = slot;

    char save[COMPAT_MAX_PATH];
    char backup[COMPAT_MAX_PATH];
    char temp[COMPAT_MAX_PATH];
    slotPath(save, sizeof(save), "SAVE.DAT");
    slotPath(backup, sizeof(backup), "SAVE.BAK");
    slotPath(temp, sizeof(temp), "SAVE.TMP");
    if (compat_access(save, 0) != 0 && (compat_access(backup, 0) == 0 || compat_access(temp, 0) == 0)) {
        debugPrint("\nLOADSAVE: slot %d was left unfinished, putting the previous save back\n", slot + 1);
        slotPutBackBackups();
    }

    _slot_cursor = previous;
}

// 0x4803D8
static int _RestoreSave()
{
    debugPrint("\nLOADSAVE: Restoring save file backup...\n");
    slotPutBackBackups();
    return 0;
}

// 0x480710
static int _LoadObjDudeCid(File* stream)
{
    int value;

    if (fileReadInt32(stream, &value) == -1) {
        return -1;
    }

    gDude->cid = value;

    return 0;
}

// 0x480734
static int _SaveObjDudeCid(File* stream)
{
    return fileWriteInt32(stream, gDude->cid);
}

// 0x480754
int savegameEraseSlot()
{
    debugPrint("\nLOADSAVE: Erasing save(bad) slot...\n");

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s\\%s%.2d\\", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1);
    strcpy(_str0, _gmpath);
    strcat(_str0, "SAVE.DAT");
    compat_remove(_str0);

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s%.2d\\", "SAVEGAME", "SLOT", _slot_cursor + 1);
    snprintf(_str0, sizeof(_str0), "%s*.%s", _gmpath, "SAV");

    char** fileList;
    int fileListLength = fileNameListInit(_str0, &fileList);
    if (fileListLength == -1) {
        return -1;
    }

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s\\%s%.2d\\", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1);
    for (int index = fileListLength - 1; index >= 0; index--) {
        strcpy(_str0, _gmpath);
        strcat(_str0, fileList[index]);
        compat_remove(_str0);
    }

    fileNameListFree(&fileList, 0);

    snprintf(_gmpath, sizeof(_gmpath), "%s\\%s\\%s%.2d\\", _patches, "SAVEGAME", "SLOT", _slot_cursor + 1);

    char* v1 = _strmfe(_str1, "AUTOMAP.DB", "SAV");
    strcpy(_str0, _gmpath);
    strcat(_str0, v1);

    compat_remove(_str0);

    // The proto folders too: the loader copies exactly the protos SAVE.DAT names, so a
    // leftover from another world with the same pid is read as this world's (bugs/020).
    // Backups (.prb) are left alone so _RestoreSave can still bring them back.
    for (int dirIndex = 0; dirIndex < 2; dirIndex++) {
        slotProtoEraseAll(dirIndex, PROTO_FILE_EXT);
    }

    return 0;
}

} // namespace fallout
