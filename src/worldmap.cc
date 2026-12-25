#include "worldmap.h"
#include "worldmap_layout.h"

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "animation.h"
#include "art.h"
#include "automap.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "content_config.h"
#include "critter.h"
#include "cycle.h"
#include "db.h"
#include "dbox.h"
#include "debug.h"
#include "display_monitor.h"
#include "draw.h"
#include "game.h"
#include "game_config.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "game_sound.h"
#include "game_vars.h"
#include "input.h"
#include "interface.h"
#include "item.h"
#include "kb.h"
#include "map.h"
#include "memory.h"
#include "mouse.h"
#include "object.h"
#include "palette.h"
#include "party_member.h"
#include "perk.h"
#include "presenter.h"
#include "proto_instance.h"
#include "queue.h"
#include "random.h"
#include "scheduler.h"
#include "scripts.h"
#include "server_players.h" // playerActorAt/Online — the party is every player, not slot 0
#include "msg_channel.h" // kMsgChannelReward — the encounter-catch XP is addressed
#include "client_net.h" // clientViewerActive — viewer skips the local map teardown
#include "server_loop.h"
#include "sim_clock.h"
#include "settings.h"
#include "sfall_global_scripts.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "stat.h"
#include "string_parsers.h"
#include "svga.h"
#include "text_font.h"
#include "tile.h"
#include "window_manager.h"
#include "worldmap_defs.h"
#include "worldmap_ui.h"

namespace fallout {

WorldmapLayout worldmapLayout;

// CE/SFALL: control world map time via script
float gScriptWorldMapMulti = 1.0f;
void wmSetScriptWorldMapMulti(float value)
{
    gScriptWorldMapMulti = value;
}

static std::vector<std::pair<int, std::string>> wmTerrainNameOverrides;
std::unordered_map<int, std::string> wmTownTitleOverrides;
bool wmTownNamesHidden;

static void wmSetFlags(MapFlags* flagsPtr, MapFlags flag, bool set);
static int wmGenDataInit();
static int wmGenDataReset();
static void wmGenDataSetStartWorldPos();
static bool wmGetStartWorldMapConfigValue(const char* key, int* valuePtr);
static void wmGenDataClampWorldPosToBounds();
static void wmSetStartWorldView();
static void wmCitySizeDimensions(CitySize citySize, int* widthPtr, int* heightPtr);
static void wmHotspotDimensions(int* widthPtr, int* heightPtr);
static int wmWorldMapSaveTempData();
static int wmWorldMapLoadTempData();
static int wmConfigInit();
static int wmReadEncounterType(Config* config, char* lookupName, char* sectionKey);
static int wmParseEncounterTableIndex(EncounterTableEntry* encounterTableEntry, char* string);
static int wmParseEncounterSubEncStr(EncounterTableEntry* encounterTableEntry, char** stringPtr);
static int wmParseFindSubEncTypeMatch(char* str, int* valuePtr);
static int wmFindEncBaseTypeMatch(char* str, int* valuePtr);
static int wmReadEncBaseType(char* name, int* valuePtr);
static int wmParseEncBaseSubTypeStr(EncounterEntry* encounterEntry, char** stringPtr);
static int wmEncBaseTypeSlotInit(Encounter* encounter);
static int wmEncBaseSubTypeSlotInit(EncounterEntry* encounterEntry);
static int wmEncounterSubEncSlotInit(EncounterTableSubEntry* encounterTableSubEntry);
static int wmEncounterTypeSlotInit(EncounterTableEntry* encounterTableEntry);
static int wmEncounterTableSlotInit(EncounterTable* encounterTable);
static int wmTileSlotInit(TileInfo* tile);
static int wmTerrainTypeSlotInit(Terrain* terrain);
static int wmConditionalDataInit(EncounterCondition* condition);
static int wmParseTerrainTypes(Config* config, char* string);
static int wmParseTerrainRndMaps(Config* config, Terrain* terrain);
static int wmParseSubTileInfo(TileInfo* tile, int row, int column, char* string);
static int wmParseFindEncounterTypeMatch(char* string, int* valuePtr);
static int wmParseFindTerrainTypeMatch(char* string, int* valuePtr);
static int wmParseEncounterItemType(char** stringPtr, EncounterItem* encounterItem, int* itemCountPtr, const char* delim);
static int wmParseItemType(char* string, EncounterItem* encounterItem);
static int wmParseConditional(char** stringPtr, const char* ifString, EncounterCondition* condition);
static int wmParseSubConditional(char** stringPtr, const char* ifString, EncounterConditionType* typePtr, EncounterConditionalOperator* operatorPtr, int* paramPtr, int* valuePtr);
static int wmParseConditionalEval(char** stringPtr, EncounterConditionalOperator* conditionalOperatorPtr);
static int wmAreaSlotInit(CityInfo* area);
static int wmAreaInit();
static int wmParseFindMapIdxMatch(char* string, int* valuePtr);
static int wmEntranceSlotInit(EntranceInfo* entrance);
static int wmMapSlotInit(MapInfo* map);
static int wmMapInit();
static int wmRStartSlotInit(MapStartPointInfo* rsp);
static int wmMatchEntranceFromMap(City areaIdx, Map mapIdx, int* entranceIdxPtr);
static int wmMatchEntranceElevFromMap(City areaIdx, Map mapIdx, MapElevation elevation, int* entranceIdxPtr);
static int wmMatchAreaFromMap(Map mapIdx, City* areaIdxPtr);
static void wmClearRandomEncounterState();
static bool wmTryMatchAreaContainingMapIdx(Map mapIdx, City* areaIdxPtr);
static bool wmEncounterCheckDue();
static int wmRndEncounterOccurred(Map* mapToLoadPtr);
static int wmPartyFindCurSubTile();
static int wmFindCurSubTileFromPos(int x, int y, SubtileInfo** subtilePtr);
static int wmFindCurTileFromPos(int x, int y, TileInfo** tilePtr);
static int wmRndEncounterPick();
static int wmSetupCritterObjs(int encounterIndex, Object** critterPtr, int critterCount);
static int wmSetupRndNextTileNumInit(Encounter* encounter);
static int wmSetupRndNextTileNum(Encounter* encounter, EncounterEntry* encounterEntry, int* tilePtr);
static bool wmEvalConditional(EncounterCondition* encounterCondition, int* critterCountPtr);
static bool wmEvalSubConditional(int operand1, EncounterConditionalOperator condionalOperator, int operand2);
static bool wmGameTimeIncrement(int ticksToAdd);
static int wmGrabTileWalkMask(int tileIdx);
static bool wmWorldPosInvalid(int x, int y);
static void wmPartyWalkingStep();
static int wmMarkSubTileOffsetVisited(int tile, int subtileX, int subtileY, int offsetX, int offsetY);

static int wmMarkSubTileOffsetKnown(int tile, int subtileX, int subtileY, int offsetX, int offsetY);
static int wmMarkSubTileOffsetVisitedFunc(int tile, int subtileX, int subtileY, int offsetX, int offsetY, SubtileState subtileState);
static void wmMarkSubTileRadiusVisited(int x, int y);
static void wmMarkAllSubTiles(SubtileState state);

// 0x4BC860 can_rest_here
static const MapFlags _can_rest_here[ELEVATION_COUNT] = {
    MAP_CAN_REST_ELEVATION_0,
    MAP_CAN_REST_ELEVATION_1,
    MAP_CAN_REST_ELEVATION_2,
};

static RestModeFlag wmRestMode = RestModeFlag::None;
static std::unordered_map<int, std::array<int8_t, 4>> wmRestOverrides;

// 0x4BC86C
static const int dayPartEncounterFrequencyModifiers[DAY_PART_COUNT] = {
    40,
    30,
    0,
};

// 0x4BC878
static const char* worldmapEncDefaultMsg[2] = {
    "You detect something up ahead.",
    "Do you wish to encounter it?",
};

// 0x4BC880
static MessageListItem worldmapMessageListItem;

// 0x50EE44 aCricket
static char _aCricket[] = "cricket";

// 0x50EE4C aCricket1
static char _aCricket1[] = "cricket1";

// 0x51DD88 wmStateStrs
static const char* wmStateStrs[2] = {
    "off",
    "on"
};

// 0x51DD90 wmYesNoStrs
static const char* wmYesNoStrs[2] = {
    "no",
    "yes",
};

// 0x51DD98 wmFreqStrs
static const char* wmFreqStrs[ENCOUNTER_FREQUENCY_TYPE_COUNT] = {
    "none",
    "rare",
    "uncommon",
    "common",
    "frequent",
    "forced",
};

// 0x51DDB0 wmFillStrs
static const char* wmFillStrs[SUBTILE_FILL_COUNT] = {
    "no_fill",
    "fill_n",
    "fill_s",
    "fill_e",
    "fill_w",
    "fill_nw",
    "fill_ne",
    "fill_sw",
    "fill_se",
};

// 0x51DDD4 wmSceneryStrs
static const char* wmSceneryStrs[ENCOUNTER_SCENERY_TYPE_COUNT] = {
    "none",
    "light",
    "normal",
    "heavy",
};

// 0x51DDE4 wmTerrainTypeList
static Terrain* wmTerrainTypeList = nullptr;

// 0x51DDE8 wmMaxTerrainTypes
static int wmMaxTerrainTypes = 0;

// 0x51DDEC wmTileInfoList
TileInfo* wmTileInfoList = nullptr;

// 0x51DDF0 wmMaxTileNum
int wmMaxTileNum = 0;

// The width of worldmap grid in tiles.
//
// There is no separate variable for grid height, instead its calculated as
// [wmMaxTileNum] / [gWorldmapTilesGridWidth].
//
// num_horizontal_tiles
// 0x51DDF4 wmNumHorizontalTiles
int wmNumHorizontalTiles = 0;

// 0x51DDF8 wmAreaInfoList
CityInfo* wmAreaInfoList = nullptr;

// 0x51DDFC wmMaxAreaNum
int wmMaxAreaNum = 0;

// 0x51DE00 wmAreaSizeStrs
static const char* wmAreaSizeStrs[CITY_SIZE_COUNT] = {
    "small",
    "medium",
    "large",
};

// 0x51DE0C wmMapInfoList
static MapInfo* wmMapInfoList = nullptr;

// 0x51DE10 wmMaxMapNum
static int wmMaxMapNum = 0;

// 0x51DE2C wmWorldOffsetX
int wmWorldOffsetX = 0;

// 0x51DE30 wmWorldOffsetY
int wmWorldOffsetY = 0;

// 0x51DE34 circleBlendTable
Color* circleBlendTable = nullptr;

InterfaceFrameId carInterfaceArtFrmId = kDefaultCarInterfaceArtFrmId;

// 0x51DE3C wmEncOpStrs
static const char* wmEncOpStrs[ENCOUNTER_SITUATION_COUNT] = {
    "nothing",
    "ambush",
    "fighting",
    "and",
};

// 0x51DE4C wmConditionalOpStrs
static const char* wmConditionalOpStrs[ENCOUNTER_CONDITIONAL_OPERATOR_COUNT] = {
    "_",
    "==",
    "!=",
    "<",
    ">",
};

// 0x51DE64
static const char* wmConditionalQualifierStrs[2] = {
    "and",
    "or",
};

// 0x51DE6C wmFormationStrs
static const char* wmFormationStrs[ENCOUNTER_FORMATION_TYPE_COUNT] = {
    "surrounding",
    "straight_line",
    "double_line",
    "wedge",
    "cone",
    "huddle",
};

// The "You have encountered…" line, held from wmSetupRandomEncounter (which runs
// inside mapLoad, where every network emission is suppressed) until the driver can
// emit it on the far side of the load. Empty = nothing pending. See the note at the
// snprintf that fills it and wmEncounterDescriptionFlush that drains it.
static char wmEncounterDescription[512] = "";

// TEST HOOK (`encnext` on the admin port): arm the NEXT encounter check to fire and to
// be DETECTED, so the accept/decline prompt is reachable on demand. Without it the
// prompt sits behind two dice — the frequency roll and the Outdoorsman roll — and
// exercising it means travelling for minutes with a pumped skill and hoping. One-shot:
// consumed by the check it arms, so it can never leave the sim biased.
//
// It arms the ORDINARY path rather than short-circuiting to a map: wmForceEncounter
// (the sfall opcode) is NOT the same thing — that branch skips the detection roll and
// the prompt entirely and calls mapLoadById itself, so it tests neither.
static bool wmForceNextEncounter = false;

// 0x51DEA0 wmLastRndTime
unsigned int wmLastRndTime = 0;

// 0x51DEA4 wmRndIndex
static int wmRndIndex = 0;

// 0x51DEA8 wmRndCallCount
static int wmRndCallCount = 0;

// 0x51DEAC terrainCounter
static int _terrainCounter = 1;

// 0x51DEC8 wmRemapSfxList
static char* wmRemapSfxList[2] = {
    _aCricket,
    _aCricket1,
};

// 0x672DB8 wmRndTileDirs
static Rotation wmRndTileDirs[2];

// 0x672DC0 wmRndCenterTiles
static int wmRndCenterTiles[2];

// 0x672DC8 wmRndCenterRotations
static Rotation wmRndCenterRotations[2];

// 0x672DD0 wmRndRotOffsets
static int wmRndRotOffsets[2];

// NOTE: There are no symbols in |mapper2.exe| for the range between |wmGenData|
// and |wmMsgFile| implying everything in between are fields of the large
// struct.
//
// 0x672E00 wmGenData

bool mousePressed;
bool gDidMeetFrankHorrigan;

WmGenData wmGenData;

// worldmap.msg
//
// 0x672FB0 wmMsgFile
MessageList wmMsgFile;

static bool wmSubtileCoordsValid(int x, int y)
{
    if (wmNumHorizontalTiles <= 0 || wmMaxTileNum <= 0) {
        return false;
    }

    return x >= 0
        && x < SUBTILE_GRID_WIDTH * wmNumHorizontalTiles
        && y >= 0
        && y < SUBTILE_GRID_HEIGHT * (wmMaxTileNum / wmNumHorizontalTiles);
}

static int wmSubtileNameOverrideKey(int x, int y)
{
    return x + y * (wmNumHorizontalTiles * SUBTILE_GRID_WIDTH);
}

static const char* wmGetTerrainNameOverride(int x, int y)
{
    if (wmTerrainNameOverrides.empty()) {
        return nullptr;
    }

    const int key = wmSubtileNameOverrideKey(x, y);
    auto it = std::find_if(wmTerrainNameOverrides.crbegin(), wmTerrainNameOverrides.crend(),
        [key](const std::pair<int, std::string>& terrainNameOverride) {
            return terrainNameOverride.first == key;
        });

    return it != wmTerrainNameOverrides.crend() ? it->second.c_str() : nullptr;
}

bool wmTerrainNameIsValidSubtile(int x, int y)
{
    return wmSubtileCoordsValid(x, y);
}

void wmSetTerrainName(int x, int y, const char* name)
{
    assert(wmSubtileCoordsValid(x, y));
    assert(name != nullptr);

    wmTerrainNameOverrides.emplace_back(wmSubtileNameOverrideKey(x, y), name);
}

const char* wmGetTerrainName(int x, int y)
{
    assert(wmSubtileCoordsValid(x, y));

    const char* override = wmGetTerrainNameOverride(x, y);
    if (override != nullptr) {
        return override;
    }

    SubtileInfo* subtile;
    if (wmFindCurSubTileFromPos(x * WM_SUBTILE_SIZE, y * WM_SUBTILE_SIZE, &subtile) == -1) {
        return "Error";
    }

    MessageListItem messageListItem;
    return getmsg(&wmMsgFile, &messageListItem, 1000 + subtile->terrain);
}

const char* wmGetCurrentTerrainName()
{
    int x = wmGenData.worldPosX / WM_SUBTILE_SIZE;
    int y = wmGenData.worldPosY / WM_SUBTILE_SIZE;
    if (!wmSubtileCoordsValid(x, y)) {
        return "Error";
    }

    const char* override = wmGetTerrainNameOverride(x, y);
    if (override != nullptr) {
        return override;
    }

    // Walking caches the subtile before moving, which is what sfall's
    // get_current_terrain_name reads.
    SubtileInfo* subtile = wmGenData.currentSubtile;
    if (subtile == nullptr && wmFindCurSubTileFromPos(wmGenData.worldPosX, wmGenData.worldPosY, &subtile) == -1) {
        return "Error";
    }

    MessageListItem messageListItem;
    return getmsg(&wmMsgFile, &messageListItem, 1000 + subtile->terrain);
}

void wmSetTownTitle(City areaIdx, const char* title)
{
    assert(title != nullptr);

    wmTownTitleOverrides[areaIdx] = title;
}

void wmRemoveTownNames(bool state)
{
    if (wmTownNamesHidden == state) {
        return;
    }

    wmTownNamesHidden = state;
    wmInterfaceRefresh();
}

const char* wmGetTownTitle(City areaIdx)
{
    auto it = wmTownTitleOverrides.find(areaIdx);
    return it != wmTownTitleOverrides.end() ? it->second.c_str() : nullptr;
}

// 0x672FB8 wmFreqValues
static int wmFreqValues[ENCOUNTER_FREQUENCY_TYPE_COUNT];

// 0x672FD0 wmRndOriginalCenterTile
static int wmRndOriginalCenterTile;

// worldmap.txt
//
// 0x672FD4 pConfigCfg
static Config* pConfigCfg;

// 0x672FF4 wmEncBaseTypeList
static Encounter* wmEncBaseTypeList;

// 0x672FF8 wmSphereData
CitySizeDescription wmSphereData[CITY_SIZE_COUNT];

// 0x673034 wmEncounterTableList
static EncounterTable* wmEncounterTableList;

// Number of enc_base_types.
//
// 0x673038 wmMaxEncBaseTypes
static int wmMaxEncBaseTypes;

// 0x67303C wmMaxEncounterInfoTables
static int wmMaxEncounterInfoTables;

bool gTownMapHotkeysFix;
static double gameTimeIncRemainder = 0.0;
static Map wmForceEncounterMapId = MAP_INVALID;
static EncounterFlag wmForceEncounterFlags = ENCOUNTER_FLAG_NONE;
static bool wmEncounterDetectionEnabled = true;
static bool worldmapEncounterFix;
static unsigned int worldmapEncounterRate;
unsigned int wmEncounterTravelUpdates;
static int worldmapTravelDelay;
unsigned int wmLastTravelTick;
int worldmapTrailMarkers;
bool worldmapTerrainInfo;
bool wmTerrainInfoIsVisible;
TrailMarkerState trailMarkerState = {};

extern const Color worldmapTrailMarkerColor = Color(134);
static const TrailMarkerStyle worldmapTrailMarkerStyles[TRAIL_MARKER_STYLE_COUNT] = {
    { 1, 2 },
    { 2, 1 },
    { 1, 3 },
    { 1, 2 },
};

static void wmAddTrailDot(TrailDot* trailDots, int* trailDotCount, int x, int y)
{
    if (*trailDotCount < MAX_TRAIL_LENGTH) {
        trailDots[(*trailDotCount)++] = { x, y };
    } else {
        memmove(trailDots, trailDots + 1, sizeof(TrailDot) * (MAX_TRAIL_LENGTH - 1));
        trailDots[MAX_TRAIL_LENGTH - 1] = { x, y };
    }
}

static void wmAddTrailMarker(int terrainId, int x, int y)
{
    int styleIndex = std::clamp(terrainId, 0, TRAIL_MARKER_STYLE_COUNT - 1);
    const TrailMarkerStyle* style = &(worldmapTrailMarkerStyles[styleIndex]);

    if (!trailMarkerState.hasPattern) {
        trailMarkerState.hasPattern = true;
        trailMarkerState.remainingDots = style->length;
        trailMarkerState.remainingSpacing = style->spacing;
    } else {
        trailMarkerState.remainingDots = std::min(trailMarkerState.remainingDots, style->length);
        trailMarkerState.remainingSpacing = std::min(trailMarkerState.remainingSpacing, style->spacing);
    }

    if (trailMarkerState.remainingDots <= 0 && trailMarkerState.remainingSpacing > 0) {
        trailMarkerState.remainingSpacing--;
        if (trailMarkerState.remainingSpacing == 0) {
            trailMarkerState.remainingDots = style->length;
        }
        return;
    }

    trailMarkerState.remainingDots--;
    trailMarkerState.remainingSpacing = style->spacing;
    wmAddTrailDot(trailMarkerState.dots, &(trailMarkerState.dotCount), x, y);
}

void wmResetTrailMarkers()
{
    trailMarkerState.hasPattern = false;
    trailMarkerState.dotCount = 0;
    trailMarkerState.remainingDots = 0;
    trailMarkerState.remainingSpacing = 0;
}

bool cityIsValid(int city)
{
    return city >= CITY_FIRST && city < wmMaxAreaNum;
}

// 0x4BC890 wmSetFlags
static void wmSetFlags(MapFlags* flagsPtr, MapFlags flag, bool set)
{
    if (set) {
        *flagsPtr |= flag;
    } else {
        *flagsPtr &= ~flag;
    }
}

// CE: Extracted from wmMapInit to support modular config loading.
int wmParseMapsConfig(Config* cfg, bool reindex)
{
    if (cfg == nullptr) return -1;

    char* str;
    int num;
    MapInfo* maps;
    MapInfo* map;

    Map mapIdx = static_cast<Map>(reindex ? MAP_FIRST : wmMaxMapNum);
    int loop_safety_counter = 0;

    while (loop_safety_counter < 5000) {
        char section[40];
        snprintf(section, sizeof(section), "Map %03d", mapIdx);

        if (!configGetString(cfg, section, "lookup_name", &str)) {
            break;
        }

        wmMaxMapNum++;

        maps = (MapInfo*)internal_realloc(wmMapInfoList, sizeof(*wmMapInfoList) * wmMaxMapNum);
        if (maps == nullptr) {
            presenter()->errorBox("\nwmConfigInit::Error loading maps!");
            exit(1);
        }
        wmMapInfoList = maps;

        map = &(maps[wmMaxMapNum - 1]);
        wmMapSlotInit(map);

        strncpy(map->lookupName, str, 40);

        if (!configGetString(cfg, section, "map_name", &str)) {
            presenter()->errorBox("\nwmConfigInit::Error loading maps!");
            exit(1);
        }

        strncpy(map->mapFileName, str, sizeof(map->mapFileName) - 1);
        map->mapFileName[sizeof(map->mapFileName) - 1] = '\0';
        compat_strlwr(map->mapFileName);

        if (configGetString(cfg, section, "music", &str)) {
            strncpy(map->music, str, 40);
        }

        if (configGetString(cfg, section, "ambient_sfx", &str)) {
            while (str != nullptr) {
                if (map->ambientSoundEffectsLength >= MAP_AMBIENT_SOUND_EFFECTS_CAPACITY) {
                    debugPrint("\nwmParseMapsConfig::Error reading ambient sfx.  Too many!  Str: %s, MapIdx: %d", map->lookupName, mapIdx);
                    break;
                }

                MapAmbientSoundEffectInfo* sfx = &(map->ambientSoundEffects[map->ambientSoundEffectsLength]);
                if (strParseKeyValue(&str, sfx->name, &(sfx->chance), ":") == -1) {
                    return -1;
                }

                map->ambientSoundEffectsLength++;

                if (str != nullptr && *str == '\0') {
                    str = nullptr;
                }
            }
        }

        if (configGetString(cfg, section, "saved", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_SAVED, num);
        }

        if (configGetString(cfg, section, "dead_bodies_age", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_DEAD_BODIES_AGE, num);
        }

        if (configGetString(cfg, section, "can_rest_here", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_CAN_REST_ELEVATION_0, num);

            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_CAN_REST_ELEVATION_1, num);

            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_CAN_REST_ELEVATION_2, num);
        }

        if (configGetString(cfg, section, "pipboy_active", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_PIPBOY_ACTIVE, num);
        }

        // SFALL: Pip-boy automaps patch.
        if (configGetString(cfg, section, "automap", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // automap has a fixed capacity of 160
            // TODO: exapand capacity, introduce external sources support to automap
            if (!reindex) automapSetDisplayMap(mapIdx, num);
        }

        if (configGetString(cfg, section, "random_start_point_0", &str)) {
            int rspIndex = 0;
            while (str != nullptr) {
                while (*str != '\0') {
                    if (map->startPointsLength >= MAP_STARTING_POINTS_CAPACITY) {
                        break;
                    }

                    MapStartPointInfo* rsp = &(map->startPoints[map->startPointsLength]);

                    // NOTE: Uninline.
                    wmRStartSlotInit(rsp);

                    strParseEnumWithKey<MapElevation>(&str, "elev", &(rsp->elevation), ":");
                    strParseIntWithKey(&str, "tile_num", &(rsp->tile), ":");

                    map->startPointsLength++;
                }

                char key[40];
                snprintf(key, sizeof(key), "random_start_point_%1d", ++rspIndex);

                if (!configGetString(cfg, section, key, &str)) {
                    str = nullptr;
                }
            }
        }

        mapIdx++;
        loop_safety_counter++;
    }

    return 0;
}

// CE: Extracted from wmAreaInit to support modular config loading.
int wmParseAreasConfig(Config* cfg, bool reindex)
{
    if (cfg == nullptr) return -1;

    char section[40];
    char key[40];
    char* str;
    CityInfo* cities;
    CityInfo* city;
    EntranceInfo* entrance;

    City area_idx = static_cast<City>(reindex ? CITY_FIRST : wmMaxAreaNum);
    InterfaceFrameId frameId;

    int loop_safety_counter = 0;

    while (loop_safety_counter < 5000) {
        snprintf(section, sizeof(section), "Area %02d", area_idx);
        if (!configGetEnum<InterfaceFrameId>(cfg, section, "townmap_art_idx", &frameId)) {
            break;
        }

        wmMaxAreaNum++;

        cities = (CityInfo*)internal_realloc(wmAreaInfoList, sizeof(CityInfo) * wmMaxAreaNum);
        if (cities == nullptr) {
            presenter()->errorBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }
        wmAreaInfoList = cities;

        city = &(cities[wmMaxAreaNum - 1]);

        // NOTE: Uninline.
        wmAreaSlotInit(city);

        city->areaId = City(wmMaxAreaNum - 1);

        InterfaceFrmId frmId = InterfaceFrameId::Invalid;
        if (frameId != InterfaceFrameId::Invalid) {
            frmId = frameId;
        }

        city->mapFid = frmId.fid();

        frmId = InterfaceFrameId::Invalid;
        if (configGetEnum<InterfaceFrameId>(cfg, section, "townmap_label_art_idx", &frameId)) {
            if (frameId != InterfaceFrameId::Invalid) {
                frmId = frameId;
            }

            city->labelFid = frmId.fid();
        }

        if (!configGetString(cfg, section, "area_name", &str)) {
            presenter()->errorBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }

        strncpy(city->name, str, 40);

        if (!configGetString(cfg, section, "world_pos", &str)) {
            presenter()->errorBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }

        if (strParseInt(&str, &(city->x)) == -1) {
            return -1;
        }

        if (strParseInt(&str, &(city->y)) == -1) {
            return -1;
        }

        if (!configGetString(cfg, section, "start_state", &str)) {
            presenter()->errorBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }

        if (strParseStrFromListEnum<CityState>(&str, &(city->state), wmStateStrs, 2) == -1) {
            return -1;
        }

        if (configGetString(cfg, section, "lock_state", &str)) {
            if (strParseStrFromListEnum<LockState>(&str, &(city->lockState), wmStateStrs, LOCK_STATE_COUNT) == -1) {
                return -1;
            }
        }

        if (!configGetString(cfg, section, "size", &str)) {
            presenter()->errorBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }

        if (strParseStrFromListEnum<CitySize>(&str, &(city->size), wmAreaSizeStrs, CITY_SIZE_COUNT) == -1) {
            return -1;
        }

        while (city->entrancesLength < ENTRANCE_LIST_CAPACITY) {
            snprintf(key, sizeof(key), "entrance_%d", city->entrancesLength);

            if (!configGetString(cfg, section, key, &str)) {
                break;
            }

            entrance = &(city->entrances[city->entrancesLength]);

            // NOTE: Uninline.
            wmEntranceSlotInit(entrance);

            if (strParseStrFromList(&str, &(entrance->state), wmStateStrs, 2) == -1) {
                return -1;
            }

            if (strParseInt(&str, &(entrance->x)) == -1) {
                return -1;
            }

            if (strParseInt(&str, &(entrance->y)) == -1) {
                return -1;
            }

            if (strParseStrFromFuncEnum<Map>(&str, &(entrance->map), &wmParseFindMapIdxMatch) == -1) {
                return -1;
            }

            if (strParseEnum<MapElevation>(&str, &(entrance->elevation)) == -1) {
                return -1;
            }

            if (strParseInt(&str, &(entrance->tile)) == -1) {
                return -1;
            }

            if (strParseEnum<Rotation>(&str, &(entrance->rotation)) == -1) {
                return -1;
            }

            city->entrancesLength++;
        }

        area_idx++;
        loop_safety_counter++;
    }

    // SFALL: CitiesLimitFix (always on)
    /*if (wmMaxAreaNum != CITY_COUNT) {
        showMesageBox("\nwmAreaInit::Error loading Cities!");
        exit(1);
    }*/

    return 0;
}

// 0x4BC89C wmWorldMap_init
int wmWorldMap_init()
{
    char path[COMPAT_MAX_PATH];

    if (wmGenDataInit() == -1) {
        return -1;
    }

    if (!messageListInit(&wmMsgFile)) {
        return -1;
    }

    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "worldmap.msg");

    if (!messageListLoad(&wmMsgFile, path)) {
        return -1;
    }

    if (wmConfigInit() == -1) {
        return -1;
    }

    wmGenDataClampWorldPosToBounds();

    wmUpdateViewportBounds();
    wmSetStartWorldView();
    circleBlendTable = _getColorBlendTable(COLOR_GREEN);

    wmMarkSubTileRadiusVisited(wmGenData.worldPosX, wmGenData.worldPosY);
    wmWorldMapSaveTempData();

    // SFALL
    configGetBool(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "town_map_hotkeys_fix", &gTownMapHotkeysFix, true);
    configGetBool(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "encounter_fix", &worldmapEncounterFix, false);
    int encounterRate;
    configGetInt(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "encounter_rate", &encounterRate, 5);
    worldmapEncounterRate = static_cast<unsigned int>(encounterRate);
    configGetInt(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "travel_delay", &worldmapTravelDelay, 0);
    worldmapTravelDelay = std::clamp(worldmapTravelDelay, 0, 150);
    configGetInt(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "trail_markers", &worldmapTrailMarkers, 0);
    configGetBool(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "terrain_info", &worldmapTerrainInfo, false);

    // CE: City size fids should be initialized during startup. They are used
    // during |wmTeleportToArea| to calculate worldmap position when jumping
    // from Temple to Arroyo - before giving a chance to |wmInterfaceInit| to
    // initialize it.
    constexpr InterfaceFrmId kWorldSphereOverlayFrmIds[CITY_SIZE_COUNT] = {
        InterfaceFrameId::WorldSphereOverlay0,
        InterfaceFrameId::WorldSphereOverlay1,
        InterfaceFrameId::WorldSphereOverlay2,
    };

    for (CitySize citySize = CITY_SIZE_FIRST; citySize < CITY_SIZE_COUNT; citySize++) {
        CitySizeDescription* citySizeDescription = &(wmSphereData[citySize]);
        citySizeDescription->fid = kWorldSphereOverlayFrmIds[citySize].fid();
    }

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_WORLDMAP, &wmMsgFile);

    return 0;
}

// 0x4BC984 wmGenDataInit
static int wmGenDataInit()
{
    worldmapLayout = {};
    gDidMeetFrankHorrigan = false;
    wmGenData.currentAreaId = CITY_INVALID;
    wmGenDataSetStartWorldPos();
    wmGenData.currentSubtile = nullptr;
    wmGenData.dword_672E18 = 0;
    wmGenData.isWalking = false;
    wmGenData.walkDestinationX = -1;
    wmGenData.walkDestinationY = -1;
    wmGenData.walkDistance = 0;
    wmGenData.walkLineDelta = 0;
    wmGenData.walkLineDeltaMainAxisStep = 0;
    wmGenData.walkLineDeltaCrossAxisStep = 0;
    wmGenData.walkWorldPosMainAxisStepX = 0;
    wmGenData.walkWorldPosMainAxisStepY = 0;
    wmGenData.walkWorldPosCrossAxisStepY = 0;
    wmGenData.encounterIconIsVisible = false;
    wmGenData.encounterMapId = MAP_INVALID;
    wmGenData.encounterTableId = -1;
    wmGenData.encounterEntryId = -1;
    wmGenData.encounterCursorId = -1;
    wmGenData.oldWorldPosX = 0;
    wmGenData.oldWorldPosY = 0;
    wmGenData.isInCar = false;
    wmGenData.currentCarAreaId = CITY_INVALID;
    wmGenData.carFuel = CAR_FUEL_MAX;
    wmGenData.carImageFrmHandle = INVALID_CACHE_ENTRY;
    wmGenData.carImageFrmWidth = 0;
    wmGenData.carImageFrmHeight = 0;
    wmGenData.carImageCurrentFrameIndex = 0;
    mousePressed = false;
    wmGenData.walkWorldPosCrossAxisStepX = 0;
    wmGenData.carImageFrm = nullptr;

    wmGenData.viewportMaxY = 0;
    wmGenData.tabsOffsetY = 0;
    wmGenData.dialFrmHandle = INVALID_CACHE_ENTRY;
    wmGenData.dialFrm = nullptr;
    wmGenData.dialFrmWidth = 0;
    wmGenData.dialFrmHeight = 0;
    wmGenData.dialFrmCurrentFrameIndex = 0;
    wmGenData.oldTabsOffsetY = 0;
    wmGenData.tabsScrollingDelta = 0;
    wmGenData.viewportMaxX = 0;

    wmForceEncounterMapId = MAP_INVALID;
    wmForceEncounterFlags = ENCOUNTER_FLAG_NONE;
    wmEncounterDetectionEnabled = true;
    wmTerrainNameOverrides.clear();
    wmResetTrailMarkers();
    wmTownTitleOverrides.clear();
    wmTownNamesHidden = false;
    carInterfaceArtFrmId = kDefaultCarInterfaceArtFrmId;
    wmRestMode = RestModeFlag::None;
    wmRestOverrides.clear();

    return 0;
}

// 0x4BCBFC wmGenDataReset
static int wmGenDataReset()
{
    gDidMeetFrankHorrigan = false;
    wmEncounterTravelUpdates = 0;
    wmGenData.currentSubtile = nullptr;
    wmGenData.dword_672E18 = 0;
    wmGenData.isWalking = false;
    wmGenData.walkDistance = 0;
    wmGenData.walkLineDelta = 0;
    wmGenData.walkLineDeltaMainAxisStep = 0;
    wmGenData.walkLineDeltaCrossAxisStep = 0;
    wmGenData.walkWorldPosMainAxisStepX = 0;
    wmGenData.walkWorldPosMainAxisStepY = 0;
    wmGenData.walkWorldPosCrossAxisStepY = 0;
    wmGenData.encounterIconIsVisible = false;
    mousePressed = false;
    wmGenData.currentAreaId = CITY_INVALID;
    wmGenDataSetStartWorldPos();
    wmGenDataClampWorldPosToBounds();
    wmGenData.walkDestinationX = -1;
    wmGenData.walkDestinationY = -1;
    wmGenData.encounterMapId = MAP_INVALID;
    wmGenData.encounterTableId = -1;
    wmGenData.encounterEntryId = -1;
    wmGenData.encounterCursorId = -1;
    wmGenData.currentCarAreaId = CITY_INVALID;
    wmGenData.carFuel = CAR_FUEL_MAX;
    wmGenData.carImageFrmHandle = INVALID_CACHE_ENTRY;
    wmGenData.dialFrmHandle = INVALID_CACHE_ENTRY;
    wmGenData.walkWorldPosCrossAxisStepX = 0;
    wmGenData.oldWorldPosX = 0;
    wmGenData.oldWorldPosY = 0;
    wmGenData.isInCar = false;
    wmGenData.carImageFrmWidth = 0;
    wmGenData.carImageFrmHeight = 0;
    wmGenData.carImageCurrentFrameIndex = 0;
    wmGenData.tabsOffsetY = 0;
    wmGenData.dialFrm = nullptr;
    wmGenData.dialFrmWidth = 0;
    wmGenData.dialFrmHeight = 0;
    wmGenData.dialFrmCurrentFrameIndex = 0;
    wmGenData.oldTabsOffsetY = 0;
    wmGenData.tabsScrollingDelta = 0;
    wmGenData.carImageFrm = nullptr;

    wmMarkSubTileRadiusVisited(wmGenData.worldPosX, wmGenData.worldPosY);

    wmForceEncounterMapId = MAP_INVALID;
    wmForceEncounterFlags = ENCOUNTER_FLAG_NONE;
    wmEncounterDetectionEnabled = true;
    wmTerrainNameOverrides.clear();
    wmResetTrailMarkers();
    carInterfaceArtFrmId = kDefaultCarInterfaceArtFrmId;
    wmRestMode = RestModeFlag::None;
    wmRestOverrides.clear();

    return 0;
}

static void wmGenDataSetStartWorldPos()
{
    wmGenData.worldPosX = 173;
    wmGenData.worldPosY = 122;

    int value;
    if (wmGetStartWorldMapConfigValue("worldmap_x", &value)) {
        wmGenData.worldPosX = value;
    }

    if (wmGetStartWorldMapConfigValue("worldmap_y", &value)) {
        wmGenData.worldPosY = value;
    }
}

static bool wmGetStartWorldMapConfigValue(const char* key, int* valuePtr)
{
    assert(key != nullptr);
    assert(valuePtr != nullptr);

    int value;
    if (!configGetInt(&gContentConfig, CONTENT_CONFIG_START_SECTION, key, &value)) {
        return false;
    }

    if (value == -1) {
        return false;
    }

    *valuePtr = std::max(value, 0);
    return true;
}

static void wmGenDataClampWorldPosToBounds()
{
    if (wmNumHorizontalTiles <= 0 || wmMaxTileNum <= 0) {
        return;
    }

    int worldMaxX = WM_TILE_WIDTH * wmNumHorizontalTiles;
    int worldMaxY = WM_TILE_HEIGHT * (wmMaxTileNum / wmNumHorizontalTiles);
    if (worldMaxX <= 0 || worldMaxY <= 0) {
        return;
    }

    wmGenData.worldPosX = std::clamp(wmGenData.worldPosX, 0, worldMaxX - 1);
    wmGenData.worldPosY = std::clamp(wmGenData.worldPosY, 0, worldMaxY - 1);
}

void wmUpdateViewportBounds()
{
    int columns = std::max(wmNumHorizontalTiles, 1);
    wmGenData.viewportMaxX = std::max(0, WM_TILE_WIDTH * wmNumHorizontalTiles - worldmapLayout.viewWidth());
    wmGenData.viewportMaxY = std::max(0, WM_TILE_HEIGHT * (wmMaxTileNum / columns) - worldmapLayout.viewHeight());
    wmWorldOffsetX = std::clamp(wmWorldOffsetX, 0, wmGenData.viewportMaxX);
    wmWorldOffsetY = std::clamp(wmWorldOffsetY, 0, wmGenData.viewportMaxY);
}

static void wmSetStartWorldView()
{
    wmWorldOffsetX = 0;
    wmWorldOffsetY = 0;

    int value;
    if (wmGetStartWorldMapConfigValue("worldmap_view_x", &value)) {
        wmWorldOffsetX = std::clamp(value, 0, std::max(wmGenData.viewportMaxX, 0));
    }

    if (wmGetStartWorldMapConfigValue("worldmap_view_y", &value)) {
        wmWorldOffsetY = std::clamp(value, 0, std::max(wmGenData.viewportMaxY, 0));
    }
}

// 0x4BCE00 wmWorldMap_exit
void wmWorldMap_exit()
{
    wmTerrainNameOverrides.clear();
    wmRestOverrides.clear();
    wmTownTitleOverrides.clear();
    wmResetTerrainInfo();

    if (wmTerrainTypeList != nullptr) {
        internal_free(wmTerrainTypeList);
        wmTerrainTypeList = nullptr;
    }

    if (wmTileInfoList) {
        internal_free(wmTileInfoList);
        wmTileInfoList = nullptr;
    }

    wmNumHorizontalTiles = 0;
    wmMaxTileNum = 0;

    if (wmEncounterTableList != nullptr) {
        internal_free(wmEncounterTableList);
        wmEncounterTableList = nullptr;
    }

    wmMaxEncounterInfoTables = 0;

    if (wmEncBaseTypeList != nullptr) {
        internal_free(wmEncBaseTypeList);
        wmEncBaseTypeList = nullptr;
    }

    wmMaxEncBaseTypes = 0;

    if (wmAreaInfoList != nullptr) {
        internal_free(wmAreaInfoList);
        wmAreaInfoList = nullptr;
    }

    wmMaxAreaNum = 0;

    if (wmMapInfoList != nullptr) {
        internal_free(wmMapInfoList);
    }

    wmMaxMapNum = 0;

    if (circleBlendTable != nullptr) {
        _freeColorBlendTable(COLOR_GREEN);
        circleBlendTable = nullptr;
    }

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_WORLDMAP, nullptr);
    messageListFree(&wmMsgFile);
}

// 0x4BCEF8 wmWorldMap_reset
int wmWorldMap_reset()
{
    worldmapLayout = {};
    wmUpdateViewportBounds();
    wmWorldOffsetX = 0;
    wmWorldOffsetY = 0;
    wmResetTerrainInfo();

    // CE: Fix Pathfinder perk.
    gameTimeIncRemainder = 0.0;

    wmWorldMapLoadTempData();
    wmSetStartWorldView();
    wmMarkAllSubTiles(SUBTILE_STATE_UNKNOWN);

    return wmGenDataReset();
}

// 0x4BCF28 wmWorldMap_save
int wmWorldMap_save(File* stream)
{
    int i;
    int j;
    int k;
    EncounterTable* encounter_table;
    EncounterTableEntry* encounter_entry;

    if (fileWriteBool(stream, gDidMeetFrankHorrigan) == -1) return -1;
    if (fileWriteInt32Enum<City>(stream, wmGenData.currentAreaId) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.worldPosX) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.worldPosY) == -1) return -1;
    if (fileWriteBool(stream, wmGenData.encounterIconIsVisible) == -1) return -1;
    if (fileWriteInt32Enum<Map>(stream, wmGenData.encounterMapId) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.encounterTableId) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.encounterEntryId) == -1) return -1;
    if (fileWriteBool(stream, wmGenData.isInCar) == -1) return -1;
    if (fileWriteInt32Enum<City>(stream, wmGenData.currentCarAreaId) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.carFuel) == -1) return -1;
    if (fileWriteInt32(stream, wmMaxAreaNum) == -1) return -1;

    for (City areaIdx = CITY_FIRST; areaIdx < wmMaxAreaNum; areaIdx++) {
        CityInfo* cityInfo = &(wmAreaInfoList[areaIdx]);
        if (fileWriteInt32(stream, cityInfo->x) == -1) return -1;
        if (fileWriteInt32(stream, cityInfo->y) == -1) return -1;
        if (fileWriteInt32Enum<CityState>(stream, cityInfo->state) == -1) return -1;
        if (fileWriteInt32Enum<VisitedState>(stream, cityInfo->visitedState) == -1) return -1;
        if (fileWriteInt32(stream, cityInfo->entrancesLength) == -1) return -1;

        for (int entranceIdx = 0; entranceIdx < cityInfo->entrancesLength; entranceIdx++) {
            EntranceInfo* entrance = &(cityInfo->entrances[entranceIdx]);
            if (fileWriteInt32(stream, entrance->state) == -1) return -1;
        }
    }

    if (fileWriteInt32(stream, wmMaxTileNum) == -1) return -1;
    if (fileWriteInt32(stream, wmNumHorizontalTiles) == -1) return -1;

    for (int tileIndex = 0; tileIndex < wmMaxTileNum; tileIndex++) {
        TileInfo* tileInfo = &(wmTileInfoList[tileIndex]);

        for (int column = 0; column < SUBTILE_GRID_HEIGHT; column++) {
            for (int row = 0; row < SUBTILE_GRID_WIDTH; row++) {
                SubtileInfo* subtile = &(tileInfo->subtiles[column][row]);

                if (fileWriteInt32Enum<SubtileState>(stream, subtile->state) == -1) return -1;
            }
        }
    }

    k = 0;
    for (i = 0; i < wmMaxEncounterInfoTables; i++) {
        encounter_table = &(wmEncounterTableList[i]);

        for (j = 0; j < encounter_table->entriesLength; j++) {
            encounter_entry = &(encounter_table->entries[j]);

            if (encounter_entry->counter != -1) {
                k++;
            }
        }
    }

    if (fileWriteInt32(stream, k) == -1) return -1;

    for (i = 0; i < wmMaxEncounterInfoTables; i++) {
        encounter_table = &(wmEncounterTableList[i]);

        for (j = 0; j < encounter_table->entriesLength; j++) {
            encounter_entry = &(encounter_table->entries[j]);

            if (encounter_entry->counter != -1) {
                if (fileWriteInt32(stream, i) == -1) return -1;
                if (fileWriteInt32(stream, j) == -1) return -1;
                if (fileWriteInt32(stream, encounter_entry->counter) == -1) return -1;
            }
        }
    }

    return 0;
}

// 0x4BD28C wmWorldMap_load
int wmWorldMap_load(File* stream)
{
    worldmapLayout = {};
    wmUpdateViewportBounds();
    wmResetTrailMarkers();
    wmResetTerrainInfo();

    if (fileReadBool(stream, &gDidMeetFrankHorrigan) == -1) return -1;
    if (fileReadInt32Enum<City>(stream, &(wmGenData.currentAreaId)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.worldPosX)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.worldPosY)) == -1) return -1;
    if (fileReadBool(stream, &(wmGenData.encounterIconIsVisible)) == -1) return -1;
    if (fileReadInt32Enum<Map>(stream, &(wmGenData.encounterMapId)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.encounterTableId)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.encounterEntryId)) == -1) return -1;
    if (fileReadBool(stream, &(wmGenData.isInCar)) == -1) return -1;
    if (fileReadInt32Enum<City>(stream, &(wmGenData.currentCarAreaId)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.carFuel)) == -1) return -1;

    int numCities;
    if (fileReadInt32(stream, &numCities) == -1) return -1;

    if (numCities != wmMaxAreaNum) {
        debugPrint("WorldMap Error: number of cities %d in the save file is different from "
                   "the number of cities %d in the worldmap.txt file.",
            numCities, wmMaxAreaNum);
    }

    for (City areaIdx = CITY_FIRST; areaIdx < numCities; areaIdx++) {
        CityInfo* city = nullptr;
        CityInfo dummyCity = {};

        if (areaIdx < wmMaxAreaNum) {
            city = &(wmAreaInfoList[areaIdx]);
        } else {
            debugPrint("[WARNING] Reading extra city info [%d] into empty buffer\n", areaIdx);
            city = &dummyCity;
        }

        if (fileReadInt32(stream, &(city->x)) == -1) return -1;
        if (fileReadInt32(stream, &(city->y)) == -1) return -1;
        if (fileReadInt32Enum<CityState>(stream, &(city->state)) == -1) return -1;
        if (fileReadInt32Enum<VisitedState>(stream, &(city->visitedState)) == -1) return -1;

        int entranceCount;
        if (fileReadInt32(stream, &(entranceCount)) == -1) {
            return -1;
        }

        for (int entranceIdx = 0; entranceIdx < entranceCount; entranceIdx++) {
            EntranceInfo* entrance = nullptr;
            EntranceInfo dummyEntrance = {};

            if (areaIdx < wmMaxAreaNum && entranceIdx < ENTRANCE_LIST_CAPACITY) {
                entrance = &(city->entrances[entranceIdx]);
            } else {
                debugPrint("[WARNING] Reading extra entrance info [%d] into empty buffer\n", entranceIdx);
                entrance = &dummyEntrance;
            }

            if (fileReadInt32(stream, &(entrance->state)) == -1) {
                return -1;
            }
        }
    }

    int numTiles;
    if (fileReadInt32(stream, &numTiles) == -1) return -1;

    int numHorizontalTiles;
    if (fileReadInt32(stream, &numHorizontalTiles) == -1) return -1;

    for (int tileIndex = 0; tileIndex < numTiles; tileIndex++) {
        TileInfo* tile = &(wmTileInfoList[tileIndex]);

        for (int column = 0; column < SUBTILE_GRID_HEIGHT; column++) {
            for (int row = 0; row < SUBTILE_GRID_WIDTH; row++) {
                SubtileInfo* subtile = &(tile->subtiles[column][row]);

                if (fileReadInt32Enum<SubtileState>(stream, &(subtile->state)) == -1) return -1;
            }
        }
    }

    int numCounters;
    if (fileReadInt32(stream, &numCounters) == -1) return -1;

    for (int counterIdx = 0; counterIdx < numCounters; counterIdx++) {
        int encounterTableIdx;
        int encounterTableEntryIdx;

        if (fileReadInt32(stream, &encounterTableIdx) == -1) return -1;
        EncounterTable* encounterTable = &(wmEncounterTableList[encounterTableIdx]);

        if (fileReadInt32(stream, &encounterTableEntryIdx) == -1) return -1;
        EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[encounterTableEntryIdx]);

        if (fileReadInt32(stream, &(encounterTableEntry->counter)) == -1) return -1;
    }

    wmInterfaceCenterOnParty();

    return 0;
}

// 0x4BD678 wmWorldMapSaveTempData
static int wmWorldMapSaveTempData()
{
    File* stream = fileOpen("worldmap.dat", "wb");
    if (stream == nullptr) {
        return -1;
    }

    int rc = 0;
    if (wmWorldMap_save(stream) == -1) {
        rc = -1;
    }

    fileClose(stream);

    return rc;
}

// 0x4BD6B4 wmWorldMapLoadTempData
static int wmWorldMapLoadTempData()
{
    File* stream = fileOpen("worldmap.dat", "rb");
    if (stream == nullptr) {
        return -1;
    }

    int rc = 0;
    if (wmWorldMap_load(stream) == -1) {
        rc = -1;
    }

    fileClose(stream);

    return rc;
}

// 0x4BD6F0 wmConfigInit
static int wmConfigInit()
{
    if (wmAreaInit() == -1) {
        return -1;
    }

    ScopedConfig config;
    if (!config) {
        return -1;
    }

    if (configRead(config.get(), "data\\worldmap.txt", true)) {
        for (int index = 0; index < ENCOUNTER_FREQUENCY_TYPE_COUNT; index++) {
            if (!configGetInt(config.get(), "data", wmFreqStrs[index], &(wmFreqValues[index]))) {
                break;
            }
        }

        char* terrainTypes;
        configGetString(config.get(), "data", "terrain_types", &terrainTypes);
        wmParseTerrainTypes(config.get(), terrainTypes);

        for (int index = 0;; index++) {
            char section[40];
            snprintf(section, sizeof(section), "Encounter Table %d", index);

            char* lookupName;
            if (!configGetString(config.get(), section, "lookup_name", &lookupName)) {
                break;
            }

            if (wmReadEncounterType(config.get(), lookupName, section) == -1) {
                return -1;
            }
        }

        if (!configGetInt(config.get(), "Tile Data", "num_horizontal_tiles", &wmNumHorizontalTiles)) {
            presenter()->errorBox("\nwmConfigInit::Error loading tile data!");
            return -1;
        }

        for (int tileIndex = 0; tileIndex < 9999; tileIndex++) {
            char section[40];
            snprintf(section, sizeof(section), "Tile %d", tileIndex);

            InterfaceFrameId artIndex;
            if (!configGetEnum<InterfaceFrameId>(config.get(), section, "art_idx", &artIndex)) {
                break;
            }

            wmMaxTileNum++;

            TileInfo* worldmapTiles = (TileInfo*)internal_realloc(wmTileInfoList, sizeof(*wmTileInfoList) * wmMaxTileNum);
            if (worldmapTiles == nullptr) {
                presenter()->errorBox("\nwmConfigInit::Error loading tiles!");
                exit(1);
            }

            wmTileInfoList = worldmapTiles;

            TileInfo* tile = &(worldmapTiles[wmMaxTileNum - 1]);

            // NOTE: Uninline.
            wmTileSlotInit(tile);

            tile->fid = FrmId(artIndex).fid();

            int encounterDifficulty;
            if (configGetInt(config.get(), section, "encounter_difficulty", &encounterDifficulty)) {
                tile->encounterDifficultyModifier = encounterDifficulty;
            }

            char* walkMaskName;
            if (configGetString(config.get(), section, "walk_mask_name", &walkMaskName)) {
                strncpy(tile->walkMaskName, walkMaskName, TILE_WALK_MASK_NAME_SIZE);
            }

            for (int column = 0; column < SUBTILE_GRID_HEIGHT; column++) {
                for (int row = 0; row < SUBTILE_GRID_WIDTH; row++) {
                    char key[40];
                    snprintf(key, sizeof(key), "%d_%d", row, column);

                    char* subtileProps;
                    if (!configGetString(config.get(), section, key, &subtileProps)) {
                        presenter()->errorBox("\nwmConfigInit::Error loading tiles!");
                        exit(1);
                    }

                    if (wmParseSubTileInfo(tile, row, column, subtileProps) == -1) {
                        presenter()->errorBox("\nwmConfigInit::Error loading tiles!");
                        exit(1);
                    }
                }
            }
        }
    }

    return 0;
}

// 0x4BD9F0 wmReadEncounterType
static int wmReadEncounterType(Config* config, char* lookupName, char* sectionKey)
{
    wmMaxEncounterInfoTables++;

    EncounterTable* encounterTables = (EncounterTable*)internal_realloc(wmEncounterTableList, sizeof(EncounterTable) * wmMaxEncounterInfoTables);
    if (encounterTables == nullptr) {
        presenter()->errorBox("\nwmConfigInit::Error loading Encounter Table!");
        exit(1);
    }

    wmEncounterTableList = encounterTables;

    EncounterTable* encounterTable = &(encounterTables[wmMaxEncounterInfoTables - 1]);

    // NOTE: Uninline.
    wmEncounterTableSlotInit(encounterTable);

    encounterTable->index = wmMaxEncounterInfoTables - 1;
    strncpy(encounterTable->lookupName, lookupName, 40);

    char* str;
    if (configGetString(config, sectionKey, "maps", &str)) {
        while (*str != '\0') {
            if (encounterTable->mapsLength >= 6) {
                break;
            }

            if (strParseStrFromFuncEnum<Map>(&str, &(encounterTable->maps[encounterTable->mapsLength]), wmParseFindMapIdxMatch) == -1) {
                break;
            }

            encounterTable->mapsLength++;
        }
    }

    for (;;) {
        char key[40];
        snprintf(key, sizeof(key), "enc_%02d", encounterTable->entriesLength);

        char* str;
        if (!configGetString(config, sectionKey, key, &str)) {
            break;
        }

        if (encounterTable->entriesLength >= 40) {
            presenter()->errorBox("\nwmConfigInit::Error: Encounter Table: Too many table indexes!!");
            exit(1);
        }

        pConfigCfg = config;

        if (wmParseEncounterTableIndex(&(encounterTable->entries[encounterTable->entriesLength]), str) == -1) {
            return -1;
        }

        encounterTable->entriesLength++;
    }

    return 0;
}

// 0x4BDB64 wmParseEncounterTableIndex
static int wmParseEncounterTableIndex(EncounterTableEntry* encounterTableEntry, char* string)
{
    // NOTE: Uninline.
    if (wmEncounterTypeSlotInit(encounterTableEntry) == -1) {
        return -1;
    }

    while (string != nullptr && *string != '\0') {
        strParseIntWithKey(&string, "chance", &(encounterTableEntry->chance), ":");
        strParseIntWithKey(&string, "counter", &(encounterTableEntry->counter), ":");

        if (strstr(string, "special")) {
            encounterTableEntry->flags |= ENCOUNTER_ENTRY_SPECIAL;

            // CE: Original code unconditionally consumes 8 characters, which is
            // right when "special" is followed by conditions (separated with
            // comma). However when "special" is the last keyword (which I guess
            // is wrong, but present in worldmap.txt), consuming 8 characters
            // sets pointer past NULL terminator, which can lead to many bad
            // things (UB).
            string += 7;
            if (*string != '\0') {
                string++;
            }
        }

        if (string != nullptr) {
            char* pch = strstr(string, "map:");
            if (pch != nullptr) {
                string = pch + 4;
                strParseStrFromFuncEnum<Map>(&string, &(encounterTableEntry->map), wmParseFindMapIdxMatch);
            }
        }

        if (wmParseEncounterSubEncStr(encounterTableEntry, &string) == -1) {
            break;
        }

        if (string != nullptr) {
            char* pch = strstr(string, "scenery:");
            if (pch != nullptr) {
                string = pch + 8;
                strParseStrFromListEnum<EncounterSceneryType>(&string, &(encounterTableEntry->scenery), wmSceneryStrs, ENCOUNTER_SCENERY_TYPE_COUNT);
            }
        }

        wmParseConditional(&string, "if", &(encounterTableEntry->condition));
    }

    return 0;
}

// 0x4BDCA8 wmParseEncounterSubEncStr
static int wmParseEncounterSubEncStr(EncounterTableEntry* encounterTableEntry, char** stringPtr)
{
    char* string = *stringPtr;
    if (compat_strnicmp(string, "enc:", 4) != 0) {
        return -1;
    }

    // Consume "enc:".
    string += 4;

    char* comma = strstr(string, ",");
    if (comma != nullptr) {
        // Comma is present, position string pointer to the next chunk.
        *stringPtr = comma + 1;
        *comma = '\0';
    } else {
        // No comma, this chunk is the last one.
        *stringPtr = nullptr;
    }

    while (string != nullptr) {
        EncounterTableSubEntry* encounterTableSubEntry = &(encounterTableEntry->subEntries[encounterTableEntry->subEntiesLength]);

        // NOTE: Uninline.
        wmEncounterSubEncSlotInit(encounterTableSubEntry);

        if (*string == '(') {
            string++;
            encounterTableSubEntry->minimumCount = atoi(string);

            while (*string != '\0' && *string != '-') {
                string++;
            }

            if (*string == '-') {
                string++;
            }

            encounterTableSubEntry->maximumCount = atoi(string);

            while (*string != '\0' && *string != ')') {
                string++;
            }

            if (*string == ')') {
                string++;
            }
        }

        while (*string == ' ') {
            string++;
        }

        char* end = string;
        while (*end != '\0' && *end != ' ') {
            end++;
        }

        char ch = *end;
        *end = '\0';

        if (strParseStrFromFunc(&string, &(encounterTableSubEntry->encounterIndex), wmParseFindSubEncTypeMatch) == -1) {
            return -1;
        }

        *end = ch;

        if (ch == ' ') {
            string++;
        }

        end = string;
        while (*end != '\0' && *end != ' ') {
            end++;
        }

        ch = *end;
        *end = '\0';

        if (*string != '\0') {
            strParseStrFromListEnum<EncounterSituation>(&string, &(encounterTableSubEntry->situation), wmEncOpStrs, ENCOUNTER_SITUATION_COUNT);
        }

        *end = ch;

        encounterTableEntry->subEntiesLength++;

        while (*string == ' ') {
            string++;
        }

        if (*string == '\0') {
            string = nullptr;
        }
    }

    if (comma != nullptr) {
        *comma = ',';
    }

    return 0;
}

// 0x4BDE94 wmParseFindSubEncTypeMatch
static int wmParseFindSubEncTypeMatch(char* str, int* valuePtr)
{
    *valuePtr = 0;

    if (compat_stricmp(str, "player") == 0) {
        *valuePtr = -1;
        return 0;
    }

    if (wmFindEncBaseTypeMatch(str, valuePtr) == 0) {
        return 0;
    }

    if (wmReadEncBaseType(str, valuePtr) == 0) {
        return 0;
    }

    return -1;
}

// 0x4BDED8 wmFindEncBaseTypeMatch
static int wmFindEncBaseTypeMatch(char* str, int* valuePtr)
{
    for (int index = 0; index < wmMaxEncBaseTypes; index++) {
        if (compat_stricmp(wmEncBaseTypeList[index].name, str) == 0) {
            *valuePtr = index;
            return 0;
        }
    }

    *valuePtr = -1;
    return -1;
}

// 0x4BDF34 wmReadEncBaseType
static int wmReadEncBaseType(char* name, int* valuePtr)
{
    char section[40];
    snprintf(section, sizeof(section), "Encounter: %s", name);

    char key[40];
    snprintf(key, sizeof(key), "type_00");

    char* string;
    if (!configGetString(pConfigCfg, section, key, &string)) {
        return -1;
    }

    wmMaxEncBaseTypes++;

    Encounter* encounters = (Encounter*)internal_realloc(wmEncBaseTypeList, sizeof(*wmEncBaseTypeList) * wmMaxEncBaseTypes);
    if (encounters == nullptr) {
        presenter()->errorBox("\nwmConfigInit::Error Reading EncBaseType!");
        exit(1);
    }

    wmEncBaseTypeList = encounters;

    Encounter* encounter = &(encounters[wmMaxEncBaseTypes - 1]);

    // NOTE: Uninline.
    wmEncBaseTypeSlotInit(encounter);

    strncpy(encounter->name, name, 40);

    while (1) {
        if (wmParseEncBaseSubTypeStr(&(encounter->entries[encounter->entriesLength]), &string) == -1) {
            return -1;
        }

        encounter->entriesLength++;

        snprintf(key, sizeof(key), "type_%02d", encounter->entriesLength);

        if (!configGetString(pConfigCfg, section, key, &string)) {
            int team;
            configGetInt(pConfigCfg, section, "team_num", &team);

            for (int index = 0; index < encounter->entriesLength; index++) {
                EncounterEntry* encounterEntry = &(encounter->entries[index]);
                if (ProtoId(encounterEntry->pid).objectType() == OBJ_TYPE_CRITTER) {
                    encounterEntry->team = team;
                }
            }

            if (configGetString(pConfigCfg, section, "position", &string)) {
                strParseStrFromListEnum<EncounterFormationType>(&string, &(encounter->position), wmFormationStrs, ENCOUNTER_FORMATION_TYPE_COUNT);
                strParseIntWithKey(&string, "spacing", &(encounter->spacing), ":");
                strParseIntWithKey(&string, "distance", &(encounter->distance), ":");
            }

            *valuePtr = wmMaxEncBaseTypes - 1;

            return 0;
        }
    }

    return -1;
}

// 0x4BE140 wmParseEncBaseSubTypeStr
static int wmParseEncBaseSubTypeStr(EncounterEntry* encounterEntry, char** stringPtr)
{
    char* string = *stringPtr;

    // NOTE: Uninline.
    if (wmEncBaseSubTypeSlotInit(encounterEntry) == -1) {
        return -1;
    }

    if (strParseIntWithKey(&string, "ratio", &(encounterEntry->ratio), ":") == 0) {
        encounterEntry->ratioMode = ENCOUNTER_RATIO_MODE_USE_RATIO;
    }

    if (strstr(string, "dead,") == string) {
        encounterEntry->flags |= ENCOUNTER_SUBINFO_DEAD;
        string += 5;
    }

    strParseIntWithKey(&string, "pid", &(encounterEntry->pid), ":");
    if (encounterEntry->pid == 0) {
        encounterEntry->pid = ProtoId::kEmptyPid;
    }

    strParseIntWithKey(&string, "distance", &(encounterEntry->distance), ":");
    strParseIntWithKey(&string, "tilenum", &(encounterEntry->tile), ":");

    for (int index = 0; index < 10; index++) {
        if (strstr(string, "item:") == nullptr) {
            break;
        }

        wmParseEncounterItemType(&string, &(encounterEntry->items[encounterEntry->itemsLength]), &(encounterEntry->itemsLength), ":");
    }

    strParseIntWithKey(&string, "script", &(encounterEntry->scriptIdx), ":");
    wmParseConditional(&string, "if", &(encounterEntry->condition));

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE2A0 wmEncBaseTypeSlotInit
static int wmEncBaseTypeSlotInit(Encounter* encounter)
{
    encounter->name[0] = '\0';
    encounter->position = ENCOUNTER_FORMATION_TYPE_SURROUNDING;
    encounter->spacing = 1;
    encounter->distance = -1;
    encounter->entriesLength = 0;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE2C4 wmEncBaseSubTypeSlotInit
static int wmEncBaseSubTypeSlotInit(EncounterEntry* encounterEntry)
{
    encounterEntry->field_28 = -1;
    encounterEntry->ratioMode = ENCOUNTER_RATIO_MODE_SINGLE;
    encounterEntry->ratio = 100;
    encounterEntry->pid = ProtoId::kEmptyPid;
    encounterEntry->flags = ENCOUNTER_SUBINFO_NONE;
    encounterEntry->distance = 0;
    encounterEntry->tile = -1;
    encounterEntry->itemsLength = 0;
    encounterEntry->scriptIdx = -1;
    encounterEntry->team = -1;

    return wmConditionalDataInit(&(encounterEntry->condition));
}

// NOTE: Inlined.
//
// 0x4BE32C wmEncounterSubEncSlotInit
static int wmEncounterSubEncSlotInit(EncounterTableSubEntry* encounterTableSubEntry)
{
    encounterTableSubEntry->minimumCount = 1;
    encounterTableSubEntry->maximumCount = 1;
    encounterTableSubEntry->encounterIndex = -1;
    encounterTableSubEntry->situation = ENCOUNTER_SITUATION_NOTHING;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE34C wmEncounterTypeSlotInit
static int wmEncounterTypeSlotInit(EncounterTableEntry* encounterTableEntry)
{
    encounterTableEntry->flags = ENCOUNTER_ENTRY_NONE;
    encounterTableEntry->map = MAP_INVALID;
    encounterTableEntry->scenery = ENCOUNTER_SCENERY_TYPE_NORMAL;
    encounterTableEntry->chance = 0;
    encounterTableEntry->counter = -1;
    encounterTableEntry->subEntiesLength = 0;

    return wmConditionalDataInit(&(encounterTableEntry->condition));
}

// NOTE: Inlined.
//
// 0x4BE3B8 wmEncounterTableSlotInit
static int wmEncounterTableSlotInit(EncounterTable* encounterTable)
{
    encounterTable->lookupName[0] = '\0';
    encounterTable->mapsLength = 0;
    encounterTable->field_48 = 0;
    encounterTable->entriesLength = 0;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE3D4 wmTileSlotInit
static int wmTileSlotInit(TileInfo* tile)
{
    tile->fid = -1;
    tile->handle = INVALID_CACHE_ENTRY;
    tile->data = nullptr;
    tile->walkMaskName[0] = '\0';
    tile->walkMaskData = nullptr;
    tile->encounterDifficultyModifier = 0;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE400 wmTerrainTypeSlotInit
static int wmTerrainTypeSlotInit(Terrain* terrain)
{
    terrain->lookupName[0] = '\0';
    terrain->difficulty = 0;
    terrain->mapsLength = 0;

    return 0;
}

// 0x4BE378
static int wmConditionalDataInit(EncounterCondition* condition)
{
    condition->entriesLength = 0;

    for (int index = 0; index < 3; index++) {
        EncounterConditionEntry* conditionEntry = &(condition->entries[index]);
        conditionEntry->type = ENCOUNTER_CONDITION_TYPE_NONE;
        conditionEntry->conditionalOperator = ENCOUNTER_CONDITIONAL_OPERATOR_NONE;
        conditionEntry->param = 0;
        conditionEntry->value = 0;
    }

    for (int index = 0; index < 2; index++) {
        condition->logicalOperators[index] = ENCOUNTER_LOGICAL_OPERATOR_NONE;
    }

    return 0;
}

// 0x4BE414 wmParseTerrainTypes
static int wmParseTerrainTypes(Config* config, char* string)
{
    if (*string == '\0') {
        return -1;
    }

    int terrainCount = 1;

    char* pch = string;
    while (*pch != '\0') {
        if (*pch == ',') {
            terrainCount++;
        }
        pch++;
    }

    wmMaxTerrainTypes = terrainCount;

    wmTerrainTypeList = (Terrain*)internal_malloc(sizeof(*wmTerrainTypeList) * terrainCount);
    if (wmTerrainTypeList == nullptr) {
        return -1;
    }

    for (int index = 0; index < wmMaxTerrainTypes; index++) {
        Terrain* terrain = &(wmTerrainTypeList[index]);

        // NOTE: Uninline.
        wmTerrainTypeSlotInit(terrain);
    }

    compat_strlwr(string);

    pch = string;
    for (int index = 0; index < wmMaxTerrainTypes; index++) {
        Terrain* terrain = &(wmTerrainTypeList[index]);

        pch += strspn(pch, " ");

        size_t endPos = strcspn(pch, ",");
        char end = pch[endPos];
        pch[endPos] = '\0';

        size_t delimeterPos = strcspn(pch, ":");
        char delimeter = pch[delimeterPos];
        pch[delimeterPos] = '\0';

        strncpy(terrain->lookupName, pch, 40);
        terrain->difficulty = atoi(pch + delimeterPos + 1);

        pch[delimeterPos] = delimeter;
        pch[endPos] = end;

        if (end == ',') {
            pch += endPos + 1;
        }
    }

    for (int index = 0; index < wmMaxTerrainTypes; index++) {
        wmParseTerrainRndMaps(config, &(wmTerrainTypeList[index]));
    }

    return 0;
}

// 0x4BE598 wmParseTerrainRndMaps
static int wmParseTerrainRndMaps(Config* config, Terrain* terrain)
{
    char section[40];
    snprintf(section, sizeof(section), "Random Maps: %s", terrain->lookupName);

    for (;;) {
        char key[40];
        snprintf(key, sizeof(key), "map_%02d", terrain->mapsLength);

        char* string;
        if (!configGetString(config, section, key, &string)) {
            break;
        }

        if (strParseStrFromFuncEnum<Map>(&string, &(terrain->maps[terrain->mapsLength]), wmParseFindMapIdxMatch) == -1) {
            return -1;
        }

        terrain->mapsLength++;

        if (terrain->mapsLength >= 20) {
            return -1;
        }
    }

    return 0;
}

// 0x4BE61C wmParseSubTileInfo
static int wmParseSubTileInfo(TileInfo* tile, int row, int column, char* string)
{
    SubtileInfo* subtile = &(tile->subtiles[column][row]);
    subtile->state = SUBTILE_STATE_UNKNOWN;

    if (strParseStrFromFunc(&string, &(subtile->terrain), wmParseFindTerrainTypeMatch) == -1) {
        return -1;
    }

    if (strParseStrFromListEnum<SubtileFill>(&string, &(subtile->fill), wmFillStrs, SUBTILE_FILL_COUNT) == -1) {
        return -1;
    }

    for (int index = DAY_PART_FIRST; index < DAY_PART_COUNT; index++) {
        if (strParseStrFromListEnum<EncounterFrequencyType>(&string, &(subtile->encounterChance[index]), wmFreqStrs, ENCOUNTER_FREQUENCY_TYPE_COUNT) == -1) {
            return -1;
        }
    }

    if (strParseStrFromFunc(&string, &(subtile->encounterType), wmParseFindEncounterTypeMatch) == -1) {
        return -1;
    }

    return 0;
}

// 0x4BE6D4 wmParseFindEncounterTypeMatch
static int wmParseFindEncounterTypeMatch(char* string, int* valuePtr)
{
    for (int index = 0; index < wmMaxEncounterInfoTables; index++) {
        if (compat_stricmp(string, wmEncounterTableList[index].lookupName) == 0) {
            *valuePtr = index;
            return 0;
        }
    }

    debugPrint("WorldMap Error: Couldn't find match for Encounter Type!");

    *valuePtr = -1;

    return -1;
}

// 0x4BE73C wmParseFindTerrainTypeMatch
static int wmParseFindTerrainTypeMatch(char* string, int* valuePtr)
{
    for (int index = 0; index < wmMaxTerrainTypes; index++) {
        Terrain* terrain = &(wmTerrainTypeList[index]);
        if (compat_stricmp(string, terrain->lookupName) == 0) {
            *valuePtr = index;
            return 0;
        }
    }

    debugPrint("WorldMap Error: Couldn't find match for Terrain Type!");

    *valuePtr = -1;

    return -1;
}

// 0x4BE7A4 wmParseEncounterItemType
static int wmParseEncounterItemType(char** stringPtr, EncounterItem* encounterItem, int* itemCountPtr, const char* delimeters)
{
    char* string = *stringPtr;

    if (*string == '\0') {
        return -1;
    }

    compat_strlwr(string);

    if (*string == ',') {
        string++;
        *stringPtr += 1;
    }

    string += strspn(string, " ");

    size_t commaPos = strcspn(string, ",");

    char comma = string[commaPos];
    string[commaPos] = '\0';

    size_t delimPos = strcspn(string, delimeters);
    char delim = string[delimPos];
    string[delimPos] = '\0';

    bool found = false;
    if (strcmp(string, "item") == 0) {
        *stringPtr += commaPos + 1;
        found = true;
        wmParseItemType(string + delimPos + 1, encounterItem);
        *itemCountPtr += 1;
    }

    string[delimPos] = delim;
    string[commaPos] = comma;

    return found ? 0 : -1;
}

// 0x4BE888 wmParseItemType
static int wmParseItemType(char* string, EncounterItem* encounterItem)
{
    while (*string == ' ') {
        string++;
    }

    encounterItem->minimumQuantity = 1;
    encounterItem->maximumQuantity = 1;
    encounterItem->isEquipped = false;

    if (*string == '(') {
        string++;

        encounterItem->minimumQuantity = atoi(string);

        while (isdigit(*string)) {
            string++;
        }

        if (*string == '-') {
            string++;

            encounterItem->maximumQuantity = atoi(string);

            while (isdigit(*string)) {
                string++;
            }
        } else {
            encounterItem->maximumQuantity = encounterItem->minimumQuantity;
        }

        if (*string == ')') {
            string++;
        }
    }

    while (*string == ' ') {
        string++;
    }

    encounterItem->pid = atoi(string);

    while (isdigit(*string)) {
        string++;
    }

    while (*string == ' ') {
        string++;
    }

    if (strstr(string, "{wielded}") != nullptr
        || strstr(string, "(wielded)") != nullptr
        || strstr(string, "{worn}") != nullptr
        || strstr(string, "(worn)") != nullptr) {
        encounterItem->isEquipped = true;
    }

    return 0;
}

// 0x4BE988 wmParseConditional
static int wmParseConditional(char** stringPtr, const char* ifString, EncounterCondition* condition)
{
    while (condition->entriesLength < 3) {
        EncounterConditionEntry* conditionEntry = &(condition->entries[condition->entriesLength]);
        if (wmParseSubConditional(stringPtr, ifString, &(conditionEntry->type), &(conditionEntry->conditionalOperator), &(conditionEntry->param), &(conditionEntry->value)) == -1) {
            return -1;
        }

        condition->entriesLength++;

        char* andStatement = strstr(*stringPtr, "and");
        if (andStatement != nullptr) {
            *stringPtr = andStatement + 3;
            condition->logicalOperators[condition->entriesLength - 1] = ENCOUNTER_LOGICAL_OPERATOR_AND;
            continue;
        }

        char* orStatement = strstr(*stringPtr, "or");
        if (orStatement != nullptr) {
            *stringPtr = orStatement + 2;
            condition->logicalOperators[condition->entriesLength - 1] = ENCOUNTER_LOGICAL_OPERATOR_OR;
            continue;
        }

        break;
    }

    return 0;
}

// 0x4BEA24 wmParseSubConditional
static int wmParseSubConditional(char** stringPtr, const char* ifString, EncounterConditionType* typePtr, EncounterConditionalOperator* operatorPtr, int* paramPtr, int* valuePtr)
{
    char* string = *stringPtr;

    if (string == nullptr) {
        return -1;
    }

    if (*string == '\0') {
        return -1;
    }

    compat_strlwr(string);

    if (*string == ',') {
        string++;
        *stringPtr = string;
    }

    string += strspn(string, " ");

    size_t commaPos = strcspn(string, ",");

    char comma = string[commaPos];
    string[commaPos] = '\0';

    size_t parenPos = strcspn(string, "(");
    char paren = string[parenPos];
    string[parenPos] = '\0';

    bool found = false;
    if (strstr(string, ifString) == string) {
        found = true;
    }

    string[parenPos] = paren;
    string[commaPos] = comma;

    if (!found) {
        return -1;
    }

    string += parenPos + 1;

    char* pch;
    if (strstr(string, "rand(") == string) {
        string += 5;
        *typePtr = ENCOUNTER_CONDITION_TYPE_RANDOM;
        *operatorPtr = ENCOUNTER_CONDITIONAL_OPERATOR_NONE;
        *paramPtr = atoi(string);

        pch = strstr(string, ")");
        if (pch != nullptr) {
            string = pch + 1;
        }

        pch = strstr(string, ")");
        if (pch != nullptr) {
            string = pch + 1;
        }

        pch = strstr(string, ",");
        if (pch != nullptr) {
            string = pch + 1;
        }

        *stringPtr = string;
        return 0;
    } else if (strstr(string, "global(") == string) {
        string += 7;
        *typePtr = ENCOUNTER_CONDITION_TYPE_GLOBAL;
        *paramPtr = atoi(string);

        pch = strstr(string, ")");
        if (pch != nullptr) {
            string = pch + 1;
        }

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else if (strstr(string, "player(level)") == string) {
        string += 13;
        *typePtr = ENCOUNTER_CONDITION_TYPE_PLAYER;

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else if (strstr(string, "days_played") == string) {
        string += 11;
        *typePtr = ENCOUNTER_CONDITION_TYPE_DAYS_PLAYED;

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else if (strstr(string, "time_of_day") == string) {
        string += 11;
        *typePtr = ENCOUNTER_CONDITION_TYPE_TIME_OF_DAY;

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else if (strstr(string, "enctr(num_critters)") == string) {
        string += 19;
        *typePtr = ENCOUNTER_CONDITION_TYPE_NUMBER_OF_CRITTERS;

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else {
        *stringPtr = string;
        return 0;
    }

    return -1;
}

// 0x4BEEBC wmParseConditionalEval
static int wmParseConditionalEval(char** stringPtr, EncounterConditionalOperator* conditionalOperatorPtr)
{
    char* string = *stringPtr;

    *conditionalOperatorPtr = ENCOUNTER_CONDITIONAL_OPERATOR_NONE;

    EncounterConditionalOperator index;
    for (index = ENCOUNTER_CONDITIONAL_OPERATOR_FIRST; index < ENCOUNTER_CONDITIONAL_OPERATOR_COUNT; index++) {
        if (strstr(string, wmConditionalOpStrs[index]) == string) {
            break;
        }
    }

    if (index == ENCOUNTER_CONDITIONAL_OPERATOR_COUNT) {
        return -1;
    }

    *conditionalOperatorPtr = index;

    string += strlen(wmConditionalOpStrs[index]);
    while (*string == ' ') {
        string++;
    }

    *stringPtr = string;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BEF1C wmAreaSlotInit
static int wmAreaSlotInit(CityInfo* area)
{
    area->name[0] = '\0';
    area->areaId = CITY_INVALID;
    area->x = 0;
    area->y = 0;
    area->size = CITY_SIZE_LARGE;
    area->state = CITY_STATE_UNKNOWN;
    area->lockState = LOCK_STATE_UNLOCKED;
    area->visitedState = VisitedState::Unknown;
    area->mapFid = -1;
    area->labelFid = -1;
    area->entrancesLength = 0;

    return 0;
}

// 0x4BEF68 wmAreaInit
static int wmAreaInit()
{
    if (wmMapInit() == -1) {
        return -1;
    }

    ScopedConfig cfg;
    if (!cfg) {
        return -1;
    }

    if (configRead(cfg.get(), "data\\city.txt", true)) {
        if (wmParseAreasConfig(cfg.get()) == -1) {
            return -1;
        }
    }

    return 0;
}

// 0x4BF3E0 wmParseFindMapIdxMatch
static int wmParseFindMapIdxMatch(char* string, int* valuePtr)
{
    for (Map index = MAP_FIRST; index < wmMaxMapNum; index++) {
        MapInfo* map = &(wmMapInfoList[index]);
        if (compat_stricmp(string, map->lookupName) == 0) {
            *valuePtr = index;
            return 0;
        }
    }

    debugPrint("\nWorldMap Error: Couldn't find match for Map Index!");

    *valuePtr = MAP_INVALID;
    return -1;
}

// NOTE: Inlined.
//
// 0x4BF448 wmEntranceSlotInit
static int wmEntranceSlotInit(EntranceInfo* entrance)
{
    entrance->state = 0;
    entrance->x = 0;
    entrance->y = 0;
    entrance->map = MAP_INVALID;
    entrance->elevation = ELEVATION_FIRST;
    entrance->tile = 0;
    entrance->rotation = ROTATION_NE;

    return 0;
}

// 0x4BF47C wmMapSlotInit
static int wmMapSlotInit(MapInfo* map)
{
    map->lookupName[0] = '\0';
    map->field_28 = -1;
    map->field_2C = -1;
    map->mapFileName[0] = '\0';
    map->music[0] = '\0';
    map->flags = MAP_SAVED | MAP_DEAD_BODIES_AGE | MAP_PIPBOY_ACTIVE | MAP_CAN_REST_ELEVATION_0 | MAP_CAN_REST_ELEVATION_1 | MAP_CAN_REST_ELEVATION_2;
    map->ambientSoundEffectsLength = 0;
    map->startPointsLength = 0;

    return 0;
}

// 0x4BF4BC wmMapInit
static int wmMapInit()
{
    ScopedConfig config;
    if (!config) {
        return -1;
    }

    if (configRead(config.get(), "data\\maps.txt", true)) {
        if (wmParseMapsConfig(config.get()) == -1) {
            return -1;
        }
    }

    return 0;
}

// NOTE: Inlined.
//
// 0x4BF954 wmRStartSlotInit
static int wmRStartSlotInit(MapStartPointInfo* rsp)
{
    rsp->elevation = ELEVATION_FIRST;
    rsp->tile = -1;
    rsp->rotation = ROTATION_INVALID;

    return 0;
}

// 0x4BF96C wmMapMaxCount
int wmMapMaxCount()
{
    return wmMaxMapNum;
}

// 0x4BF974 wmMapIdxToName
int wmMapIdxToName(Map mapIdx, char* dest, size_t size)
{
    if (!mapIsValid(mapIdx)) {
        dest[0] = '\0';
        return -1;
    }

    snprintf(dest, size, "%s.MAP", wmMapInfoList[mapIdx].mapFileName);
    return 0;
}

// 0x4BF9BC wmMapMatchNameToIdx
Map wmMapMatchNameToIdx(char* name)
{
    compat_strlwr(name);

    char* pch = name;
    while (*pch != '\0' && *pch != '.') {
        pch++;
    }

    bool truncated = false;
    if (*pch != '\0') {
        *pch = '\0';
        truncated = true;
    }

    Map map = MAP_INVALID;

    for (Map index = MAP_FIRST; index < wmMaxMapNum; index++) {
        if (strcmp(wmMapInfoList[index].mapFileName, name) == 0) {
            map = index;
            break;
        }
    }

    if (truncated) {
        *pch = '.';
    }

    return map;
}

// 0x4BFA44 wmMapIdxIsSaveable
bool wmMapIdxIsSaveable(Map mapIdx)
{
    return (wmMapInfoList[mapIdx].flags & MAP_SAVED) != MAP_NONE;
}

// 0x4BFA64 wmMapIsSaveable
bool wmMapIsSaveable()
{
    return (wmMapInfoList[gMapHeader.index].flags & MAP_SAVED) != MAP_NONE;
}

// 0x4BFA90 wmMapDeadBodiesAge
bool wmMapDeadBodiesAge()
{
    return (wmMapInfoList[gMapHeader.index].flags & MAP_DEAD_BODIES_AGE) != MAP_NONE;
}

// 0x4BFABC wmMapCanRestHere
bool wmMapCanRestHere(int elevation)
{
    if (elevation < 0 || elevation >= ELEVATION_COUNT) {
        return false;
    }

    int overrideValue = wmGetRestOverride(gMapHeader.index, elevation);
    if (overrideValue != -1) {
        return overrideValue != 0;
    }

    MapFlags flags[3];

    // NOTE: I'm not sure why they're copied.
    memcpy(flags, _can_rest_here, sizeof(flags));

    MapInfo* map = &(wmMapInfoList[gMapHeader.index]);

    return (map->flags & flags[elevation]) != MAP_NONE;
}

void wmSetRestOverride(int map, int elevation, bool canRest)
{
    assert(map >= 0);
    assert(elevation >= -1 && elevation < ELEVATION_COUNT);

    auto result = wmRestOverrides.try_emplace(map, std::array<int8_t, 4> { -1, -1, -1, -1 });
    auto& levels = result.first->second;
    if (elevation == -1) {
        std::fill_n(levels.begin(), static_cast<std::size_t>(ELEVATION_COUNT), canRest);
    } else {
        levels[elevation] = canRest;
    }
}

int wmGetRestOverride(int map, int elevation)
{
    if (elevation < 0 || elevation >= ELEVATION_COUNT) {
        return -1;
    }
    auto it = wmRestOverrides.find(map);
    return it != wmRestOverrides.end() ? it->second[elevation] : -1;
}

// sfalldb.sav starts with a little-endian count, followed by map IDs and
// four signed bytes per map (three elevations and an unused byte).
static bool wmWriteRestMapInt(File* stream, uint32_t value)
{
    unsigned char bytes[4] = {
        static_cast<unsigned char>(value),
        static_cast<unsigned char>(value >> 8),
        static_cast<unsigned char>(value >> 16),
        static_cast<unsigned char>(value >> 24),
    };
    return fileWrite(bytes, sizeof(bytes), 1, stream) == 1;
}

static bool wmReadRestMapInt(File* stream, uint32_t& value)
{
    unsigned char bytes[4];
    if (fileRead(bytes, sizeof(bytes), 1, stream) != 1) {
        return false;
    }
    value = static_cast<uint32_t>(bytes[0])
        | (static_cast<uint32_t>(bytes[1]) << 8)
        | (static_cast<uint32_t>(bytes[2]) << 16)
        | (static_cast<uint32_t>(bytes[3]) << 24);
    return true;
}

bool wmRestOverridesSave(File* stream)
{
    if (!wmWriteRestMapInt(stream, wmRestOverrides.size())) {
        return false;
    }
    for (const auto& entry : wmRestOverrides) {
        if (!wmWriteRestMapInt(stream, entry.first)
            || fileWrite(entry.second.data(), entry.second.size(), 1, stream) != 1) {
            return false;
        }
    }
    return true;
}

bool wmRestOverridesLoad(File* stream)
{
    wmRestOverrides.clear();
    uint32_t count;
    if (!wmReadRestMapInt(stream, count)) {
        return false;
    }
    long remaining = fileGetSize(stream) - fileTell(stream);
    if (remaining < 0 || count > static_cast<unsigned long>(remaining) / 8) {
        return false;
    }

    decltype(wmRestOverrides) overrides;
    for (uint32_t index = 0; index < count; index++) {
        uint32_t map;
        std::array<int8_t, 4> levels;
        if (!wmReadRestMapInt(stream, map)
            || map > INT_MAX
            || fileRead(levels.data(), levels.size(), 1, stream) != 1) {
            return false;
        }
        for (int elevation = 0; elevation < ELEVATION_COUNT; elevation++) {
            if (levels[elevation] < -1 || levels[elevation] > 1) {
                return false;
            }
        }
        overrides.emplace(static_cast<int>(map), levels);
    }
    wmRestOverrides.swap(overrides);
    return true;
}

void wmSetRestMode(RestModeFlag mode)
{
    wmRestMode = mode & (RestModeFlag::Disabled | RestModeFlag::Strict | RestModeFlag::NoHealing);
}

void wmSetEncounterDetection(bool enabled)
{
    wmEncounterDetectionEnabled = enabled;
}

bool wmRestModeIsDisabled()
{
    return (wmRestMode & RestModeFlag::Disabled) != RestModeFlag::None;
}

bool wmRestModeIsStrict()
{
    return (wmRestMode & RestModeFlag::Strict) != RestModeFlag::None;
}

bool wmRestModeNoHealing()
{
    return (wmRestMode & RestModeFlag::NoHealing) != RestModeFlag::None;
}

// 0x4BFAFC wmMapPipboyActive
bool wmMapPipboyActive()
{
    return gameMovieIsSeen(MOVIE_VSUIT);
}

// 0x4BFB08 wmMapMarkVisited
int wmMapMarkVisited(Map mapIdx)
{
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);
    if ((map->flags & MAP_SAVED) == MAP_NONE) {
        return 0;
    }

    City areaIdx;
    if (wmMatchAreaContainingMapIdx(mapIdx, &areaIdx) == -1) {
        return -1;
    }

    // NOTE: Uninline.
    wmAreaMarkVisited(areaIdx);

    return 0;
}

// 0x4BFB64 wmMatchEntranceFromMap
static int wmMatchEntranceFromMap(City areaIdx, Map mapIdx, int* entranceIdxPtr)
{
    CityInfo* city = &(wmAreaInfoList[areaIdx]);

    for (int entranceIdx = 0; entranceIdx < city->entrancesLength; entranceIdx++) {
        EntranceInfo* entrance = &(city->entrances[entranceIdx]);

        if (mapIdx == entrance->map) {
            *entranceIdxPtr = entranceIdx;
            return 0;
        }
    }

    *entranceIdxPtr = -1;
    return -1;
}

// 0x4BFBE8 wmMatchEntranceElevFromMap
static int wmMatchEntranceElevFromMap(City areaIdx, Map mapIdx, MapElevation elevation, int* entranceIdxPtr)
{
    CityInfo* city = &(wmAreaInfoList[areaIdx]);

    for (int entranceIdx = 0; entranceIdx < city->entrancesLength; entranceIdx++) {
        EntranceInfo* entrance = &(city->entrances[entranceIdx]);
        if (entrance->map == mapIdx) {
            if (elevation == ELEVATION_INVALID || entrance->elevation == ELEVATION_INVALID || elevation == entrance->elevation) {
                *entranceIdxPtr = entranceIdx;
                return 0;
            }
        }
    }

    *entranceIdxPtr = -1;
    return -1;
}

// 0x4BFC7C wmMatchAreaFromMap
static int wmMatchAreaFromMap(Map mapIdx, City* areaIdxPtr)
{
    for (City areaIdx = CITY_FIRST; areaIdx < wmMaxAreaNum; areaIdx++) {
        CityInfo* city = &(wmAreaInfoList[areaIdx]);

        for (int entranceIdx = 0; entranceIdx < city->entrancesLength; entranceIdx++) {
            EntranceInfo* entrance = &(city->entrances[entranceIdx]);
            if (mapIdx == entrance->map) {
                *areaIdxPtr = areaIdx;
                return 0;
            }
        }
    }

    *areaIdxPtr = CITY_INVALID;
    return -1;
}

// Mark map entrance.
//
// 0x4BFD50 wmMapMarkMapEntranceState
int wmMapMarkMapEntranceState(Map mapIdx, MapElevation elevation, int state)
{
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);
    if ((map->flags & MAP_SAVED) == MAP_NONE) {
        return -1;
    }

    City areaIdx;
    if (wmMatchAreaContainingMapIdx(mapIdx, &areaIdx) == -1) {
        return -1;
    }

    int entranceIdx;
    if (wmMatchEntranceElevFromMap(areaIdx, mapIdx, elevation, &entranceIdx) == -1) {
        return -1;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    EntranceInfo* entrance = &(city->entrances[entranceIdx]);
    entrance->state = state;

    return 0;
}

// 0x4BFE0C wmWorldMap

// 0x4BFE10 wmWorldMapFunc

// 0x4C056C wmCheckGameAreaEvents
int wmCheckGameAreaEvents()
{
    bool disableSpecialAreas;
    configGetBool(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "disable_special_areas", &disableSpecialAreas, false);
    if (wmGenData.currentAreaId == CITY_FAKE_VAULT_13_A && !disableSpecialAreas) {
        // NOTE: Uninline.
        wmAreaSetVisibleState(CITY_FAKE_VAULT_13_A, CITY_STATE_UNKNOWN, true);

        // NOTE: Uninline.
        wmAreaSetVisibleState(CITY_FAKE_VAULT_13_B, CITY_STATE_KNOWN, true);

        wmAreaMarkVisitedState(CITY_FAKE_VAULT_13_B, VisitedState::Visited);
    }

    return 0;
}

// 0x4C05C4 wmInterfaceCenterOnParty

// NOTE: Inlined.
//
// 0x4C0624 wmCheckGameEvents

// Ledger H-13 (extracted from wmWorldMapFunc): one travel-sim movement step —
// party walking step, car speed bonus steps from GVARs, car sprite frame
// counter (moved with the block to preserve statement order), fuel burn
// (wmCarUseGas(100)) and the out-of-gas stop with its CAR_OUT_OF_GAS area
// placement. [worldX]/[worldY] are the mouse-derived world coordinates the
// original loop passed to wmMatchWorldPosToArea when the car dies (vanilla
// behavior, kept verbatim).
void worldmapTravelStep(int worldX, int worldY)
{
    if (worldmapEncounterFix) {
        // Sfall counts one update even when car travel adds movement steps.
        wmEncounterTravelUpdates++;
    }

    wmPartyWalkingStep();

    if (wmGenData.isInCar) {
        wmPartyWalkingStep();
        wmPartyWalkingStep();
        wmPartyWalkingStep();

        if (gameGetGlobalVar(GVAR_CAR_BLOWER)) {
            wmPartyWalkingStep();
        }

        if (gameGetGlobalVar(GVAR_NEW_RENO_CAR_UPGRADE)) {
            wmPartyWalkingStep();
        }

        if (gameGetGlobalVar(GVAR_NEW_RENO_SUPER_CAR)) {
            wmPartyWalkingStep();
            wmPartyWalkingStep();
            wmPartyWalkingStep();
        }

        wmGenData.carImageCurrentFrameIndex++;
        if (wmGenData.carImageCurrentFrameIndex >= artGetFrameCount(wmGenData.carImageFrm)) {
            wmGenData.carImageCurrentFrameIndex = 0;
        }

        wmCarUseGas(100);

        if (wmGenData.carFuel <= 0) {
            wmGenData.walkDestinationX = 0;
            wmGenData.walkDestinationY = 0;
            wmGenData.isWalking = false;

            wmMatchWorldPosToArea(worldX, worldY, &(wmGenData.currentAreaId));

            wmGenData.isInCar = false;

            if (wmGenData.currentAreaId == CITY_INVALID) {
                wmGenData.currentCarAreaId = CITY_CAR_OUT_OF_GAS;

                CityInfo* city = &(wmAreaInfoList[CITY_CAR_OUT_OF_GAS]);

                // Lock-on-demand: this runs on the DEDICATED SERVER (the travel
                // driver's step), where the worldmap UI holds no art locks, so the
                // raw getWidth()/getHeight() reads were 0 and the "ran out of gas"
                // marker landed half a sprite off.
                int sphereWidth;
                int sphereHeight;
                wmCitySizeDimensions(city->size, &sphereWidth, &sphereHeight);
                int hotspotWidth;
                int hotspotHeight;
                wmHotspotDimensions(&hotspotWidth, &hotspotHeight);
                int worldmapX = wmGenData.worldPosX + hotspotWidth / 2 + sphereWidth / 2;
                int worldmapY = wmGenData.worldPosY + hotspotHeight / 2 + sphereHeight / 2;
                wmAreaSetWorldPos(CITY_CAR_OUT_OF_GAS, worldmapX, worldmapY);

                city->state = CITY_STATE_KNOWN;
                city->visitedState = VisitedState::Known;

                wmGenData.currentAreaId = CITY_CAR_OUT_OF_GAS;
            } else {
                wmGenData.currentCarAreaId = wmGenData.currentAreaId;
            }

            debugPrint("\nRan outta gas!");
        }
    }
}

// Ledger H-13 (extracted from wmWorldMapFunc): travel rest-heal cadence —
// _partyMemberRestingHeal(3) at most once per 1000ms of walking. Returns true
// when a heal step was applied; the caller renders hit points and records
// [now] as the new heal timestamp (both stay at their original positions in
// the UI loop, preserving statement order).
bool worldmapTravelRestHeal(unsigned int now, unsigned int partyHealTime)
{
    if (getTicksBetween(now, partyHealTime) > 1000) {
        if (_partyMemberRestingHeal(3)) {
            return true;
        }
    }

    return false;
}

// Ledger H-13 (extracted from wmWorldMapFunc): exploration marking (the H-16
// wmMarkSubTileRadiusVisited scout-radius rule) and arrival detection — when
// the walk distance is exhausted, stop walking and re-match the current area.
void worldmapTravelMarkVisited()
{
    wmMarkSubTileRadiusVisited(wmGenData.worldPosX, wmGenData.worldPosY);

    if (wmGenData.walkDistance <= 0) {
        wmGenData.isWalking = false;
        wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosY, &(wmGenData.currentAreaId));
    }
}

// Ledger H-13 (extracted from wmWorldMapFunc): travel game-clock advance —
// 18000 ticks (30 game minutes) per travel step, with queue events processed
// along the way. Returns true when time was actually added (the caller then
// re-checks the user-quit flag, which queue events can raise).
bool worldmapTravelClockTick()
{
    return wmGameTimeIncrement(18000);
}

// Ledger H-13 (extracted from wmWorldMapFunc): random encounter dispatch —
// rolls wmRndEncounterOccurred and, for car travel into a staged encounter
// map, re-matches the car's area. Returns true when an encounter occurred;
// the caller performs the fade + mapLoadById(wmGenData.encounterMapId) at
// their original positions (encounterMapId is unchanged in between, so its
// re-test in the caller is equivalent to the original single test).
bool worldmapTravelEncounterCheck()
{
    Map mapToLoad = MAP_INVALID;
    if (wmRndEncounterOccurred(&mapToLoad)) {
        // The travel drivers read the destination from the staged state.
        wmGenData.encounterMapId = mapToLoad;
        if (mapToLoad != MAP_INVALID) {
            if (wmGenData.isInCar) {
                wmCarParkAtMapArea(mapToLoad);
            }
        }

        return true;
    }

    return false;
}

// Ledger H-13: core query for the travel state the UI loop (and the headless
// probe) gates each tick on.
bool wmPartyIsWalking()
{
    return wmGenData.isWalking;
}

// Co-op random-encounter prompt barrier (see worldmap.h). Mirrors the movie
// barrier (game_movie_state.cc): the server emits EVENT_ENCOUNTER_PROMPT, then
// spins the pump until the FIRST viewer answers (encaccept/encdecline drives
// worldmapEncounterAnswer). Null pump = client / SP / golden / no viewers → the
// caller falls back to its default (enter), so those paths never change.
static std::function<bool()> gEncounterServerPump;
static bool gEncounterAnswered = false;
static bool gEncounterAccepted = false;

void worldmapEncounterSetServerPump(std::function<bool()> pump)
{
    gEncounterServerPump = std::move(pump);
}

void worldmapEncounterAnswer(bool accept)
{
    // FIRST ANSWER WINS: later answers (another viewer, or a late decline from a
    // dismissed prompt) are ignored — the flag is cleared before the next prompt.
    if (gEncounterAnswered) {
        return;
    }
    gEncounterAccepted = accept;
    gEncounterAnswered = true;
}

// Returns the player's choice for a detected encounter. Emits the prompt and
// block-and-pumps for the first answer; on bail (no viewers / quit) defaults to
// entering, matching the pre-stream dedicated-server behavior. Always dismisses
// any other viewer still showing the prompt on release.
static bool wmEncounterPromptBarrier(const char* title, const char* body)
{
    // TEMP DIAGNOSTIC [wmenc]: "I got the Outdoorsman XP but no prompt appeared, and
    // then I was in the encounter anyway" has three indistinguishable causes and this
    // is the only place that can tell them apart: no pump installed (we return enter
    // without ever asking), a bail (nobody left to answer → enter), or an ANSWER that
    // arrived so fast it must have come from the client's own queued input rather than
    // from a person. Ordinary play prints two lines per encounter.
    if (gEncounterServerPump == nullptr) {
        fprintf(stderr, "[wmenc] prompt SKIPPED — no server pump installed; defaulting to ENTER\n");
        return true; // no viewers to prompt (probe / bare server) → enter
    }
    fprintf(stderr, "[wmenc] prompt emitted: \"%s\" / \"%s\"\n",
        title != nullptr ? title : "(null)", body != nullptr ? body : "(null)");
    presenter()->encounterPrompt(title, body);
    gEncounterAnswered = false;
    bool bailed = false;
    int spins = 0;
    while (!gEncounterAnswered) {
        spins++;
        if (!gEncounterServerPump()) {
            bailed = true;
            break;
        }
    }
    fprintf(stderr, "[wmenc] prompt released: bailed=%d accept=%d pumpSpins=%d\n",
        bailed ? 1 : 0, gEncounterAccepted ? 1 : 0, spins);
    presenter()->encounterClose(); // break other viewers out of their prompt box
    return bailed ? true : gEncounterAccepted;
}

// Ledger H-14 (extracted from wmInterfaceInit): sim-side steps of the
// map -> worldmap transition. Save & unload the active map...
void wmTransitionSaveMap()
{
    // On a VIEWER the world is server-authoritative and gets torn down + rebuilt by
    // the next rebaseline blob (applyBlob → mapLoad → _obj_remove_all). Running the
    // vanilla local save here would _obj_remove_all NOW and free the client's
    // player-actor objects — which lack OBJECT_NO_REMOVE on the viewer (stripped by
    // _obj_load_player_actor so extras die on rebaseline) — leaving gDude and glide
    // refs dangling → heap-use-after-free at the next interface paint
    // (wmInterfaceExit → critterGetItem1(gDude)) and in advanceGlides. The server
    // and single-player still save normally (their actors carry NO_REMOVE).
    if (clientViewerActive()) {
        return;
    }
    _map_save_in_game(true);
}

// ...and, once the worldmap session is up, suspend and clear the script
// engine (pairs wmTransitionResumeScripts).
void wmTransitionSuspendScripts()
{
    scriptsDisable();

    // ►►►► THE VIEWER'S HALF OF @1b007f6, AND IT KILLED THE CLIENT. The server driver
    // stopped doing this destructive step at screen-open for exactly one reason:
    // vanilla's worldmap has ONE exit (enter a location) so a mapLoadById always
    // rebuilds what was destroyed, while OURS can exit having loaded nothing (ESC, and
    // every pump bail). The client's worldmap has the same two doors — and the same
    // teardown, which nobody moved. The sibling above already refuses the object half
    // for a viewer; this is the script half.
    //
    // Left in, it is a hard crash, not a degradation: _scr_remove_all SKIPS scripts
    // flagged SCRIPT_FLAG_0x10 (the dude script and every party member) but still calls
    // programListFree(), which frees their Program. Those survivors keep both the freed
    // pointer AND SCRIPT_FLAG_0x01 ("program already loaded"), so scriptExecProc never
    // reloads them — it reads program->flags out of freed memory and calls
    // _executeProcedure on it. Cancelling the trip re-enables scripts over that
    // wreckage, and the next map_update heartbeat runs it:
    //   _executeProcedure -> _setupCall -> programReturnStackPushValue: "Stack overflow"
    //   (a garbage return-stack count) -> programFatalError -> siglongjmp on a jmp_buf
    //   that was never set -> SIGSEGV.
    // Exactly the trace in the 2026-07-27 core (queueProcessEvents ->
    // scriptsExecMapUpdateScripts -> scriptExecProc), and it is the SECOND worldmap trip
    // that dies because the first one is what frees the programs.
    //
    // Skipping it costs the viewer nothing: scriptsDisable() alone covers the whole trip
    // (scriptExecProc is the single funnel for every proc, queued timed events included,
    // and early-returns while disabled), and the real teardown still happens where it
    // belongs — the rebaseline's mapLoad -> _obj_remove_all -> _scr_remove_all. Single
    // player keeps the vanilla behavior; it has no ESC out of the worldmap.
    if (clientViewerActive()) {
        return;
    }

    _scr_remove_all();
}

// Ledger H-15 (extracted from wmInterfaceExit): clear the staged random
// encounter on leaving the worldmap...
void wmEncounterStagingClear()
{
    wmGenData.encounterIconIsVisible = false;
    wmGenData.encounterMapId = MAP_INVALID;
    wmGenData.encounterTableId = -1;
    wmGenData.encounterEntryId = -1;
    // Drop an unflushed description with the encounter it describes. Single player
    // never flushes (its presenter printed the line at the source, suppression flag
    // and all), and this is the one call vanilla already makes on every worldmap
    // exit — so the buffer cannot survive into a later, unrelated encounter.
    wmEncounterDescription[0] = '\0';
}

// Emit the encounter description that mapLoad's suppression window swallowed. Called
// by the server's worldmap driver immediately after the encounter map is loaded, i.e.
// once emissions are live again and the world the line is about actually exists. A
// no-op when there is nothing pending, so calling it on a plain city arrival is free.
void worldmapForceNextEncounter()
{
    wmForceNextEncounter = true;
}

void wmEncounterDescriptionFlush()
{
    if (wmEncounterDescription[0] == '\0') {
        return;
    }
    presenter()->consoleMessage(wmEncounterDescription);
    wmEncounterDescription[0] = '\0';
}

// ...and resume the script engine for the entered map.
void wmTransitionResumeScripts()
{
    scriptsEnable();
}

static bool wmEncounterCheckDue()
{
    if (worldmapEncounterFix) {
        if (wmEncounterTravelUpdates < worldmapEncounterRate) {
            return false;
        }

        wmEncounterTravelUpdates = 0;
        return true;
    }

    // The 1500ms encounter rate-limit rides the same time base as the rest of
    // the travel loop. Under the server loop the sim clock (fixed step) is that
    // base (SERVER_LOOP_DESIGN.md §1), so the wmtravel driver's per-step clock
    // advance makes this cadence a function of steps walked rather than of how
    // many getTicks() calls happened to occur. Legacy path keeps getTicks().
    unsigned int now = serverLoopActive() ? simClockNow() : getTicks();
    if (getTicksBetween(now, wmLastRndTime) < 1500) {
        return false;
    }

    wmLastRndTime = now;
    return true;
}

// 0x4C0634 wmRndEncounterOccurred
static int wmRndEncounterOccurred(Map* mapToLoadPtr)
{
    assert(mapToLoadPtr != nullptr);
    *mapToLoadPtr = MAP_INVALID;

    if (!wmEncounterCheckDue()) {
        return 0;
    }

    if (abs(wmGenData.oldWorldPosX - wmGenData.worldPosX) < 3) {
        return 0;
    }

    if (abs(wmGenData.oldWorldPosY - wmGenData.worldPosY) < 3) {
        return 0;
    }

    City areaIdx;
    wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosY, &areaIdx);
    if (areaIdx != CITY_INVALID) {
        return 0;
    }

    if (!gDidMeetFrankHorrigan) {
        unsigned int gameTime = gameTimeGetTime();
        if (gameTime / GAME_TIME_TICKS_PER_DAY > 35) {
            // SFALL: Add a flashing icon to the Horrigan encounter.
            if (!serverLoopActive()) {
                wmBlinkRndEncounterIcon(true);
            }

            wmGenData.encounterMapId = MAP_INVALID;
            gDidMeetFrankHorrigan = true;
            if (wmGenData.isInCar) {
                wmCarParkAtMapArea(MAP_IN_GAME_MOVIE1);
            }

            if (!serverLoopActive()) {
                mapLoadById(MAP_IN_GAME_MOVIE1);
            } else {
                // The dedicated worldmap driver owns map loading. Calling mapLoadById
                // from this check leaves the driver with no staged map and strands all
                // viewers on an unclickable world map. Stage the movie exactly like a
                // random encounter; server_worldmap.cc performs the load after ending
                // the worldmap session.
                *mapToLoadPtr = MAP_IN_GAME_MOVIE1;
            }
            return 1;
        }
    }

    // SFALL: Handle forced encounter.
    // CE: In Sfall a check for forced encounter is inserted instead of check
    // for Horrigan encounter (above). This implemenation gives Horrigan
    // encounter a priority.
    if (wmForceEncounterMapId != -1) {
        if ((wmForceEncounterFlags & ENCOUNTER_FLAG_NO_CAR) != ENCOUNTER_FLAG_NONE) {
            if (wmGenData.isInCar) {
                wmCarParkAtMapArea(wmForceEncounterMapId);
            }
        }

        if (!serverLoopActive()) {
            // For unknown reason fadeout and blinking icon are mutually exclusive.
            if ((wmForceEncounterFlags & ENCOUNTER_FLAG_FADEOUT) != ENCOUNTER_FLAG_NONE) {
                // Match sfall: leave the encounter screen black on worldmap exit.
                // Its script is responsible for the next fade in.
                paletteFadeTo(gPaletteBlack);
            } else if ((wmForceEncounterFlags & ENCOUNTER_FLAG_NO_ICON) == ENCOUNTER_FLAG_NONE) {
                bool special = (wmForceEncounterFlags & ENCOUNTER_FLAG_ICON_SP) != ENCOUNTER_FLAG_NONE;
                wmBlinkRndEncounterIcon(special);
            }
        }

        if (!serverLoopActive()) {
            mapLoadById(wmForceEncounterMapId);
        } else {
            // Staged for the travel driver, as Frank Horrigan is above: a map loaded from in
            // here would leave everybody on the world map. The encounter table has no part in
            // it, so nothing from an earlier roll may be put on the map.
            *mapToLoadPtr = wmForceEncounterMapId;
            wmGenData.encounterTableId = -1;
            wmGenData.encounterEntryId = -1;
        }

        wmForceEncounterMapId = MAP_INVALID;
        wmForceEncounterFlags = ENCOUNTER_FLAG_NONE;

        return 1;
    }

    // NOTE: Uninline.
    wmPartyFindCurSubTile();

    Daytime dayPart;
    int gameTimeHour = gameTimeGetHour();
    // CE: vanilla has gameTimeHour <= 600, so day doesn't start until 6:01
    if (gameTimeHour >= 1800 || gameTimeHour < 600) {
        dayPart = DAY_PART_NIGHT;
    } else if (gameTimeHour >= 1200) {
        dayPart = DAY_PART_AFTERNOON;
    } else {
        dayPart = DAY_PART_MORNING;
    }

    int frequency = wmFreqValues[wmGenData.currentSubtile->encounterChance[dayPart]];
    if (frequency > 0 && frequency < 100) {
        int modifier = frequency / 15;
        switch (settings.preferences.game_difficulty) {
        case GAME_DIFFICULTY_EASY:
            frequency -= modifier;
            break;
        case GAME_DIFFICULTY_HARD:
            frequency += modifier;
            break;
        case GAME_DIFFICULTY_NORMAL:
            break;
        }
    }

    int chance = randomBetween(0, 100);
    // Consume the test hook here, where the frequency roll would otherwise end the
    // check. Taken BEFORE the early return and unconditionally, so one `encnext` arms
    // exactly one encounter whether or not the dice would have obliged.
    bool forced = wmForceNextEncounter;
    wmForceNextEncounter = false;
    if (!forced && chance >= frequency) {
        return 0;
    }

    // CE: No encounter candidate.
    if (wmRndEncounterPick() == -1) {
        return 0;
    }

    EncounterTable* encounterTable = &(wmEncounterTableList[wmGenData.encounterTableId]);
    EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[wmGenData.encounterEntryId]);
    Map encounterMapId = wmGenData.encounterMapId;
    bool specialEncounter = (encounterTableEntry->flags & ENCOUNTER_ENTRY_SPECIAL) != ENCOUNTER_ENTRY_NONE;
    switch (scriptHooks_Encounter(EncounterHookEventType::RandomEncounter, &encounterMapId, specialEncounter, wmGenData.encounterTableId, wmGenData.encounterEntryId)) {
    case EncounterHookResult::ContinueTravel:
        wmGenData.oldWorldPosX = wmGenData.worldPosX;
        wmGenData.oldWorldPosY = wmGenData.worldPosY;
        wmClearRandomEncounterState();
        return 0;
    case EncounterHookResult::LoadMapDirectly:
        if (!serverLoopActive()) {
            wmBlinkRndEncounterIcon(specialEncounter);
        }
        *mapToLoadPtr = encounterMapId;
        wmGenData.oldWorldPosX = wmGenData.worldPosX;
        wmGenData.oldWorldPosY = wmGenData.worldPosY;
        wmClearRandomEncounterState();
        return 1;
    case EncounterHookResult::ContinueEncounter:
        wmGenData.encounterMapId = encounterMapId;
        break;
    }

    if ((encounterTableEntry->flags & ENCOUNTER_ENTRY_SPECIAL) != ENCOUNTER_ENTRY_NONE) {
        if (wmTryMatchAreaContainingMapIdx(wmGenData.encounterMapId, &areaIdx)) {
            CityInfo* city = &(wmAreaInfoList[areaIdx]);
            // Same lock-on-demand reason as the out-of-gas placement above: the
            // encounter check runs server-side with no worldmap UI, so reading these
            // sizes straight gave 0 and put the special-encounter marker in the wrong
            // spot on the map every player then sees.
            int sphereWidth;
            int sphereHeight;
            wmCitySizeDimensions(city->size, &sphereWidth, &sphereHeight);
            int hotspotWidth;
            int hotspotHeight;
            wmHotspotDimensions(&hotspotWidth, &hotspotHeight);
            int worldmapX = wmGenData.worldPosX + hotspotWidth / 2 + sphereWidth / 2;
            int worldmapY = wmGenData.worldPosY + hotspotHeight / 2 + sphereHeight / 2;
            wmAreaSetWorldPos(areaIdx, worldmapX, worldmapY);

            if (city->lockState != LOCK_STATE_LOCKED) {
                city->state = CITY_STATE_KNOWN;
            }
        } else {
            debugPrint("HOOK_ENCOUNTER: special encounter remapped to map %d without worldmap area", wmGenData.encounterMapId);
        }
    }

    // Blinking.
    if (!serverLoopActive()) {
        wmBlinkRndEncounterIcon((encounterTableEntry->flags & ENCOUNTER_ENTRY_SPECIAL) != ENCOUNTER_ENTRY_NONE);
    }

    if (wmGenData.isInCar) {
        int modifiers[DAY_PART_COUNT];

        // NOTE: I'm not sure why they're copied.
        memcpy(modifiers, dayPartEncounterFrequencyModifiers, sizeof(dayPartEncounterFrequencyModifiers));

        frequency -= modifiers[dayPart];
    }

    bool randomEncounterIsDetected = false;
    if (wmEncounterDetectionEnabled) {
        if (frequency > chance) {
            // GROUP scope: travelling is something the whole party does, so every online
            // living player's Outdoorsman counts (partyGetBestSkillValue widens to them).
            // Before this an extra who was the party's designated scout contributed nothing
            // and it read as bad luck.
            int partyBest = partyGetBestSkillValue(SKILL_OUTDOORSMAN);
            int outdoorsman = partyBest;

            // The Motion Sensor helps whoever is CARRYING it, not only the host: the bonus
            // used to search gDude's inventory alone, so an extra packing the scanner gave
            // the party no benefit at all.
            int actorCount = playerActorCount();
            for (int slot = 0; slot < actorCount; slot++) {
                Object* carrier = playerActorAt(slot);
                if (carrier == nullptr || !playerActorOnline(slot)) {
                    continue;
                }
                Object* scanner = objectGetCarriedObjectByProtoId(carrier, ItemProtoTypeId::MotionSensor);
                if (scanner != nullptr && carrier == scanner->owner) {
                    outdoorsman += 20;
                    break;
                }
            }

            if (outdoorsman > 95) {
                outdoorsman = 95;
            }

            TileInfo* tile;
            // NOTE: Uninline.
            wmFindCurTileFromPos(wmGenData.worldPosX, wmGenData.worldPosY, &tile);
            debugPrint("\nEncounter Difficulty Mod: %d", tile->encounterDifficultyModifier);

            int outdoorsmanBeforeTile = outdoorsman;
            outdoorsman += tile->encounterDifficultyModifier;

            // TEMP DIAGNOSTIC [wmenc]: THE DECISION POINT for "I have never once seen the
            // encounter yes/no prompt". Detection is the ONLY gate in front of it, and it is
            // this single comparison — so the question is whether the roll is unlucky or
            // whether `outdoorsman` is simply 0, in which case the prompt is unreachable by
            // construction and no amount of playing will ever show it. partyGetBestSkillValue
            // is the suspect: on a dedicated server there is no acting-player scope out here
            // on the worldmap, and a 0 from it looks exactly like bad luck from the outside.
            // Vanilla start is ~25-35, so a party best of 0 is the tell.
            int detectRoll = randomBetween(1, 100);
            if (forced) {
                // Arm detection too: an undetected encounter drops you straight in with no
                // prompt, which is the one outcome this hook exists to skip past.
                detectRoll = 0;
            }
            fprintf(stderr, "[wmenc] detect: partyBest=%d +sensor/cap=%d +tileMod=%d => outdoorsman=%d roll=%d -> %s\n",
                partyBest, outdoorsmanBeforeTile,
                tile->encounterDifficultyModifier, outdoorsman, detectRoll,
                detectRoll < outdoorsman ? "DETECTED (prompt)" : "undetected (no prompt, straight in)");

            if (detectRoll < outdoorsman) {
                randomEncounterIsDetected = true;

                int xp = 100 - outdoorsman;
                if (xp > 0) {
                    // SFALL: Display actual xp received.
                    debugPrint("WorldMap: Giving Player [%d] Experience For Catching Rnd Encounter!", xp);

                    // Credit the player whose Outdoorsman actually carried the roll. The
                    // award used to have no subject at all, so it landed on slot 0 however
                    // the encounter was spotted — and the line was broadcast, telling every
                    // player they had earned it.
                    //
                    // The party travels as one and is paid as one (stat.h, party
                    // experience): everyone playing gets the award and their own copy of
                    // the line. Not shared, the only recipient is the spotter, null
                    // included, and this is the single award it always was.
                    Object* spotter = partyGetBestSkillPlayerActor(SKILL_OUTDOORSMAN);

                    PartyXpShare shares[kMaxPlayerActors];
                    int shareCount = pcPartyXpAward(xp, spotter, "encounter spotted", shares);

                    for (int index = 0; index < shareCount; index++) {
                        Object* recipient = shares[index].actor;
                        int xpGained = shares[index].gained;

                        MessageListItem messageListItem;
                        char* text = getmsg(&gMiscMessageList, &messageListItem, 8500);
                        if (strlen(text) < 110) {
                            char formattedText[120];
                            snprintf(formattedText, sizeof(formattedText), text, xpGained);
                            presenter()->consoleMessageStyled(recipient != nullptr ? recipient->netId : 0,
                                kMsgChannelReward, formattedText);
                        } else {
                            debugPrint("WorldMap: Error: Rnd Encounter string too long!");
                        }
                    }
                }
            }
        } else {
            randomEncounterIsDetected = true;
        }
    }

    wmGenData.oldWorldPosX = wmGenData.worldPosX;
    wmGenData.oldWorldPosY = wmGenData.worldPosY;

    // TEMP DIAGNOSTIC [wmenc]: the SPOT decision, which is what decides whether a
    // prompt happens at all. A failed Outdoorsman roll means the party never saw the
    // encounter coming, so vanilla gives no prompt and drops you straight in — that
    // is correct, and it is indistinguishable from a broken prompt without this line.
    fprintf(stderr, "[wmenc] roll: table=%d entry=%d map=%d detected=%d (chance=%d freq=%d inCar=%d)\n",
        wmGenData.encounterTableId, wmGenData.encounterEntryId, wmGenData.encounterMapId,
        randomEncounterIsDetected ? 1 : 0, chance, frequency, wmGenData.isInCar ? 1 : 0);

    if (randomEncounterIsDetected) {
        MessageListItem messageListItem;

        const char* title = worldmapEncDefaultMsg[0];
        const char* body = worldmapEncDefaultMsg[1];

        title = getmsg(&wmMsgFile, &messageListItem, 2999);
        body = getmsg(&wmMsgFile, &messageListItem, 3000 + 50 * wmGenData.encounterTableId + wmGenData.encounterEntryId);
        // The accept/decline prompt is client UI — showDialogBox aborts on the
        // core-only server. On the dedicated server STREAM it to the viewer(s) and
        // block-and-pump for the first answer (first-answer-wins), mirroring the
        // dialog/movie barriers; no viewers → the barrier defaults to entering.
        // Single-player / golden take the unchanged showDialogBox path.
        bool enter = true;
        if (serverDedicatedActive()) {
            enter = wmEncounterPromptBarrier(title, body);
        } else {
            enter = showDialogBox(title, &body, 1, 169, 116, COLOR_AMBER, nullptr, COLOR_AMBER, DialogBoxOptions::Large | DialogBoxOptions::YesNoButtons) != 0;
        }
        if (!enter) {
            wmClearRandomEncounterState();
            return 0;
        }
    }

    *mapToLoadPtr = wmGenData.encounterMapId;
    return 1;
}

static void wmClearRandomEncounterState()
{
    wmGenData.encounterIconIsVisible = false;
    wmGenData.encounterMapId = MAP_INVALID;
    wmGenData.encounterTableId = -1;
    wmGenData.encounterEntryId = -1;
}

static bool wmTryMatchAreaContainingMapIdx(Map mapIdx, City* areaIdxPtr)
{
    assert(areaIdxPtr != nullptr);

    return wmMatchAreaContainingMapIdx(mapIdx, areaIdxPtr) == 0;
}

// NOTE: Inlined.
//
// 0x4C0BE4 wmPartyFindCurSubTile
static int wmPartyFindCurSubTile()
{
    return wmFindCurSubTileFromPos(wmGenData.worldPosX, wmGenData.worldPosY, &(wmGenData.currentSubtile));
}

// 0x4C0C00 wmFindCurSubTileFromPos
static int wmFindCurSubTileFromPos(int x, int y, SubtileInfo** subtilePtr)
{
    int tileIndex = y / WM_TILE_HEIGHT * wmNumHorizontalTiles + x / WM_TILE_WIDTH % wmNumHorizontalTiles;
    TileInfo* tile = &(wmTileInfoList[tileIndex]);

    int column = y % WM_TILE_HEIGHT / WM_SUBTILE_SIZE;
    int row = x % WM_TILE_WIDTH / WM_SUBTILE_SIZE;
    *subtilePtr = &(tile->subtiles[column][row]);

    return 0;
}

// NOTE: Inlined.
//
// 0x4C0CA8 wmFindCurTileFromPos
static int wmFindCurTileFromPos(int x, int y, TileInfo** tilePtr)
{
    int tileIndex = y / WM_TILE_HEIGHT * wmNumHorizontalTiles + x / WM_TILE_WIDTH % wmNumHorizontalTiles;
    *tilePtr = &(wmTileInfoList[tileIndex]);

    return 0;
}

// 0x4C0CF4 wmRndEncounterPick
static int wmRndEncounterPick()
{
    if (wmGenData.currentSubtile == nullptr) {
        // NOTE: Uninline.
        wmPartyFindCurSubTile();
    }

    wmGenData.encounterTableId = wmGenData.currentSubtile->encounterType;

    EncounterTable* encounterTable = &(wmEncounterTableList[wmGenData.encounterTableId]);

    int candidates[41];
    int candidatesLength = 0;
    int totalChance = 0;
    for (int index = 0; index < encounterTable->entriesLength; index++) {
        EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[index]);

        bool selected = true;
        if (wmEvalConditional(&(encounterTableEntry->condition), nullptr) == 0) {
            selected = false;
        }

        if (encounterTableEntry->counter == 0) {
            selected = false;
        }

        if (selected) {
            candidates[candidatesLength++] = index;
            totalChance += encounterTableEntry->chance;
        }
    }

    // CE: Fix crash/getting stuck on an empty map when the encounter table has no available entries.
    if (candidatesLength <= 0) {
        return -1;
    }

    int effectiveLuck = critterGetStat(gDude, STAT_LUCK) - 5;
    int chance = randomBetween(0, totalChance) + effectiveLuck;

    if (partyGetBestPerkRank(PERK_EXPLORER) > 0) {
        chance += 2;
    }

    if (partyGetBestPerkRank(PERK_RANGER) > 0) {
        chance += 1;
    }

    if (partyGetBestPerkRank(PERK_SCOUT) > 0) {
        chance += 1;
    }

    switch (settings.preferences.game_difficulty) {
    case GAME_DIFFICULTY_EASY:
        chance += 5;
        if (chance > totalChance) {
            chance = totalChance;
        }
        break;
    case GAME_DIFFICULTY_HARD:
        chance -= 5;
        if (chance < 0) {
            chance = 0;
        }
        break;
    case GAME_DIFFICULTY_NORMAL:
        break;
    }

    int index;
    for (index = 0; index < candidatesLength; index++) {
        EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[candidates[index]]);
        if (chance < encounterTableEntry->chance) {
            break;
        }

        chance -= encounterTableEntry->chance;
    }

    if (index == candidatesLength) {
        index = candidatesLength - 1;
    }

    wmGenData.encounterEntryId = candidates[index];

    EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[wmGenData.encounterEntryId]);
    if (encounterTableEntry->counter > 0) {
        encounterTableEntry->counter--;
    }

    if (encounterTableEntry->map == MAP_INVALID) {
        if (encounterTable->mapsLength <= 0) {
            Terrain* terrain = &(wmTerrainTypeList[wmGenData.currentSubtile->terrain]);
            int randommapIdx = randomBetween(0, terrain->mapsLength - 1);
            wmGenData.encounterMapId = terrain->maps[randommapIdx];
        } else {
            int randommapIdx = randomBetween(0, encounterTable->mapsLength - 1);
            wmGenData.encounterMapId = encounterTable->maps[randommapIdx];
        }
    } else {
        wmGenData.encounterMapId = encounterTableEntry->map;
    }

    return 0;
}

// 0x4C0FA4 wmSetupRandomEncounter
int wmSetupRandomEncounter()
{
    MessageListItem messageListItem;

    // A map staged without a table entry (cutscene, hook-chosen map) has nothing to spawn.
    if (wmGenData.encounterMapId == MAP_INVALID || wmGenData.encounterTableId == -1) {
        return 0;
    }

    EncounterTable* encounterTable = &(wmEncounterTableList[wmGenData.encounterTableId]);
    EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[wmGenData.encounterEntryId]);

    char* prefix = getmsg(&wmMsgFile, &messageListItem, 2998);
    if (prefix[0] != '\0') {
        char formattedText[512];
        snprintf(formattedText, sizeof(formattedText),
            "%s %s",
            prefix,
            getmsg(&wmMsgFile, &messageListItem, 3000 + 50 * wmGenData.encounterTableId + wmGenData.encounterEntryId));
        presenter()->consoleMessage(formattedText);
        // ►► ...AND THAT CALL REACHES NO VIEWER, because we are INSIDE mapLoad's emission
        // suppression window (map.cc opens it at the top and closes it at the very bottom;
        // wmSetupRandomEncounter is called from the middle). The network presenter drops
        // every console line for the duration — deliberately, so a joining client is not
        // buried in the map's own lifecycle flood — while the local/SP presenter ignores
        // the flag and prints as always. So single player names the encounter and co-op
        // says nothing at all: you fade in surrounded by hostiles with no idea what they
        // are. Keep a copy for the driver to emit once the window has closed.
        snprintf(wmEncounterDescription, sizeof(wmEncounterDescription), "%s", formattedText);
    }

    int gameDifficulty = settings.preferences.game_difficulty;
    switch (encounterTableEntry->scenery) {
    case ENCOUNTER_SCENERY_TYPE_NONE:
    case ENCOUNTER_SCENERY_TYPE_LIGHT:
    case ENCOUNTER_SCENERY_TYPE_NORMAL:
    case ENCOUNTER_SCENERY_TYPE_HEAVY:
        debugPrint("\nwmSetupRandomEncounter: Scenery Type: %s", wmSceneryStrs[encounterTableEntry->scenery]);
        break;
    default:
        debugPrint("\nERROR: wmSetupRandomEncounter: invalid Scenery Type!");
        return -1;
    }

    Object* prevCritter = nullptr;
    for (int index = 0; index < encounterTableEntry->subEntiesLength; index++) {
        EncounterTableSubEntry* encounterTableSubEntry = &(encounterTableEntry->subEntries[index]);

        int critterCount = randomBetween(encounterTableSubEntry->minimumCount, encounterTableSubEntry->maximumCount);

        switch (gameDifficulty) {
        case GAME_DIFFICULTY_EASY:
            critterCount -= 2;
            if (critterCount < encounterTableSubEntry->minimumCount) {
                critterCount = encounterTableSubEntry->minimumCount;
            }
            break;
        case GAME_DIFFICULTY_HARD:
            critterCount += 2;
            break;
        }

        // Sizing, not gating: a bigger real group draws a bigger encounter, which is
        // the group-effects ruling and costs nobody access to anything.
        int partyMemberCount = partyGroupSize();
        if (partyMemberCount > 2) {
            critterCount += 2;
        }

        if (critterCount != 0) {
            Object* critter = nullptr;
            if (wmSetupCritterObjs(encounterTableSubEntry->encounterIndex, &critter, critterCount) == -1) {
                scriptsRequestWorldMap();
                return -1;
            }

            if (index > 0) {
                if (prevCritter != nullptr) {
                    if (prevCritter != critter) {
                        if (encounterTableEntry->subEntiesLength != 1) {
                            if (encounterTableEntry->subEntiesLength == 2 && !isInCombat() && critter != nullptr) {
                                prevCritter->data.critter.combat.whoHitMe = critter;
                                critter->data.critter.combat.whoHitMe = prevCritter;

                                CombatStartData combat;
                                combat.attacker = prevCritter;
                                combat.defender = critter;
                                combat.actionPointsBonus = 0;
                                combat.accuracyBonus = 0;
                                combat.damageBonus = 0;
                                combat.minDamage = 0;
                                combat.maxDamage = 500;
                                combat.overrideAttackResults = 0;

                                _caiSetupTeamCombat(critter, prevCritter);
                                _scripts_request_combat_locked(&combat);
                            }
                        } else {
                            if (!isInCombat()) {
                                prevCritter->data.critter.combat.whoHitMe = gDude;

                                CombatStartData combat;
                                combat.attacker = prevCritter;
                                combat.defender = gDude;
                                combat.actionPointsBonus = 0;
                                combat.accuracyBonus = 0;
                                combat.damageBonus = 0;
                                combat.minDamage = 0;
                                combat.maxDamage = 500;
                                combat.overrideAttackResults = 0;

                                _caiSetupTeamCombat(gDude, prevCritter);
                                _scripts_request_combat_locked(&combat);
                            }
                        }
                    }
                }
            }

            prevCritter = critter;
        }
    }

    return 0;
}

// wmSetupCritterObjs
// 0x4C11FC wmSetupCritterObjs
static int wmSetupCritterObjs(int encounterIndex, Object** critterPtr, int critterCount)
{
    if (encounterIndex == -1) {
        return 0;
    }

    *critterPtr = nullptr;

    Encounter* encounter = &(wmEncBaseTypeList[encounterIndex]);

    debugPrint("\nwmSetupCritterObjs: typeIdx: %d, Formation: %s", encounterIndex, wmFormationStrs[encounter->position]);

    if (wmSetupRndNextTileNumInit(encounter) == -1) {
        return -1;
    }

    for (int index = 0; index < encounter->entriesLength; index++) {
        EncounterEntry* encounterEntry = &(encounter->entries[index]);

        if (ProtoId(encounterEntry->pid) == ProtoId::Empty()) {
            continue;
        }

        if (!wmEvalConditional(&(encounterEntry->condition), &critterCount)) {
            continue;
        }

        int encounterEntryCritterCount;
        switch (encounterEntry->ratioMode) {
        case ENCOUNTER_RATIO_MODE_USE_RATIO:
            encounterEntryCritterCount = encounterEntry->ratio * critterCount / 100;
            break;
        case ENCOUNTER_RATIO_MODE_SINGLE:
            encounterEntryCritterCount = 1;
            break;
        default:
            assert(false && "Should be unreachable");
        }

        if (encounterEntryCritterCount < 1) {
            encounterEntryCritterCount = 1;
        }

        for (int critterIndex = 0; critterIndex < encounterEntryCritterCount; critterIndex++) {
            int tile;
            if (wmSetupRndNextTileNum(encounter, encounterEntry, &tile) == -1) {
                debugPrint("\nERROR: wmSetupCritterObjs: wmSetupRndNextTileNum:");
                continue;
            }

            if (ProtoId(encounterEntry->pid) == ProtoId::Empty()) {
                continue;
            }

            Object* object;
            if (objectCreateWithProtoId(&object, ProtoId(encounterEntry->pid)) == -1) {
                return -1;
            }

            if (*critterPtr == nullptr) {
                if (ProtoId(encounterEntry->pid).objectType() == OBJ_TYPE_CRITTER) {
                    *critterPtr = object;
                }
            }

            if (encounterEntry->team != -1) {
                if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
                    object->data.critter.combat.team = encounterEntry->team;
                }
            }

            if (encounterEntry->scriptIdx != -1) {
                if (object->sid != -1) {
                    scriptRemove(object->sid);
                    object->sid = -1;
                }

                objectSetScript(object, SCRIPT_TYPE_CRITTER, encounterEntry->scriptIdx - 1);
            }

            if (encounter->position != ENCOUNTER_FORMATION_TYPE_SURROUNDING) {
                objectSetLocation(object, tile, gElevation, nullptr);
            } else {
                objectAttemptPlacement(object, tile, ELEVATION_FIRST, 0);
            }

            Rotation rotation = tileGetRotationTo(tile, gDude->tile);
            objectSetRotation(object, rotation, nullptr);

            for (int itemIndex = 0; itemIndex < encounterEntry->itemsLength; itemIndex++) {
                EncounterItem* encounterItem = &(encounterEntry->items[itemIndex]);

                int quantity;
                if (encounterItem->maximumQuantity == encounterItem->minimumQuantity) {
                    quantity = encounterItem->maximumQuantity;
                } else {
                    quantity = randomBetween(encounterItem->minimumQuantity, encounterItem->maximumQuantity);
                }

                if (quantity == 0) {
                    continue;
                }

                Object* item;
                const ProtoId protoId = ProtoId(encounterItem->pid);
                if (objectCreateWithProtoId(&item, protoId) == -1) {
                    return -1;
                }

                if (protoId == ItemProtoTypeId::Money) {
                    if (partyGetBestPerkRank(PERK_FORTUNE_FINDER) > 0) {
                        quantity *= 2;
                    }
                }

                if (itemAdd(object, item, quantity) == -1) {
                    return -1;
                }

                _obj_disconnect(item, nullptr);

                if (encounterItem->isEquipped) {
                    if (inventoryEquip(object, item, HAND_RIGHT) == -1) {
                        debugPrint("\nERROR: wmSetupCritterObjs: Inven Wield Failed: %d on %s: Critter Fid: %d", item->pid, critterGetName(object), object->fid);
                    }
                }
            }

            if ((encounterEntry->flags & ENCOUNTER_SUBINFO_DEAD) != 0
                && ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
                critterKill(object, ANIM_INVALID, false);
            }
        }
    }

    return 0;
}

// 0x4C155C wmSetupRndNextTileNumInit
static int wmSetupRndNextTileNumInit(Encounter* encounter)
{
    for (int index = 0; index < 2; index++) {
        wmRndCenterRotations[index] = ROTATION_NE;
        wmRndTileDirs[index] = ROTATION_NE;
        wmRndCenterTiles[index] = -1;

        if (index & 1) {
            wmRndRotOffsets[index] = 5;
        } else {
            wmRndRotOffsets[index] = 1;
        }
    }

    wmRndCallCount = 0;

    switch (encounter->position) {
    case ENCOUNTER_FORMATION_TYPE_SURROUNDING:
        wmRndCenterTiles[0] = gDude->tile;
        wmRndTileDirs[0] = static_cast<Rotation>(randomBetween(ROTATION_FIRST, ROTATION_LAST));

        wmRndOriginalCenterTile = wmRndCenterTiles[0];

        return 0;
    case ENCOUNTER_FORMATION_TYPE_STRAIGHT_LINE:
    case ENCOUNTER_FORMATION_TYPE_DOUBLE_LINE:
    case ENCOUNTER_FORMATION_TYPE_WEDGE:
    case ENCOUNTER_FORMATION_TYPE_CONE:
    case ENCOUNTER_FORMATION_TYPE_HUDDLE: {
        MapInfo* map = &(wmMapInfoList[gMapHeader.index]);
        if (map->startPointsLength != 0) {
            int rspIndex = randomBetween(0, map->startPointsLength - 1);
            MapStartPointInfo* rsp = &(map->startPoints[rspIndex]);

            wmRndCenterTiles[0] = rsp->tile;
            wmRndCenterTiles[1] = wmRndCenterTiles[0];

            wmRndCenterRotations[0] = rsp->rotation;
            wmRndCenterRotations[1] = wmRndCenterRotations[0];
        } else {
            wmRndCenterRotations[0] = ROTATION_NE;
            wmRndCenterRotations[1] = ROTATION_NE;

            wmRndCenterTiles[0] = gDude->tile;
            wmRndCenterTiles[1] = gDude->tile;
        }

        wmRndTileDirs[0] = tileGetRotationTo(wmRndCenterTiles[0], gDude->tile);
        wmRndTileDirs[1] = tileGetRotationTo(wmRndCenterTiles[1], gDude->tile);

        wmRndOriginalCenterTile = wmRndCenterTiles[0];

        return 0;
    }
    default:
        debugPrint("\nERROR: wmSetupCritterObjs: invalid Formation Type!");

        return -1;
    }
}

// Determines tile to place the next object in the EncounterEntry at.
//
// wmSetupRndNextTileNum
// 0x4C16F0 wmSetupRndNextTileNum
static int wmSetupRndNextTileNum(Encounter* encounter, EncounterEntry* encounterEntry, int* tilePtr)
{
    int tile;

    int attempt = 0;
    while (true) {
        switch (encounter->position) {
        case ENCOUNTER_FORMATION_TYPE_SURROUNDING: {
            int distance;
            if (encounterEntry->distance != 0) {
                distance = encounterEntry->distance;
            } else {
                distance = randomBetween(-2, 2);

                distance += critterGetStat(gDude, STAT_PERCEPTION);

                if (partyGetBestPerkRank(PERK_CAUTIOUS_NATURE) > 0) {
                    distance += perkGetCautiousNatureBonus();
                }
            }

            if (distance < 0) {
                distance = 0;
            }

            int origin = encounterEntry->tile;
            if (origin == -1) {
                origin = tileGetTileInDirection(gDude->tile, wmRndTileDirs[0], distance);
            }

            wmRndTileDirs[0]++;
            if (wmRndTileDirs[0] >= ROTATION_COUNT) {
                wmRndTileDirs[0] = ROTATION_FIRST;
            }

            int randomizedDistance = randomBetween(0, distance / 2);
            Rotation randomizedRotation = static_cast<Rotation>(randomBetween(ROTATION_FIRST, ROTATION_LAST));
            tile = tileGetTileInDirection(origin, (randomizedRotation + wmRndTileDirs[0]) % ROTATION_COUNT, randomizedDistance);
            break;
        }
        case ENCOUNTER_FORMATION_TYPE_STRAIGHT_LINE:
            tile = wmRndCenterTiles[wmRndIndex];
            if (wmRndCallCount != 0) {
                Rotation rotation = (wmRndTileDirs[wmRndIndex] + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT;
                int origin = tileGetTileInDirection(wmRndCenterTiles[wmRndIndex], rotation, encounter->spacing);
                tile = tileGetTileInDirection(origin, (rotation + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT, encounter->spacing);
                wmRndCenterTiles[wmRndIndex] = tile;
                wmRndIndex = 1 - wmRndIndex;
            }
            break;
        case ENCOUNTER_FORMATION_TYPE_DOUBLE_LINE:
            tile = wmRndCenterTiles[wmRndIndex];
            if (wmRndCallCount != 0) {
                Rotation rotation = (wmRndTileDirs[wmRndIndex] + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT;
                int origin = tileGetTileInDirection(wmRndCenterTiles[wmRndIndex], rotation, encounter->spacing);
                tile = tileGetTileInDirection(origin, (rotation + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT, encounter->spacing);
                wmRndCenterTiles[wmRndIndex] = tile;
                wmRndIndex = 1 - wmRndIndex;
            }
            break;
        case ENCOUNTER_FORMATION_TYPE_WEDGE:
            tile = wmRndCenterTiles[wmRndIndex];
            if (wmRndCallCount != 0) {
                tile = tileGetTileInDirection(wmRndCenterTiles[wmRndIndex], (wmRndTileDirs[wmRndIndex] + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT, encounter->spacing);
                wmRndCenterTiles[wmRndIndex] = tile;
                wmRndIndex = 1 - wmRndIndex;
            }
            break;
        case ENCOUNTER_FORMATION_TYPE_CONE:
            tile = wmRndCenterTiles[wmRndIndex];
            if (wmRndCallCount != 0) {
                tile = tileGetTileInDirection(wmRndCenterTiles[wmRndIndex], (wmRndTileDirs[wmRndIndex] + 3 + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT, encounter->spacing);
                wmRndCenterTiles[wmRndIndex] = tile;
                wmRndIndex = 1 - wmRndIndex;
            }
            break;
        case ENCOUNTER_FORMATION_TYPE_HUDDLE:
            tile = wmRndCenterTiles[0];
            if (wmRndCallCount != 0) {
                wmRndTileDirs[0] = (wmRndTileDirs[0] + 1) % ROTATION_COUNT;
                tile = tileGetTileInDirection(wmRndCenterTiles[0], wmRndTileDirs[0], encounter->spacing);
                wmRndCenterTiles[0] = tile;
            }
            break;
        default:
            assert(false && "Should be unreachable");
        }

        ++attempt;
        ++wmRndCallCount;

        if (wmEvalTileNumForPlacement(tile)) {
            break;
        }

        debugPrint("\nWARNING: EVAL-TILE-NUM FAILED!");

        if (tileDistanceBetween(wmRndOriginalCenterTile, wmRndCenterTiles[wmRndIndex]) > 25) {
            return -1;
        }

        if (attempt > 25) {
            return -1;
        }
    }

    debugPrint("\nwmSetupRndNextTileNum:TileNum: %d", tile);

    *tilePtr = tile;

    return 0;
}

// 0x4C1A64 wmEvalTileNumForPlacement
bool wmEvalTileNumForPlacement(int tile)
{
    if (_obj_blocking_at(gDude, tile, gElevation) != nullptr) {
        return false;
    }

    if (pathfinderFindPath(gDude, gDude->tile, tile, nullptr, 0, _obj_shoot_blocking_at) == 0) {
        return false;
    }

    return true;
}

// 0x4C1AC8 wmEvalConditional
static bool wmEvalConditional(EncounterCondition* condition, int* critterCountPtr)
{
    int value;

    bool matches = true;
    for (int index = 0; index < condition->entriesLength; index++) {
        EncounterConditionEntry* conditionEntry = &(condition->entries[index]);

        matches = true;
        switch (conditionEntry->type) {
        case ENCOUNTER_CONDITION_TYPE_GLOBAL:
            value = gameGetGlobalVar(static_cast<GameGlobalVar>(conditionEntry->param));
            if (!wmEvalSubConditional(value, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_NUMBER_OF_CRITTERS:
            if (!wmEvalSubConditional(*critterCountPtr, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_RANDOM:
            value = randomBetween(0, 100);
            if (value > conditionEntry->param) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_PLAYER:
            value = pcGetStat(PC_STAT_LEVEL);
            if (!wmEvalSubConditional(value, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_DAYS_PLAYED:
            value = gameTimeGetTime();
            if (!wmEvalSubConditional(value / GAME_TIME_TICKS_PER_DAY, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_TIME_OF_DAY:
            value = gameTimeGetHour();
            if (!wmEvalSubConditional(value / 100, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        default:
            break;
        }

        if (!matches) {
            // FIXME: Can overflow with all 3 conditions specified.
            if (condition->logicalOperators[index] == ENCOUNTER_LOGICAL_OPERATOR_AND) {
                break;
            }
        }
    }

    return matches;
}

// 0x4C1C0C wmEvalSubConditional
static bool wmEvalSubConditional(int operand1, EncounterConditionalOperator condionalOperator, int operand2)
{
    switch (condionalOperator) {
    case ENCOUNTER_CONDITIONAL_OPERATOR_EQUAL:
        return operand1 == operand2;
    case ENCOUNTER_CONDITIONAL_OPERATOR_NOT_EQUAL:
        return operand1 != operand2;
    case ENCOUNTER_CONDITIONAL_OPERATOR_LESS_THAN:
        return operand1 < operand2;
    case ENCOUNTER_CONDITIONAL_OPERATOR_GREATER_THAN:
        return operand1 > operand2;
    default:
        return false;
    }
}

// 0x4C1C50 wmGameTimeIncrement
static bool wmGameTimeIncrement(int ticksToAdd)
{
    if (ticksToAdd == 0) {
        return false;
    }

    // SFALL: Fix Pathfinder perk.
    int pathfinderRank = partyGetBestPerkRank(PERK_PATHFINDER);
    double newTicks = static_cast<double>(ticksToAdd) * (1.0 - static_cast<double>(pathfinderRank) * 0.25) * gScriptWorldMapMulti + gameTimeIncRemainder;
    gameTimeIncRemainder = modf(newTicks, &newTicks);
    ticksToAdd = static_cast<int>(newTicks);

    while (ticksToAdd != 0) {
        unsigned int gameTime = gameTimeGetTime();
        unsigned int nextEventTime = queueGetNextEventTime();
        int ticksToNextEvent = ticksToAdd;
        if (ticksToAdd > 0 && nextEventTime != 0) {
            const unsigned int ticksUntilEvent = nextEventTime > gameTime ? nextEventTime - gameTime : 0;
            ticksToNextEvent = static_cast<int>(std::min(ticksUntilEvent, static_cast<unsigned int>(ticksToAdd)));
        }
        ticksToAdd -= ticksToNextEvent;

        gameTimeAddTicks(ticksToNextEvent);

        // NOTE: Uninline.
        if (!serverLoopActive()) {
            wmInterfaceDialSyncTime(true);
            wmInterfaceRefreshDate(true);
        }

        EventType interruption;
        queueProcessEvents(&interruption);
        if (interruption == EVENT_TYPE_POISON || _game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
            break;
        }
    }

    return true;
}

// Reads .msk file if needed.
//
// 0x4C1CE8 wmGrabTileWalkMask
static int wmGrabTileWalkMask(int tileIdx)
{
    TileInfo* tileInfo = &(wmTileInfoList[tileIdx]);
    if (tileInfo->walkMaskData != nullptr) {
        return 0;
    }

    if (*tileInfo->walkMaskName == '\0') {
        return 0;
    }

    tileInfo->walkMaskData = (unsigned char*)internal_malloc(13200);
    if (tileInfo->walkMaskData == nullptr) {
        return -1;
    }

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "data\\%s.msk", tileInfo->walkMaskName);

    File* stream = fileOpen(path, "rb");
    if (stream == nullptr) {
        return -1;
    }

    int rc = 0;

    if (fileReadUInt8List(stream, tileInfo->walkMaskData, 13200) == -1) {
        rc = -1;
    }

    fileClose(stream);

    return rc;
}

// 0x4C1D9C wmWorldPosInvalid
static bool wmWorldPosInvalid(int x, int y)
{
    int tileIdx = y / WM_TILE_HEIGHT * wmNumHorizontalTiles + x / WM_TILE_WIDTH % wmNumHorizontalTiles;
    if (wmGrabTileWalkMask(tileIdx) == -1) {
        return false;
    }

    TileInfo* tileDescription = &(wmTileInfoList[tileIdx]);
    unsigned char* mask = tileDescription->walkMaskData;
    if (mask == nullptr) {
        return false;
    }

    // Mask length is 13200, which is 300 * 44
    // 44 * 8 is 352, which is probably left 2 bytes intact
    // TODO: Check math.
    int pos = (y % WM_TILE_HEIGHT) * 44 + (x % WM_TILE_WIDTH) / 8;
    int bit = 1 << (((x % WM_TILE_WIDTH) / 8) & 3);
    return (mask[pos] & bit) != 0;
}

// 0x4C1E54 wmPartyInitWalking
void wmPartyInitWalking(int x, int y)
{
    // A destination off the map (a client can send anything) would walk past the tile table.
    if (wmNumHorizontalTiles > 0 && wmMaxTileNum >= wmNumHorizontalTiles) {
        x = std::clamp(x, 0, WM_TILE_WIDTH * wmNumHorizontalTiles - 1);
        y = std::clamp(y, 0, WM_TILE_HEIGHT * (wmMaxTileNum / wmNumHorizontalTiles) - 1);
    }

    wmGenData.walkDestinationX = x;
    wmGenData.walkDestinationY = y;
    wmGenData.currentAreaId = CITY_INVALID;
    wmGenData.isWalking = true;
    wmLastTravelTick = getTicks();

    int dx = abs(x - wmGenData.worldPosX);
    int dy = abs(y - wmGenData.worldPosY);

    if (dx < dy) {
        wmGenData.walkDistance = dy;
        wmGenData.walkLineDeltaMainAxisStep = 2 * dx;
        wmGenData.walkWorldPosMainAxisStepX = 0;
        wmGenData.walkLineDelta = 2 * dx - dy;
        wmGenData.walkLineDeltaCrossAxisStep = 2 * (dx - dy);
        wmGenData.walkWorldPosCrossAxisStepX = 1;
        wmGenData.walkWorldPosMainAxisStepY = 1;
        wmGenData.walkWorldPosCrossAxisStepY = 1;
    } else {
        wmGenData.walkDistance = dx;
        wmGenData.walkLineDeltaMainAxisStep = 2 * dy;
        wmGenData.walkWorldPosMainAxisStepY = 0;
        wmGenData.walkLineDelta = 2 * dy - dx;
        wmGenData.walkLineDeltaCrossAxisStep = 2 * (dy - dx);
        wmGenData.walkWorldPosMainAxisStepX = 1;
        wmGenData.walkWorldPosCrossAxisStepX = 1;
        wmGenData.walkWorldPosCrossAxisStepY = 1;
    }

    if (wmGenData.walkDestinationX < wmGenData.worldPosX) {
        wmGenData.walkWorldPosCrossAxisStepX = -wmGenData.walkWorldPosCrossAxisStepX;
        wmGenData.walkWorldPosMainAxisStepX = -wmGenData.walkWorldPosMainAxisStepX;
    }

    if (wmGenData.walkDestinationY < wmGenData.worldPosY) {
        wmGenData.walkWorldPosCrossAxisStepY = -wmGenData.walkWorldPosCrossAxisStepY;
        wmGenData.walkWorldPosMainAxisStepY = -wmGenData.walkWorldPosMainAxisStepY;
    }

    if (!serverLoopActive() && !wmCursorIsVisible()) {
        wmInterfaceCenterOnParty();
    }
}

bool wmTravelTickDue(unsigned int now)
{
    // The default previously advanced once per rendered frame. Use the normal
    // frame budget in gameplay time so slow motion doesn't slow input/rendering.
    unsigned int delay = worldmapTravelDelay == 0 ? 1000 / 60 : worldmapTravelDelay;

    if (getTicksBetween(now, wmLastTravelTick) < delay) {
        return false;
    }

    wmLastTravelTick += delay;
    if (getTicksBetween(now, wmLastTravelTick) >= delay) {
        // Drop accumulated ticks after a stall instead of advancing in bursts.
        wmLastTravelTick = now;
    }

    return true;
}

// 0x4C1F90 wmPartyWalkingStep
static void wmPartyWalkingStep()
{
    if (wmGenData.walkDistance <= 0) {
        return;
    }

    _terrainCounter++;
    if (_terrainCounter > 4) {
        _terrainCounter = 1;
    }

    // NOTE: Uninline.
    wmPartyFindCurSubTile();

    Terrain* terrain = &(wmTerrainTypeList[wmGenData.currentSubtile->terrain]);
    // SFALL: Fix Pathfinder perk.
    int terrainDifficulty = terrain->difficulty;
    if (terrainDifficulty < 1) {
        terrainDifficulty = 1;
    }

    if (_terrainCounter / terrainDifficulty >= 1) {
        if (wmGenData.walkLineDelta >= 0) {
            if (wmWorldPosInvalid(wmGenData.walkWorldPosCrossAxisStepX + wmGenData.worldPosX, wmGenData.walkWorldPosCrossAxisStepY + wmGenData.worldPosY)) {
                wmGenData.walkDestinationX = 0;
                wmGenData.walkDestinationY = 0;
                wmGenData.isWalking = false;
                wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosX, &(wmGenData.currentAreaId));
                wmGenData.walkDistance = 0;
                return;
            }

            wmGenData.walkLineDelta += wmGenData.walkLineDeltaCrossAxisStep;
            wmGenData.worldPosX += wmGenData.walkWorldPosCrossAxisStepX;
            wmGenData.worldPosY += wmGenData.walkWorldPosCrossAxisStepY;

            if (!serverLoopActive()) {
                wmInterfaceScrollPixel(1,
                    1,
                    wmGenData.walkWorldPosCrossAxisStepX,
                    wmGenData.walkWorldPosCrossAxisStepY,
                    nullptr,
                    false);
            }
        } else {
            if (wmWorldPosInvalid(wmGenData.walkWorldPosMainAxisStepX + wmGenData.worldPosX, wmGenData.walkWorldPosMainAxisStepY + wmGenData.worldPosY) == 1) {
                wmGenData.walkDestinationX = 0;
                wmGenData.walkDestinationY = 0;
                wmGenData.isWalking = false;
                wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosX, &(wmGenData.currentAreaId));
                wmGenData.walkDistance = 0;
                return;
            }

            wmGenData.walkLineDelta += wmGenData.walkLineDeltaMainAxisStep;
            wmGenData.worldPosY += wmGenData.walkWorldPosMainAxisStepY;
            wmGenData.worldPosX += wmGenData.walkWorldPosMainAxisStepX;

            if (!serverLoopActive()) {
                wmInterfaceScrollPixel(1,
                    1,
                    wmGenData.walkWorldPosMainAxisStepX,
                    wmGenData.walkWorldPosMainAxisStepY,
                    nullptr,
                    false);
            }
        }

        if (worldmapTrailMarkers) {
            SubtileInfo* markerSubtile;
            wmFindCurSubTileFromPos(wmGenData.worldPosX, wmGenData.worldPosY, &markerSubtile);
            wmAddTrailMarker(markerSubtile->terrain, wmGenData.worldPosX, wmGenData.worldPosY);
        }

        wmGenData.walkDistance -= 1;
        if (wmGenData.walkDistance == 0) {
            wmGenData.walkDestinationY = 0;
            wmGenData.isWalking = false;
            wmGenData.walkDestinationX = 0;
        }
    }
}

// 0x4C219C wmInterfaceScrollTabsStart

// 0x4C2270 wmInterfaceScrollTabsStop

// NOTE: Inlined.
//
// 0x4C2290 wmInterfaceScrollTabsUpdate

// 0x4C2324 wmInterfaceInit

// 0x4C2E44 wmInterfaceExit

// NOTE: Inlined.
//
// 0x4C31E8 wmInterfaceScroll

// FIXME: There is small bug in this function. There is [success] flag returned
// by reference so that calling code can update scrolling mouse cursor to invalid
// range. It works OK on straight directions. But in diagonals when scrolling in
// one direction is possible (and in fact occured), it will still be reported as
// error.
//
// 0x4C3200 wmInterfaceScrollPixel

// 0x4C32EC wmMouseBkProc

// NOTE: Inlined.
//
// 0x4C340C wmMarkSubTileOffsetVisited
static int wmMarkSubTileOffsetVisited(int tile, int subtileX, int subtileY, int offsetX, int offsetY)
{
    return wmMarkSubTileOffsetVisitedFunc(tile, subtileX, subtileY, offsetX, offsetY, SUBTILE_STATE_VISITED);
}

// NOTE: Inlined.
//
// 0x4C3420 wmMarkSubTileOffsetKnown
static int wmMarkSubTileOffsetKnown(int tile, int subtileX, int subtileY, int offsetX, int offsetY)
{
    return wmMarkSubTileOffsetVisitedFunc(tile, subtileX, subtileY, offsetX, offsetY, SUBTILE_STATE_KNOWN);
}

// 0x4C3434 wmMarkSubTileOffsetVisitedFunc
static int wmMarkSubTileOffsetVisitedFunc(int tile, int subtileX, int subtileY, int offsetX, int offsetY, SubtileState subtileState)
{
    int actualTile;
    int actualSubtileX;
    int actualSubtileY;
    TileInfo* tileInfo;
    SubtileInfo* subtileInfo;

    actualSubtileX = subtileX + offsetX;
    actualTile = tile;
    actualSubtileY = subtileY + offsetY;

    if (actualSubtileX >= 0) {
        if (actualSubtileX >= SUBTILE_GRID_WIDTH) {
            if (tile % wmNumHorizontalTiles == wmNumHorizontalTiles - 1) {
                return -1;
            }

            actualTile = tile + 1;
            actualSubtileX %= SUBTILE_GRID_WIDTH;
        }
    } else {
        if (!(tile % wmNumHorizontalTiles)) {
            return -1;
        }

        actualSubtileX += SUBTILE_GRID_WIDTH;
        actualTile = tile - 1;
    }

    if (actualSubtileY >= 0) {
        if (actualSubtileY >= SUBTILE_GRID_HEIGHT) {
            if (actualTile > wmMaxTileNum - wmNumHorizontalTiles - 1) {
                return -1;
            }

            actualTile += wmNumHorizontalTiles;
            actualSubtileY %= SUBTILE_GRID_HEIGHT;
        }
    } else {
        if (actualTile < wmNumHorizontalTiles) {
            return -1;
        }

        actualSubtileY += SUBTILE_GRID_HEIGHT;
        actualTile -= wmNumHorizontalTiles;
    }

    tileInfo = &(wmTileInfoList[actualTile]);
    subtileInfo = &(tileInfo->subtiles[actualSubtileY][actualSubtileX]);
    if (subtileState != SUBTILE_STATE_KNOWN || subtileInfo->state == SUBTILE_STATE_UNKNOWN) {
        subtileInfo->state = subtileState;
    }

    return 0;
}

// 0x4C3550 wmMarkSubTileRadiusVisited
static void wmMarkSubTileRadiusVisited(int x, int y)
{
    int radius = 1;

    if (partyGetBestPerkRank(PERK_SCOUT) > 0) {
        radius = 2;
    }

    wmSubTileMarkRadiusVisited(x, y, radius);
}

static void wmSubTileMarkRadiusKnown(int x, int y, int radius)
{
    int tile = x / WM_TILE_WIDTH % wmNumHorizontalTiles + y / WM_TILE_HEIGHT * wmNumHorizontalTiles;
    int subtileX = x % WM_TILE_WIDTH / WM_SUBTILE_SIZE;
    int subtileY = y % WM_TILE_HEIGHT / WM_SUBTILE_SIZE;

    for (int offsetY = -radius; offsetY <= radius; offsetY++) {
        for (int offsetX = -radius; offsetX <= radius; offsetX++) {
            // NOTE: Uninline.
            wmMarkSubTileOffsetKnown(tile, subtileX, subtileY, offsetX, offsetY);
        }
    }
}

void wmAreaGetMarkWorldPos(CityInfo* city, int* xPtr, int* yPtr)
{
    assert(city != nullptr);
    assert(xPtr != nullptr);
    assert(yPtr != nullptr);

    int markHalfWidth = WM_VIEW_X;
    int markHalfHeight = WM_VIEW_Y;

    switch (city->size) {
    case CITY_SIZE_SMALL:
        markHalfWidth = 7;
        markHalfHeight = 6;
        break;
    case CITY_SIZE_MEDIUM:
        markHalfWidth = 12;
        markHalfHeight = 11;
        break;
    case CITY_SIZE_LARGE:
        break;
    default:
        break;
    }

    int x = city->x + markHalfWidth - WM_VIEW_X;
    int y = city->y + markHalfHeight - WM_VIEW_Y;

    *xPtr = std::max(x, 0);
    *yPtr = std::max(y, 0);
}

// 0x4C35A8 wmSubTileMarkRadiusVisited
int wmSubTileMarkRadiusVisited(int x, int y, int radius)
{
    int tile;
    int subtileX;
    int subtileY;
    int offsetX;
    int offsetY;
    SubtileInfo* subtile;

    tile = x / WM_TILE_WIDTH % wmNumHorizontalTiles + y / WM_TILE_HEIGHT * wmNumHorizontalTiles;
    subtileX = x % WM_TILE_WIDTH / WM_SUBTILE_SIZE;
    subtileY = y % WM_TILE_HEIGHT / WM_SUBTILE_SIZE;

    for (offsetY = -radius; offsetY <= radius; offsetY++) {
        for (offsetX = -radius; offsetX <= radius; offsetX++) {
            // NOTE: Uninline.
            wmMarkSubTileOffsetKnown(tile, subtileX, subtileY, offsetX, offsetY);
        }
    }

    subtile = &(wmTileInfoList[tile].subtiles[subtileY][subtileX]);
    subtile->state = SUBTILE_STATE_VISITED;

    switch (subtile->fill) {
    case SUBTILE_FILL_S:
        while (subtileY-- > 0) {
            // NOTE: Uninline.
            wmMarkSubTileOffsetVisited(tile, subtileX, subtileY, 0, 0);
        }
        break;
    case SUBTILE_FILL_W:
        while (subtileX-- >= 0) {
            // NOTE: Uninline.
            wmMarkSubTileOffsetVisited(tile, subtileX, subtileY, 0, 0);
        }

        if (tile % wmNumHorizontalTiles > 0) {
            for (subtileX = 0; subtileX < SUBTILE_GRID_WIDTH; subtileX++) {
                // NOTE: Uninline.
                wmMarkSubTileOffsetVisited(tile - 1, subtileX, subtileY, 0, 0);
            }
        }
        break;
    default:
        break;
    }

    return 0;
}

// 0x4C3740 wmSubTileGetVisitedState
int wmSubTileGetVisitedState(int x, int y, int* statePtr)
{
    TileInfo* tile;
    SubtileInfo* subtile;

    tile = &(wmTileInfoList[y / WM_TILE_HEIGHT * wmNumHorizontalTiles + x / WM_TILE_WIDTH % wmNumHorizontalTiles]);
    subtile = &(tile->subtiles[y % WM_TILE_HEIGHT / WM_SUBTILE_SIZE][x % WM_TILE_WIDTH / WM_SUBTILE_SIZE]);
    *statePtr = subtile->state;

    return 0;
}

// Load tile art if needed.
//
// 0x4C37EC wmTileGrabArt

// 0x4C3830 wmInterfaceRefresh

// 0x4C3C9C wmInterfaceRefreshDate

// The city-circle sprite dimensions are pure GEOMETRY that the sim reads (area
// hit-testing, worldmap positioning) but only the worldmap UI ever locks the art:
// `wmSphereData[].frmImage` is locked by wmInterfaceInit and unlocked by
// wmInterfaceExit (worldmap_ui.cc), both client-only. On the dedicated server —
// and on any client path that runs outside wmWorldMapFunc — the image is UNLOCKED,
// so getWidth()/getHeight() return 0 and every size-relative comparison silently
// collapses to an exact-pixel test.
//
// Lock on demand and restore, exactly like the CE fix already carried by
// wmTeleportToArea below. Locking is idempotent-safe: when the UI already holds
// the lock we read straight through and leave it alone.
static void wmCitySizeDimensions(CitySize citySize, int* widthPtr, int* heightPtr)
{
    CitySizeDescription* citySizeDescription = &(wmSphereData[citySize]);

    bool wasLocked = citySizeDescription->frmImage.isLocked();
    if (!wasLocked) {
        citySizeDescription->frmImage.lock(FrmId(citySizeDescription->fid));
    }

    *widthPtr = citySizeDescription->frmImage.getWidth();
    *heightPtr = citySizeDescription->frmImage.getHeight();

    if (!wasLocked) {
        citySizeDescription->frmImage.unlock();
    }
}

// Same class, same fix, for the town-map SELECTOR art (hotspot1.frm): locked by
// wmInterfaceInit / unlocked by wmInterfaceExit, both client-only, so a sim path
// that reads its size outside an open worldmap screen gets 0. The two callers are
// the marker placements below (car-out-of-gas, special encounter) — both run on the
// dedicated server, where they were writing a marker position half a sprite off.
// Keep the fid in sync with wmInterfaceInit (worldmap_ui.cc).
static void wmHotspotDimensions(int* widthPtr, int* heightPtr)
{
    bool wasLocked = wmGenData.hotspotNormalFrmImage.isLocked();
    if (!wasLocked) {
        wmGenData.hotspotNormalFrmImage.lock(InterfaceFrameId::TownMapHotspot1);
    }

    *widthPtr = wmGenData.hotspotNormalFrmImage.getWidth();
    *heightPtr = wmGenData.hotspotNormalFrmImage.getHeight();

    if (!wasLocked) {
        wmGenData.hotspotNormalFrmImage.unlock();
    }
}

// 0x4C3F00 wmMatchWorldPosToArea
int wmMatchWorldPosToArea(int x, int y, City* areaIdxPtr)
{
    assert(wmAreaInfoList != nullptr);
    assert(areaIdxPtr != nullptr);

    int v3 = y + WM_VIEW_Y;
    int v4 = x + WM_VIEW_X;

    CityInfo* carCity = cityIsValid(CITY_CAR_OUT_OF_GAS)
        ? &(wmAreaInfoList[CITY_CAR_OUT_OF_GAS])
        : nullptr;
    if (carCity != nullptr && carCity->state != CITY_STATE_UNKNOWN) {
        int sphereWidth;
        int sphereHeight;
        wmCitySizeDimensions(carCity->size, &sphereWidth, &sphereHeight);
        if (v4 >= carCity->x && v3 >= carCity->y && v4 <= carCity->x + sphereWidth && v3 <= carCity->y + sphereHeight) {
            *areaIdxPtr = CITY_CAR_OUT_OF_GAS;
            return 0;
        }
    }

    City index;
    for (index = CITY_FIRST; index < wmMaxAreaNum; index++) {
        if (index == CITY_CAR_OUT_OF_GAS) {
            continue;
        }

        CityInfo* city = &(wmAreaInfoList[index]);
        if (city->state != CITY_STATE_UNKNOWN) {
            if (v4 >= city->x && v3 >= city->y) {
                int sphereWidth;
                int sphereHeight;
                wmCitySizeDimensions(city->size, &sphereWidth, &sphereHeight);
                if (v4 <= city->x + sphereWidth && v3 <= city->y + sphereHeight) {
                    break;
                }
            }
        }
    }

    if (index == wmMaxAreaNum) {
        *areaIdxPtr = CITY_INVALID;
    } else {
        *areaIdxPtr = index;
    }

    return 0;
}

int wmAreaCount()
{
    return wmMaxAreaNum;
}

// 0x4C3FA8 wmInterfaceDrawCircleOverlay

// Helper function that dims specified rectangle in given buffer. It's used to
// slightly darken subtile which is known, but not visited.
//
// 0x4C40A8 wmInterfaceDrawSubTileRectFogged

// 0x4C40E4 wmInterfaceDrawSubTileList

// 0x4C41EC wmDrawCursorStopped

// 0x4C4490 wmCursorIsVisible

void wmResetTerrainInfo()
{
    wmTerrainInfoIsVisible = false;
}

// NOTE: Inlined.
//
// 0x4C44D8 wmGetAreaName
int wmGetAreaName(CityInfo* city, char* name)
{
    MessageListItem messageListItem;

    getmsg(&gMapMessageList, &messageListItem, city->areaId + 1500);
    strncpy(name, messageListItem.text, 40);

    return 0;
}

// Copy city short name.
//
// 0x4C450C wmGetAreaIdxName
int wmGetAreaIdxName(City areaIdx, char* name)
{
    MessageListItem messageListItem;

    getmsg(&gMapMessageList, &messageListItem, 1500 + areaIdx);
    strncpy(name, messageListItem.text, 40);

    return 0;
}

// Returns true if world area is known.
//
// 0x4C453C wmAreaIsKnown
bool wmAreaIsKnown(City areaIdx)
{
    if (!cityIsValid(areaIdx)) {
        return false;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    if (city->visitedState == VisitedState::Known
        || city->visitedState == VisitedState::Visited
        || city->visitedState == VisitedState::KnownFo1) {
        if (city->state == CITY_STATE_KNOWN) {
            return true;
        }
    }

    return false;
}

// 0x4C457C wmAreaVisitedState
VisitedState wmAreaVisitedState(City areaIdx)
{
    if (!cityIsValid(areaIdx)) {
        return VisitedState::Unknown;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    if ((city->visitedState == VisitedState::Known
            || city->visitedState == VisitedState::Visited
            || city->visitedState == VisitedState::KnownFo1)
        && city->state == CITY_STATE_KNOWN) {
        return city->visitedState;
    }

    return VisitedState::Unknown;
}

// 0x4C45BC wmMapIsKnown
bool wmMapIsKnown(Map mapIdx)
{
    City areaIdx;
    if (wmMatchAreaFromMap(mapIdx, &areaIdx) != 0) {
        return false;
    }

    int entranceIdx;
    if (wmMatchEntranceFromMap(areaIdx, mapIdx, &entranceIdx) != 0) {
        return false;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    EntranceInfo* entrance = &(city->entrances[entranceIdx]);

    if (entrance->state != 1) {
        return false;
    }

    return true;
}

// 0x4C4624 wmAreaMarkVisited
int wmAreaMarkVisited(City areaIdx)
{
    return wmAreaMarkVisitedState(areaIdx, VisitedState::Visited);
}

// 0x4C4634 wmAreaMarkVisitedState
bool wmAreaMarkVisitedState(City areaIdx, VisitedState state)
{
    if (!cityIsValid(areaIdx)) {
        return false;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    VisitedState oldVisitedState = city->visitedState;
    bool noRadius = state == VisitedState::KnownFo1;
    if (noRadius) {
        state = VisitedState::Known;
    }

    int x;
    int y;
    wmAreaGetMarkWorldPos(city, &x, &y);

    SubtileInfo* subtile;
    if (wmFindCurSubTileFromPos(x, y, &subtile) == -1) {
        return false;
    }

    SubtileState oldSubtileState = subtile->state;

    if (city->state == CITY_STATE_KNOWN && state != VisitedState::Unknown) {
        if (state == VisitedState::Visited) {
            wmMarkSubTileRadiusVisited(x, y);
        } else if (!noRadius) {
            wmSubTileMarkRadiusKnown(x, y, 1);
        }
    }

    city->visitedState = state;

    if (state == VisitedState::Known) {
        subtile->state = oldSubtileState == SUBTILE_STATE_UNKNOWN
            ? SUBTILE_STATE_KNOWN
            : oldSubtileState;
    } else if (state == VisitedState::Visited && oldVisitedState == VisitedState::Unknown) {
        city->visitedState = VisitedState::Known;
    }

    return true;
}

// 0x4C46CC wmAreaSetVisibleState
bool wmAreaSetVisibleState(City areaIdx, CityState state, bool force)
{
    if (!cityIsValid(areaIdx)) {
        return false;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    if (city->lockState != LOCK_STATE_LOCKED || force) {
        city->state = state;
        return true;
    }

    return false;
}

// 0x4C4710 wmAreaSetWorldPos
int wmAreaSetWorldPos(City areaIdx, int x, int y)
{
    if (!cityIsValid(areaIdx)) {
        return -1;
    }

    if (x < 0 || x >= WM_TILE_WIDTH * wmNumHorizontalTiles) {
        return -1;
    }

    if (y < 0 || y >= WM_TILE_HEIGHT * (wmMaxTileNum / wmNumHorizontalTiles)) {
        return -1;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    city->x = x;
    city->y = y;

    return 0;
}

// Returns current town x/y.
//
// 0x4C47A4 wmGetPartyWorldPos
int wmGetPartyWorldPos(int* xPtr, int* yPtr)
{
    if (xPtr != nullptr) {
        *xPtr = wmGenData.worldPosX;
    }

    if (yPtr != nullptr) {
        *yPtr = wmGenData.worldPosY;
    }

    return 0;
}

// Returns current town.
//
// 0x4C47C0 wmGetPartyCurArea
int wmGetPartyCurArea(City* areaIdxPtr)
{
    if (areaIdxPtr != nullptr) {
        *areaIdxPtr = wmGenData.currentAreaId;
        return 0;
    }

    return -1;
}

bool wmStartWorldPosIsConfigured()
{
    int x;
    int y;
    return wmGetStartWorldMapConfigValue("worldmap_x", &x)
        || wmGetStartWorldMapConfigValue("worldmap_y", &y);
}

// 0x4C47D8 wmMarkAllSubTiles
static void wmMarkAllSubTiles(SubtileState state)
{
    for (int tileIndex = 0; tileIndex < wmMaxTileNum; tileIndex++) {
        TileInfo* tile = &(wmTileInfoList[tileIndex]);
        for (int column = 0; column < SUBTILE_GRID_HEIGHT; column++) {
            for (int row = 0; row < SUBTILE_GRID_WIDTH; row++) {
                SubtileInfo* subtile = &(tile->subtiles[column][row]);
                subtile->state = state;
            }
        }
    }
}

// 0x4C4850 wmTownMap

// 0x4C485C wmTownMapFunc

// 0x4C4A6C wmTownMapInit

// 0x4C4BD0 wmTownMapRefresh

// 0x4C4D00 wmTownMapExit

// 0x4C4DA4 wmCarUseGas
int wmCarUseGas(int amount)
{
    if (gameGetGlobalVar(GVAR_NEW_RENO_SUPER_CAR) != 0) {
        amount -= amount * 90 / 100;
    }

    if (gameGetGlobalVar(GVAR_NEW_RENO_CAR_UPGRADE) != 0) {
        amount -= amount * 10 / 100;
    }

    if (gameGetGlobalVar(GVAR_CAR_UPGRADE_FUEL_CELL_REGULATOR) != 0) {
        amount /= 2;
    }

    wmGenData.carFuel -= amount;

    if (wmGenData.carFuel < 0) {
        wmGenData.carFuel = 0;
    }

    return 0;
}

// Returns amount of fuel that does not fit into tank.
//
// 0x4C4E34 wmCarFillGas
int wmCarFillGas(int amount)
{
    if ((amount + wmGenData.carFuel) <= CAR_FUEL_MAX) {
        wmGenData.carFuel += amount;
        return 0;
    }

    int remaining = CAR_FUEL_MAX - wmGenData.carFuel;

    wmGenData.carFuel = CAR_FUEL_MAX;

    return remaining;
}

// 0x4C4E74 wmCarGasAmount
int wmCarGasAmount()
{
    return wmGenData.carFuel;
}

bool wmLockCarInterfaceArt(InterfaceFrameId artIndex, Art** artPtr, CacheEntry** handlePtr)
{
    if (artIndex < InterfaceFrameId::First || artIndex > InterfaceFrameId::Last) {
        return false;
    }

    CacheEntry* handle = INVALID_CACHE_ENTRY;
    Art* art = artLock(artIndex, &handle);
    if (art == nullptr) {
        return false;
    }

    int width = artGetWidth(art);
    int height = artGetHeight(art);
    if (width <= 0 || height <= 0 || worldmapLayout.carX() + width > worldmapLayout.width() || worldmapLayout.carY() + height > worldmapLayout.height()) {
        artUnlock(handle);
        return false;
    }

    *artPtr = art;
    *handlePtr = handle;

    return true;
}

void wmSetCarInterfaceArt(InterfaceFrameId artIndex)
{
    Art* art = nullptr;
    CacheEntry* handle = INVALID_CACHE_ENTRY;
    if (!wmLockCarInterfaceArt(artIndex, &art, &handle)) {
        artIndex = kDefaultCarInterfaceArtFrmId;

        if (!wmLockCarInterfaceArt(artIndex, &art, &handle)) {
            return;
        }
    }

    carInterfaceArtFrmId = artIndex;

    if (wmGenData.carImageFrm == nullptr) {
        artUnlock(handle);
        return;
    }

    artUnlock(wmGenData.carImageFrmHandle);
    wmGenData.carImageFrmHandle = handle;
    wmGenData.carImageFrm = art;
    wmGenData.carImageFrmWidth = artGetWidth(wmGenData.carImageFrm);
    wmGenData.carImageFrmHeight = artGetHeight(wmGenData.carImageFrm);

    int frameCount = artGetFrameCount(wmGenData.carImageFrm);
    if (frameCount <= 0 || wmGenData.carImageCurrentFrameIndex >= frameCount) {
        wmGenData.carImageCurrentFrameIndex = 0;
    }

    wmRefreshInterfaceOverlay(true);
}

// 0x4C4E7C wmCarIsOutOfGas
bool wmCarIsOutOfGas()
{
    return wmGenData.carFuel <= 0;
}

// 0x4C4E8C wmCarCurrentArea
int wmCarCurrentArea()
{
    return wmGenData.currentCarAreaId;
}

// 0x4C4E94 wmCarGiveToParty
int wmCarGiveToParty()
{
    MessageListItem messageListItem;
    memcpy(&messageListItem, &worldmapMessageListItem, sizeof(MessageListItem));

    if (wmGenData.carFuel <= 0) {
        // The car is out of power.
        char* msg = getmsg(&wmMsgFile, &messageListItem, 1502);
        presenter()->consoleMessage(msg);
        return -1;
    }

    wmGenData.isInCar = true;

    MapTransition transition;
    memset(&transition, 0, sizeof(transition));

    transition.map = MAP_TRANSITION;
    mapSetTransition(&transition);

    CityInfo* city = &(wmAreaInfoList[CITY_CAR_OUT_OF_GAS]);
    city->state = CITY_STATE_UNKNOWN;
    city->visitedState = VisitedState::Unknown;

    return 0;
}

// 0x4C4F28 wmSfxMaxCount
int wmSfxMaxCount()
{
    Map mapIdx = mapGetCurrentMap();
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);
    return map->ambientSoundEffectsLength;
}

// 0x4C4F5C wmSfxRollNextIdx
int wmSfxRollNextIdx()
{
    Map mapIdx = mapGetCurrentMap();
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);

    int totalChances = 0;
    for (int index = 0; index < map->ambientSoundEffectsLength; index++) {
        MapAmbientSoundEffectInfo* sfx = &(map->ambientSoundEffects[index]);
        totalChances += sfx->chance;
    }

    int chance = randomBetween(0, totalChances);
    for (int index = 0; index < map->ambientSoundEffectsLength; index++) {
        MapAmbientSoundEffectInfo* sfx = &(map->ambientSoundEffects[index]);
        if (chance >= sfx->chance) {
            chance -= sfx->chance;
            continue;
        }

        return index;
    }

    return -1;
}

// 0x4C5004 wmSfxIdxName
int wmSfxIdxName(int sfxIdx, char** namePtr)
{
    if (namePtr == nullptr) {
        return -1;
    }

    *namePtr = nullptr;

    Map mapIdx = mapGetCurrentMap();
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);
    if (sfxIdx < 0 || sfxIdx >= map->ambientSoundEffectsLength) {
        return -1;
    }

    MapAmbientSoundEffectInfo* ambientSoundEffectInfo = &(map->ambientSoundEffects[sfxIdx]);
    *namePtr = ambientSoundEffectInfo->name;

    // Remap bird sounds for night.
    int remapped = 0;
    if (strcmp(ambientSoundEffectInfo->name, "brdchir1") == 0) {
        remapped = 1;
    } else if (strcmp(ambientSoundEffectInfo->name, "brdchirp") == 0) {
        remapped = 2;
    }

    if (remapped != 0) {
        Daytime dayPart;

        int gameTimeHour = gameTimeGetHour();
        if (gameTimeHour <= 600 || gameTimeHour >= 1800) {
            dayPart = DAY_PART_NIGHT;
        } else if (gameTimeHour >= 1200) {
            dayPart = DAY_PART_AFTERNOON;
        } else {
            dayPart = DAY_PART_MORNING;
        }

        if (dayPart == DAY_PART_NIGHT) {
            *namePtr = wmRemapSfxList[remapped - 1];
        }
    }

    return 0;
}

// 0x4C50F4 wmRefreshInterfaceOverlay

// 0x4C5244 wmInterfaceRefreshCarFuel

// 0x4C52B0 wmRefreshTabs

// Creates array of cities available as quick destinations.
//
// 0x4C55D4 wmMakeTabsLabelList

// 0x4C56C8 wmTabsCompareNames

// NOTE: Inlined.
//
// 0x4C5710 wmFreeTabsLabelList

// 0x4C5734 wmRefreshInterfaceDial

// NOTE: Inlined.
//
// 0x4C57BC wmInterfaceDialSyncTime

void wmRunLocalMapEnterHook(Map* mapIdxPtr)
{
    Map originalMap = *mapIdxPtr;
    scriptHooks_Encounter(EncounterHookEventType::LocalMapEnter, mapIdxPtr, false, -1, -1);
    if (*mapIdxPtr != originalMap) {
        mapSetEnteringLocation(ELEVATION_INVALID, -1, ROTATION_INVALID);
    }
}

// 0x4C5804 wmAreaFindFirstValidMap
int wmAreaFindFirstValidMap(Map* mapIdxPtr, MapElevation* elevationPtr, int* tilePtr, Rotation* rotationPtr)
{
    *mapIdxPtr = MAP_INVALID;
    *elevationPtr = ELEVATION_INVALID;
    *tilePtr = -1;
    *rotationPtr = ROTATION_INVALID;

    if (wmGenData.currentAreaId == CITY_INVALID) {
        return -1;
    }

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);
    if (city->entrancesLength == 0) {
        return -1;
    }

    EntranceInfo* entrance = nullptr;
    for (int index = 0; index < city->entrancesLength; index++) {
        if (city->entrances[index].state != 0) {
            entrance = &(city->entrances[index]);
            break;
        }
    }

    if (entrance == nullptr) {
        entrance = &(city->entrances[0]);
        entrance->state = 1;
    }

    *mapIdxPtr = entrance->map;

    // CE: An entrance without a tile enters at the map's own start, as the
    // original did (it only took the map here). Golgotha and the whale
    // encounter in city.txt have elevation 0 with tile -1, and the map
    // failed to load with it (an empty map).
    if (entrance->tile != -1) {
        *elevationPtr = entrance->elevation;
        *tilePtr = entrance->tile;
        *rotationPtr = entrance->rotation;
    }

    return 0;
}

// ►► THE CLIENT MAY NAME AN ENTRANCE; ONLY THE SERVER SAYS WHERE IT LEADS.
//
// The town map is the district picker every city has and co-op did not: with streaming
// on, the viewer used to send an unconditional "enter" and the server took
// wmAreaFindFirstValidMap, so you always arrived at a city's FIRST map and could never
// choose a district or a named entrance anywhere in the game.
//
// The screen belongs to the client (it is city art plus buttons, and the server has no
// art), so the viewer renders vanilla's own town map and sends back an ENTRANCE INDEX.
// The destination is resolved HERE, against the server's own table — exactly the
// elevator rule, and for the same reason: a map index arriving off the wire would be a
// teleport-anywhere primitive. An out-of-range index, or an entrance this world has not
// discovered yet, is refused rather than clamped.
int wmAreaResolveEntrance(int entranceIndex, Map* mapIdxPtr)
{
    *mapIdxPtr = MAP_INVALID;

    if (wmGenData.currentAreaId == CITY_INVALID) {
        return -1;
    }

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);
    if (entranceIndex < 0 || entranceIndex >= city->entrancesLength) {
        return -1;
    }

    EntranceInfo* entrance = &(city->entrances[entranceIndex]);
    if (entrance->state == 0) {
        return -1;
    }

    // Where in the map you appear is part of the entrance, not of the map — this is
    // what makes "the north gate" different from "the docks".
    // An entrance without a tile enters at the map's own start.
    if (entrance->tile != -1) {
        mapSetEnteringLocation(entrance->elevation, entrance->tile, entrance->rotation);
    }

    *mapIdxPtr = entrance->map;
    return 0;
}

// 0x4C58C0 wmMapMusicStart
int wmMapMusicStart()
{
    do {
        Map mapIdx = mapGetCurrentMap();
        if (!mapIsValid(mapIdx)) {
            break;
        }

        MapInfo* map = &(wmMapInfoList[mapIdx]);
        if (strlen(map->music) == 0) {
            break;
        }

        // Through the presenter, not the audio API directly: this is a SIM-side
        // decision ("entering map N means track X") with a presentation effect, so
        // the dedicated server can put it on the wire instead of swallowing it in
        // a stub. The client presenter still calls the identical legacy function.
        if (presenter()->musicPlayLevel(map->music, 12) == -1) {
            break;
        }

        return 0;
    } while (0);

    debugPrint("\nWorldMap Error: Couldn't start map Music!");

    return -1;
}

// 0x4C5928 wmSetMapMusic
int wmSetMapMusic(Map mapIdx, const char* name)
{
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    if (name == nullptr) {
        return -1;
    }

    debugPrint("\nwmSetMapMusic: %d, %s", mapIdx, name);

    MapInfo* map = &(wmMapInfoList[mapIdx]);

    strncpy(map->music, name, 40);
    map->music[39] = '\0';

    if (mapGetCurrentMap() == mapIdx) {
        presenter()->musicStop();
        wmMapMusicStart();
    }

    return 0;
}

// Park the car at whatever worldmap AREA owns `mapIdx`, and leave it where it is
// when no area owns that map.
//
// ►►►► THIS IS THE FIX FOR THE VANILLA "CAR DISAPPEARED" BUG, and it is the whole
// bug. wmMatchAreaContainingMapIdx below writes 0 into its out-param BEFORE it
// searches, and returns -1 without clearing it on a miss. Every car-parking caller
// (random encounter, Horrigan cutscene, forced encounter, entering the wilderness)
// ignored that -1 and wrote the result straight into currentCarAreaId. Random
// encounter tiles and cutscene maps are in NO area's entrance list — so a miss
// silently reassigned the car to area 0, which is CITY_ARROYO.
//
// Consequence, and it matches the owner's live report exactly: have one random
// encounter while driving, and the game believes the Highwayman is parked in Arroyo.
// No other town's script then places the car OR its trunk (they key on
// car_current_town / METARULE_CAR_CURRENT_TOWN), so the car is simply gone
// everywhere you go, permanently. The trunk is a party member, so the next save+load
// also DELETES it from the roster with its contents (party_member.cc partyMembersLoad).
//
// Deliberate divergence from vanilla, and an unambiguous one: writing a failed
// lookup's default into persistent state is a defect, not a design. Leaving the car
// parked where it already was is what every caller here actually means.
void wmCarParkAtMapArea(Map mapIdx)
{
    City areaIdx;
    if (wmTryMatchAreaContainingMapIdx(mapIdx, &areaIdx)) {
        wmGenData.currentCarAreaId = areaIdx;
    }
}

// SFALL (CarPlacedTileFix, on by default there): clear GVAR_CAR_PLACED_TILE when the
// worldmap opens. The car-placement SCRIPTS use that gvar to remember the tile they
// last put the car on; left stale from the map you just left, they decline to place it
// on the next one — "the car is lost when entering a location via the Town/World button
// and then leaving on foot". sfall hooks wmInterfaceInit for this; we do it at both
// worldmap entries (the server driver, and wmWorldMapFunc for solo) because on a
// dedicated server the UI is on a different machine from the gvars.
//
// A SECOND, INDEPENDENT car-loss bug from the wmCarParkAtMapArea one above: that fix
// stops the ENGINE mis-parking the car, this one stops the SCRIPTS refusing to place
// it. Both are needed, and vanilla + upstream fallout2-ce carry neither (the gvar is
// declared in game_vars.h and never touched by our engine).
void wmCarClearPlacedTile()
{
    // Authoritative sim only. A viewer's gvars are a stale mirror it never owns, and
    // writing there just invites a divergence the next rebaseline has to undo.
    if (clientViewerActive()) {
        return;
    }
    gameSetGlobalVar(GVAR_CAR_PLACED_TILE, -1);
}

static Object* wmCarOnCurrentMap()
{
    for (int elevation = 0; elevation < ELEVATION_COUNT; elevation++) {
        for (Object* obj = objectFindFirstAtElevation(static_cast<MapElevation>(elevation)); obj != nullptr; obj = objectFindNextAtElevation()) {
            if (ProtoId(obj) == SceneryProtoTypeId::Car) {
                return obj;
            }
        }
    }
    return nullptr;
}

// sfall clears the tile on EVERY trip, and in a town with several districts that moves a
// parked car: Create_Car places it wherever the tile is unset, so after a walk from
// Virgin Street to Commercial Row it stood in Commercial Row (GitHub issue 52). Vanilla
// keeps the tile, and the car stays on the one map whose spot it is.
//
// What sfall's fix is really for is a car left on a map that is not kept (a random
// encounter, a stop in the wasteland): its tile then points at nothing, and no later map
// places the car. So: clear it when the party drives off, or when the car is on such a map.
void wmCarReleasePlacedTile()
{
    if (clientViewerActive()) {
        return;
    }
    if (wmGenData.isInCar || (!wmMapIsSaveable() && wmCarOnCurrentMap() != nullptr)) {
        wmCarClearPlacedTile();
    }
}

// A trip that lands nowhere returns the party to the map it left WITHOUT re-entering
// it, so no town script's Create_Car re-pins the gvar that the car's use_p_proc and
// wmCarClearPlacedTile both cleared. The car's own map_enter_p_proc (zsdrvcar)
// destroys the car whenever the gvar is not its tile, and on a LOAD it still runs
// while the town script's placement is skipped: a save made after a cancelled trip
// loaded without the car (bugs/030). Vanilla's worldmap has no cancel, so no script
// ever had to cover this.
void wmCarRepinPlacedTile()
{
    if (clientViewerActive()) {
        return;
    }

    if (Object* car = wmCarOnCurrentMap()) {
        gameSetGlobalVar(GVAR_CAR_PLACED_TILE, car->tile);
    }
}

// 0x4C59A4 wmMatchAreaContainingMapIdx
int wmMatchAreaContainingMapIdx(Map mapIdx, City* areaIdxPtr)
{
    *areaIdxPtr = CITY_FIRST;

    for (City areaIdx = CITY_FIRST; areaIdx < wmMaxAreaNum; areaIdx++) {
        CityInfo* cityInfo = &(wmAreaInfoList[areaIdx]);
        for (int entranceIdx = 0; entranceIdx < cityInfo->entrancesLength; entranceIdx++) {
            EntranceInfo* entranceInfo = &(cityInfo->entrances[entranceIdx]);
            if (entranceInfo->map == mapIdx) {
                *areaIdxPtr = areaIdx;
                return 0;
            }
        }
    }

    return -1;
}

// 0x4C5A1C wmTeleportToArea
int wmTeleportToArea(City areaIdx)
{
    if (!cityIsValid(areaIdx)) {
        return -1;
    }

    if (wmGenData.currentAreaId != areaIdx) {
        CityInfo* city = &(wmAreaInfoList[areaIdx]);
        wmAreaGetMarkWorldPos(city, &wmGenData.worldPosX, &wmGenData.worldPosY);
    }

    wmGenData.currentAreaId = areaIdx;
    wmGenData.walkDestinationX = 0;
    wmGenData.walkDestinationY = 0;
    wmGenData.isWalking = false;

    return 0;
}

void wmSetPartyWorldPos(int x, int y)
{
    wmGenData.worldPosX = x;
    wmGenData.worldPosY = y;
}

void wmSetPartyCurArea(City areaIdx)
{
    wmGenData.currentAreaId = cityIsValid(areaIdx) ? areaIdx : CITY_INVALID;
}

void wmClearPartyWalking()
{
    wmGenData.walkDestinationX = 0;
    wmGenData.walkDestinationY = 0;
    wmGenData.isWalking = false;
}

void wmCarSetCurrentArea(City area)
{
    wmGenData.currentCarAreaId = area;
}

void wmForceEncounter(Map map, EncounterFlag flags)
{
    if ((wmForceEncounterFlags & ENCOUNTER_FLAG_LOCK2) != ENCOUNTER_FLAG_NONE) {
        return;
    }

    wmForceEncounterMapId = map;
    wmForceEncounterFlags = flags;

    // I don't quite understand the reason why locking needs one more flag.
    if ((wmForceEncounterFlags & ENCOUNTER_FLAG_LOCK) != ENCOUNTER_FLAG_NONE) {
        wmForceEncounterFlags |= ENCOUNTER_FLAG_LOCK2;
    } else {
        wmForceEncounterFlags &= ~ENCOUNTER_FLAG_LOCK2;
    }
}

} // namespace fallout
