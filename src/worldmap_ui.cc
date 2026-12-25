#include "worldmap_ui.h"

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "animation.h"
#include "art.h"
#include "automap.h"
#include "client_net.h"
#include "client_say.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "critter.h"
#include "cycle.h"
#include "db.h"
#include "dbox.h"
#include "debug.h"
#include "display_monitor.h"
#include "draw.h"
#include "game.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "game_sound.h"
#include "input.h"
#include "interface.h"
#include "item.h"
#include "kb.h"
#include "map.h" // mapGetCurrentMap/mapGetName/gElevation — naming the map the ESC prompt returns to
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
#include "settings.h"
#include "sfall_config.h"
#include "sfall_global_scripts.h"
#include "skill.h"
#include "stat.h"
#include "string_parsers.h"
#include "svga.h"
#include "text_font.h"
#include "tile.h"
#include "window_manager.h"
#include "worldmap.h"
#include "worldmap_defs.h"

namespace fallout {

// 0x51DE14
static int wmBkWin = -1;

// 0x51DE24
static unsigned char* wmBkWinBuf = nullptr;

// 0x51DE38
static int wmInterfaceWasInitialized = 0;

bool gPendingWorldmapEnter = false;
bool gWorldmapStreaming = false;
bool gWorldmapStateDirty = false;

// 0x51DE84 wmRndCursorFrmIds
static constexpr InterfaceFrmId wmRndCursorFrmIds[WORLD_MAP_ENCOUNTER_FRM_COUNT] = {
    InterfaceFrameId::WorldMapFightIcon1,
    InterfaceFrameId::WorldMapFightIcon2,
    InterfaceFrameId::WorldMapRandomEncounterCursor2Bright,
    InterfaceFrameId::WorldMapRandomEncounterCursor2Dark,
};

// 0x51DE94
static int* wmLabelList = nullptr;

// 0x51DE98
static int wmLabelCount = 0;

// 0x51DE9C
static int wmTownMapCurArea = -1;

// Buttons for city entrances.
//
// 0x672DD8
static int wmTownMapButtonId[ENTRANCE_LIST_CAPACITY];

// 0x672FD8
static int wmTownMapSubButtonIds[WorldmapLayout::maxVisibleSlots];

// Separate mouse-button events from keyboard shortcuts (Ctrl-F1 through Ctrl-F7).
static constexpr int townListButtonEvent = 2000;

// CE: Offscreen buffer for safe city overlay rendering
static unsigned char* wmOverlayOffscreenBuf = nullptr;
#define WM_OVERLAY_BUFFER_SIZE (200)

static FrmImage _backgroundFrmImage;

static FrmImage _townFrmImage;

static bool wmFaded = false;

static int wmWorldMapFunc(int a1);
static void wmCheckGameEvents();
static bool wmPartyWellInView();

// A co-op player scrolled the world map by hand during this trip: leave it there. Back to
// false when the next trip starts and on the Home key.
static bool wmViewScrolledByHand = false;
static bool wmWasWalking = false;
static void wmInterfaceScrollTabsStart(int delta);
static void wmInterfaceScrollTabsStop();
static void wmInterfaceScrollTabsUpdate();
static int wmInterfaceInit();
static int wmInterfaceExit();
static int wmInterfaceScroll(int dx, int dy, bool* successPtr);
static void wmMouseBkProc();
static int wmTileGrabArt(int tileIdx);
int wmInterfaceRefresh();
static bool wmSelectLayout();
static int wmQuickDestinationRow(int keyCode);
static int wmTabsScrollLimit();
static int wmInterfaceDrawCircleOverlaySafe(CityInfo* city, CitySizeDescription* citySizeDescription, unsigned char* dest, int x, int y);
static void wmInterfaceDrawTerrainInfo();
static const char* wmGetHotspotText();
static void wmInterfaceDrawSubTileRectFogged(unsigned char* dest, int width, int height, int pitch);
static int wmInterfaceDrawSubTileList(TileInfo* tileInfo, int column, int row, int x, int y, int a6);
static int wmDrawCursorStopped();
static int wmTownMapFunc(Map* mapIdxPtr, int* entranceIdxPtr = nullptr);
static bool wmViewerEnterCurrentArea();
static int wmTownMapInit();
static int wmTownMapRefresh();
static int wmTownMapExit();
int wmRefreshInterfaceOverlay(bool shouldRefreshWindow);
static void wmInterfaceRefreshCarFuel();
static int wmRefreshTabs();
static int wmMakeTabsLabelList(int** quickDestinationsPtr, int* quickDestinationsLengthPtr);
static int wmTabsCompareNames(const void* a1, const void* a2);
static int wmFreeTabsLabelList(int** quickDestinationsListPtr, int* quickDestinationsLengthPtr);
static void wmRefreshInterfaceDial(bool shouldRefreshWindow);

// ►►►► ESC ON THE STREAMED WORLDMAP ASKS BEFORE IT ACTS.
// Vanilla's wmWorldMapFunc has no KEY_ESCAPE branch at all — its worldmap has exactly
// one exit, enter a location — so nothing here is being changed for local play, and
// there is no vanilla behaviour a prompt could get in the way of.
//
// What our ESC does is send an INTENT that makes the authority cancel the whole travel
// session and put the party back into the map they walked out of, rewinding the world
// position with it (server_worldmap.cc, WM_INTENT_ESCAPE). That is a state change made
// on everyone's behalf — in co-op this is not "my screen", it is the screen the entire
// server is parked on — and it is not what a player pressing the universal get-me-out-of
// -this-screen key expects. Naming the destination map is the whole point of the prompt:
// it is the only thing that says ESC means "go back where we came from", not "leave the
// worldmap from here".
//
// Returns true if the player confirmed. Callers gate on gWorldmapStreaming, so local
// play never reaches this.
static bool wmConfirmReturnToMap()
{
    // The same map name the automap titles itself with (automap.cc). map.msg carries a
    // real description for EVERY map index, random-encounter terrain included
    // ("Desert"), so this reads sensibly whether the party walked out of Vault City or
    // out of a spore plant ambush. nullptr only for an out-of-range index.
    char prompt[128];
    const char* mapName = mapGetName(mapGetCurrentMap(), gElevation);
    if (mapName != nullptr && mapName[0] != '\0') {
        snprintf(prompt, sizeof(prompt), "Return to %s?", mapName);
    } else {
        snprintf(prompt, sizeof(prompt), "Leave the world map?");
    }

    int rc = showDialogBox(prompt, nullptr, 0, 169, 117,
        COLOR_AMBER, nullptr, COLOR_AMBER, DialogBoxOptions::YesNoButtons);

    // Repaint what the box covered. It destroys its own window (never a neighbour's),
    // but the worldmap is cheap to redraw and this also picks up any state the wire
    // delivered while the box owned input — showDialogBox's nested loop keeps running
    // tickersExecute, so the connection is still being serviced underneath it.
    wmInterfaceRefresh();

    return rc != 0;
}

// 0x4BFE0C
void wmWorldMap()
{
    wmWorldMapFunc(0);
}

// 0x4BFE10
static int wmWorldMapFunc(int a1)
{
    ScopedGameMode gm(GameMode::kWorldmap);

    // ►► SNAPSHOT BEFORE ANYTHING THAT PUMPS THE WIRE, not after. This used to be read
    // further down, past a fade and wmInterfaceInit — all of which reach
    // tickersExecute, and ScopedGameMode has already put us in kWorldmap, which is
    // exactly the mask the viewer's service ticker gates itself to. So a worldmapEnd
    // decoded during init cleared gWorldmapStreaming BEFORE it was captured, leaving
    // streamingEntered false and the exit test below dead for the whole session — on a
    // screen whose only other way out is the `wmesc` INTENT, which a server with no
    // worldmap session discards. Reading it here cannot race the wire.
    bool streamingEntered = gWorldmapStreaming;

    wmResetTrailMarkers();

    // SFALL CarPlacedTileFix — the solo/host half of the pair (the dedicated server
    // does it in worldmapServerDriver). No-ops for a viewer, which does not own gvars.
    // Before wmInterfaceInit, which unloads the map the car may be standing on.
    wmCarReleasePlacedTile();

    if (wmInterfaceInit() == -1) {
        wmInterfaceExit();
        return -1;
    }

    // Open at the current party position instead of the last scrolled view.
    // Initialization (including its network pumping) has completed at this point.
    wmInterfaceCenterOnParty();
    touch_set_touchscreen_mode(false);

    wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosY, &(wmGenData.currentAreaId));

    unsigned int partyHealTime = 0;
    Map map = MAP_INVALID;
    int rc = 0;
    wmResetTerrainInfo();
    wmLastTravelTick = getTicks();
    wmViewScrolledByHand = false;
    wmWasWalking = false;

    while (true) {
        // Streaming mode: the server ended the worldmap session; exit.
        if (streamingEntered && !gWorldmapStreaming) {
            break;
        }

        int keyCode = inputGetInput();
        if (streamingEntered) {
            if (keyCode == KEY_RETURN) {
                clientSayOpen(); // it takes the keys itself from here (client_say.cc)
                keyCode = -1;
            }
            clientViewerPlayPendingMovie();
        }

        // SFALL: WorldmapLoopHook.
        sfall_gl_scr_process_worldmap();

        unsigned int now = getTicks();

        int mouseX;
        int mouseY;
        mouseGetPositionInWindow(wmBkWin, &mouseX, &mouseY);

        int worldX = wmWorldOffsetX + mouseX - WM_VIEW_X;
        int worldY = wmWorldOffsetY + mouseY - WM_VIEW_Y;

        bool terrainInfoIsVisible = (worldmapTerrainInfo || !wmTownTitleOverrides.empty())
            && !wmGenData.isWalking
            && wmCursorIsVisible()
            && mouseHitTestInWindow(wmBkWin, WM_VIEW_X, WM_VIEW_Y, worldmapLayout.viewWidth() + WM_VIEW_X, worldmapLayout.viewHeight() + WM_VIEW_Y)
            && abs(wmGenData.worldPosX - worldX) < 8
            && abs(wmGenData.worldPosY - worldY) < 6
            && wmGetHotspotText() != nullptr;
        if (terrainInfoIsVisible != wmTerrainInfoIsVisible) {
            wmTerrainInfoIsVisible = terrainInfoIsVisible;
            wmInterfaceRefresh();
        }

        if (keyCode == KEY_CTRL_Q || keyCode == KEY_CTRL_X || keyCode == KEY_F10) {
            showQuitConfirmationDialog();
        }

        // NOTE: Uninline.
        wmCheckGameEvents();

        if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
            break;
        }

        MouseButtonEvent mouseEvent = mouseGetEvent();

        if (gWorldmapStreaming) {
            // The server owns the travel sim; we just render whatever state the
            // wire last delivered. Repaint on EVERY state change, NOT only while
            // walking: the arrival frame is precisely the one where isWalking
            // flips to false, and refreshing only inside an isWalking branch
            // means that final frame is never drawn — the map keeps showing the
            // travelling cross instead of the arrived-at marker until some other
            // event happens to force a repaint.
            if (gWorldmapStateDirty) {
                gWorldmapStateDirty = false;
                // Follow the party while it travels, but only when it is about to
                // leave the view. Centring on every update (what this did until
                // v1.4.2) takes the map out of the player's hands for the whole
                // trip; never following (pull request 74) lets the party walk off
                // the screen. Vanilla scrolls with it at the edge, as this does. A player
                // who scrolled away to look at something else is left alone, though: the
                // party is out of view because they wanted it so (GitHub issue 47).
                if (wmGenData.isWalking != wmWasWalking) {
                    wmWasWalking = wmGenData.isWalking;
                    wmViewScrolledByHand = false;
                }
                if (wmGenData.isWalking && !wmViewScrolledByHand && !wmPartyWellInView()) {
                    wmInterfaceCenterOnParty();
                } else {
                    wmInterfaceRefresh();
                }
            }
        } else if (wmGenData.isWalking && wmTravelTickDue(now)) {
            {
                worldmapTravelStep(worldX, worldY);

                wmInterfaceRefresh();

                if (worldmapTravelRestHeal(now, partyHealTime)) {
                    interfaceRenderHitPoints(false);
                    partyHealTime = now;
                }

                worldmapTravelMarkVisited();

                wmInterfaceRefresh();

                if (worldmapTravelClockTick()) {
                    if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
                        break;
                    }
                }

                if (wmGenData.isWalking) {
                    if (worldmapTravelEncounterCheck()) {
                        if (wmGenData.encounterMapId != MAP_INVALID) {
                            wmFadeOut();
                            mapLoadById(wmGenData.encounterMapId);
                        }
                        break;
                    }
                }
            }
        }

        if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None && (mouseEvent & MouseButtonEvent::LeftButtonRepeat) == MouseButtonEvent::None) {
            if (mouseHitTestInWindow(wmBkWin, WM_VIEW_X, WM_VIEW_Y, worldmapLayout.viewWidth() + WM_VIEW_X, worldmapLayout.viewHeight() + WM_VIEW_Y)) {
                if (!wmGenData.isWalking && !mousePressed && abs(wmGenData.worldPosX - worldX) < 5 && abs(wmGenData.worldPosY - worldY) < 5) {
                    mousePressed = true;
                    wmInterfaceRefresh();
                    renderFpsCounter();
                    scheduler.presentNow();
                }
            } else {
                continue;
            }
        }

        if ((mouseEvent & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None) {
            if (mousePressed) {
                mousePressed = false;
                wmInterfaceRefresh();

                if (abs(wmGenData.worldPosX - worldX) < 5 && abs(wmGenData.worldPosY - worldY) < 5) {
                    if (gWorldmapStreaming) {
                        // The server resolves the destination (a chosen entrance, a
                        // city's first valid map, or map 0 for open wasteland). NOT
                        // gated on currentAreaId != CITY_INVALID: clicking your own position
                        // open wasteland must still drop you into the world, and the
                        // local `map = 0` below is inert here since only the server
                        // may load.
                        wmViewerEnterCurrentArea();
                    } else if (wmGenData.currentAreaId != CITY_INVALID) {
                        CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);
                        if (city->visitedState == VisitedState::Visited && city->mapFid != -1) {
                            if (wmTownMapFunc(&map) == -1) {
                                rc = -1;
                                break;
                            }
                        } else {
                            MapElevation elevation;
                            int tile;
                            Rotation rotation;
                            if (wmAreaFindFirstValidMap(&map, &elevation, &tile, &rotation) == -1) {
                                rc = -1;
                                break;
                            }

                            mapSetEnteringLocation(elevation, tile, rotation);

                            // SFALL/CE: LocalMapEnter runs after this first-entry
                            // state transition, so a hook that redirects to a
                            // different map still leaves the clicked area marked
                            // visited.
                            city->visitedState = VisitedState::Visited;
                        }
                    } else {
                        map = MAP_FIRST;
                    }

                    if (map != MAP_INVALID && !gWorldmapStreaming) {
                        wmRunLocalMapEnterHook(&map);
                        if (wmGenData.isInCar) {
                            wmGenData.isInCar = false;
                            if (wmGenData.currentAreaId == CITY_INVALID) {
                                wmCarParkAtMapArea(map);
                            } else {
                                wmGenData.currentCarAreaId = wmGenData.currentAreaId;
                            }
                        }

                        mapLoadById(map);
                        break;
                    }
                }
            } else {
                if (mouseHitTestInWindow(wmBkWin, WM_VIEW_X, WM_VIEW_Y, worldmapLayout.viewWidth() + WM_VIEW_X, worldmapLayout.viewHeight() + WM_VIEW_Y)) {
                    if (gWorldmapStreaming) {
                        clientViewerWmMove(worldX, worldY);
                    } else {
                        wmPartyInitWalking(worldX, worldY);
                    }
                }

                mousePressed = false;
            }
        }

        // NOTE: Uninline.
        wmInterfaceScrollTabsUpdate();

        if (keyCode == KEY_UPPERCASE_T || keyCode == KEY_LOWERCASE_T) {
            if (!wmGenData.isWalking && wmGenData.currentAreaId != CITY_INVALID) {
                if (gWorldmapStreaming) {
                    wmViewerEnterCurrentArea();
                } else {
                    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);
                    if (city->visitedState == VisitedState::Visited && city->mapFid != -1) {
                        if (wmTownMapFunc(&map) == -1) {
                            rc = -1;
                        }

                        if (map != MAP_INVALID) {
                            wmRunLocalMapEnterHook(&map);
                            if (wmGenData.isInCar) {
                                wmGenData.isInCar = false;
                                wmCarParkAtMapArea(map);
                            }

                            wmFadeOut();
                            mapLoadById(map);
                        }
                    }
                }
            }
        } else if (keyCode == KEY_ESCAPE) {
            if (gWorldmapStreaming && wmConfirmReturnToMap()) {
                // ►► RE-CHECK STREAMING AFTER THE PROMPT. showDialogBox runs a nested
                // input loop that keeps pumping the wire (tickersExecute → the viewer
                // service ticker), so the server can have ended the session while the
                // box was open — a random encounter fired, a pump bail, or the deferred
                // -blob branch in client_net.cc cleared the flag for us. Sending into
                // that gap is mostly harmless, because server_control.cc refuses the
                // verb outright when no session is active; what it must not do is land
                // on the NEXT session, which the answer to a stale prompt would cancel
                // before the player had even seen it.
                if (gWorldmapStreaming) {
                    clientViewerWmEscape();
                }
            }
        } else if (keyCode == KEY_HOME) {
            wmViewScrolledByHand = false;
            wmInterfaceCenterOnParty();
        } else if (keyCode == KEY_ARROW_UP) {
            // NOTE: Uninline.
            wmInterfaceScroll(0, -1, nullptr);
        } else if (keyCode == KEY_ARROW_LEFT) {
            // NOTE: Uninline.
            wmInterfaceScroll(-1, 0, nullptr);
        } else if (keyCode == KEY_ARROW_DOWN) {
            // NOTE: Uninline.
            wmInterfaceScroll(0, 1, nullptr);
        } else if (keyCode == KEY_ARROW_RIGHT) {
            // NOTE: Uninline.
            wmInterfaceScroll(1, 0, nullptr);
        } else if (keyCode == KEY_CTRL_ARROW_UP) {
            wmInterfaceScrollTabsStart(-WM_TOWN_LIST_SLOT_HEIGHT);
        } else if (keyCode == KEY_CTRL_ARROW_DOWN) {
            wmInterfaceScrollTabsStart(WM_TOWN_LIST_SLOT_HEIGHT);
        } else if (wmQuickDestinationRow(keyCode) != -1) {
            int quickDestinationIndex = wmGenData.tabsOffsetY / WM_TOWN_LIST_SLOT_HEIGHT + wmQuickDestinationRow(keyCode);
            if (quickDestinationIndex < wmLabelCount) {
                City areaIdx = static_cast<City>(wmLabelList[quickDestinationIndex]);
                CityInfo* city = &(wmAreaInfoList[areaIdx]);
                if (wmAreaIsKnown(city->areaId)) {
                    if (wmGenData.currentAreaId != areaIdx) {
                        int destX;
                        int destY;
                        wmAreaGetMarkWorldPos(city, &destX, &destY);
if (gWorldmapStreaming) {
                            clientViewerWmMove(destX, destY);
                        } else {
                            wmPartyInitWalking(destX, destY);
                        }
                        mousePressed = 0;
                    }
                }
            }
        }

        if ((mouseEvent & MouseButtonEvent::Wheel) != MouseButtonEvent::None) {
            int wheelX;
            int wheelY;
            mouseGetWheel(&wheelX, &wheelY);

            if (mouseHitTestInWindow(wmBkWin, WM_VIEW_X, WM_VIEW_Y, worldmapLayout.viewWidth() + WM_VIEW_X, worldmapLayout.viewHeight() + WM_VIEW_Y)) {
                wmInterfaceScrollPixel(20, 20, wheelX, -wheelY, nullptr, true);
            } else if (mouseHitTestInWindow(wmBkWin,
                           worldmapLayout.listX(),
                           WM_TOWN_LIST_Y,
                           worldmapLayout.listX() + WM_TOWN_LIST_WIDTH,
                           WM_TOWN_LIST_Y + worldmapLayout.listHeight())) {
                if (wheelY != 0) {
                    wmInterfaceScrollTabsStart(wheelY > 0 ? -WM_TOWN_LIST_SLOT_HEIGHT : WM_TOWN_LIST_SLOT_HEIGHT);
                }
            }
        }

        if (map != MAP_INVALID || rc == -1) {
            break;
        }

        renderFpsCounter();
        scheduler.finishUpdate();
    }

    if (wmInterfaceExit() == -1) {
        paletteSetEntries(_cmap);
        return -1;
    }

    wmFadeIn();

    return rc;
}

// Is the party's marker on the map view, and not within a margin of its edge?
static bool wmPartyWellInView()
{
    const int margin = 40;
    int x = wmGenData.worldPosX - wmWorldOffsetX;
    int y = wmGenData.worldPosY - wmWorldOffsetY;
    return x >= margin && x < worldmapLayout.viewWidth() - margin && y >= margin && y < worldmapLayout.viewHeight() - margin;
}

// 0x4C05C4
int wmInterfaceCenterOnParty()
{
    wmWorldOffsetX = std::clamp(wmGenData.worldPosX - (worldmapLayout.viewWidth() / 2 - WM_VIEW_X), 0, wmGenData.viewportMaxX);
    wmWorldOffsetY = std::clamp(wmGenData.worldPosY - (worldmapLayout.viewHeight() / 2 - WM_VIEW_Y), 0, wmGenData.viewportMaxY);

    wmInterfaceRefresh();

    return 0;
}

// NOTE: Inlined.
//
// 0x4C0624
static void wmCheckGameEvents()
{
    _scriptsCheckGameEvents(nullptr, wmBkWin);
}

// 0x4C219C
static void wmInterfaceScrollTabsStart(int delta)
{
    int tabsScrollMaxOffsetY = wmTabsScrollLimit();

    // SFALL: Fix world map cities list scrolling bug that might leave buttons
    // in the disabled state.
    if (delta >= 0) {
        if (wmGenData.tabsOffsetY < tabsScrollMaxOffsetY) {
            wmGenData.oldTabsOffsetY = std::min(wmGenData.tabsOffsetY + delta, tabsScrollMaxOffsetY);
            wmGenData.tabsScrollingDelta = delta;
        }
    } else {
        if (wmGenData.tabsOffsetY > 0) {
            wmGenData.oldTabsOffsetY = std::max(wmGenData.tabsOffsetY + delta, 0);
            wmGenData.tabsScrollingDelta = delta;
        }
    }

    if (wmGenData.tabsScrollingDelta == 0) {
        return;
    }

    for (int index = 0; index < worldmapLayout.visibleSlots(); index++) {
        buttonDisable(wmTownMapSubButtonIds[index]);
    }

    wmInterfaceScrollTabsUpdate();
}

// 0x4C2270
static void wmInterfaceScrollTabsStop()
{
    wmGenData.tabsScrollingDelta = 0;

    for (int index = 0; index < worldmapLayout.visibleSlots(); index++) {
        buttonEnable(wmTownMapSubButtonIds[index]);
    }
}

// NOTE: Inlined.
//
// 0x4C2290
static void wmInterfaceScrollTabsUpdate()
{
    if (wmGenData.tabsScrollingDelta != 0) {
        wmGenData.tabsOffsetY += wmGenData.tabsScrollingDelta;
        wmRefreshInterfaceOverlay(true);

        if (wmGenData.tabsScrollingDelta >= 0) {
            if (wmGenData.oldTabsOffsetY <= wmGenData.tabsOffsetY) {
                // NOTE: Uninline.
                wmInterfaceScrollTabsStop();
            }
        } else {
            if (wmGenData.oldTabsOffsetY >= wmGenData.tabsOffsetY) {
                // NOTE: Uninline.
                wmInterfaceScrollTabsStop();
            }
        }
    }
}

// 0x4C2324
static int wmInterfaceInit()
{
    wmLastRndTime = getTicks();
    wmEncounterTravelUpdates = 0;

    // SFALL: Fix default worldmap font.
    // CE: This setting affects only city names. In Sfall it's configurable via
    // WorldMapFontPatch and is turned off by default.
    wmGenData.oldFont = fontGetCurrent();
    fontSetCurrent(101);

    wmTransitionSaveMap();

    const char* backgroundSoundFileName = gameSoundGetMusicOverride(
        wmGenData.isInCar ? "worldmap_car_music" : "worldmap_music",
        wmGenData.isInCar ? "20car" : "23world");
    _gsound_background_play_level_music(backgroundSoundFileName, GameSoundReadLimitMode::LimitAfter);

    // CE: Hide entire interface, not just indicator bar, and disable tile
    // engine.
    interfaceBarHide();
    tileDisable();
    isoDisable();
    colorCycleDisable();
    gameMouseSetCursor(MOUSE_CURSOR_ARROW);

    // CE: Clear map window.
    windowFill(gIsoWindow,
        0,
        0,
        windowGetWidth(gIsoWindow),
        windowGetHeight(gIsoWindow),
        COLOR_BLACK);
    windowRefresh(gIsoWindow);

    // CE: Stop all animations.
    animationStop();

    if (!wmSelectLayout()) {
        return -1;
    }

    int worldmapWindowX = (screenGetWidth() - worldmapLayout.width()) / 2;
    int worldmapWindowY = (screenGetHeight() - worldmapLayout.height()) / 2;
    wmBkWin = windowCreate(worldmapWindowX, worldmapWindowY, worldmapLayout.width(), worldmapLayout.height(), COLOR_BLACK, WINDOW_MOVE_ON_TOP);
    if (wmBkWin == -1) {
        return -1;
    }

    wmBkWinBuf = windowGetBuffer(wmBkWin);
    if (wmBkWinBuf == nullptr) {
        return -1;
    }

    // CE: Allocate offscreen buffer for safe city overlay rendering
    wmOverlayOffscreenBuf = (unsigned char*)internal_malloc(WM_OVERLAY_BUFFER_SIZE * WM_OVERLAY_BUFFER_SIZE);
    if (wmOverlayOffscreenBuf == nullptr) {
        return -1;
    }

    blitBuffer2D(_backgroundFrmImage.getBuffer(), Buffer2D(wmBkWinBuf, worldmapLayout.width(), worldmapLayout.height()));

    for (CitySize citySize = CITY_SIZE_FIRST; citySize < CITY_SIZE_COUNT; citySize++) {
        CitySizeDescription* citySizeDescription = &(wmSphereData[citySize]);
        if (!citySizeDescription->frmImage.lock(FrmId(citySizeDescription->fid))) {
            return -1;
        }
    }

    if (!wmGenData.hotspotNormalFrmImage.lock(InterfaceFrameId::TownMapHotspot1)) {
        return -1;
    }

    if (!wmGenData.hotspotPressedFrmImage.lock(InterfaceFrameId::TownMapHotspot2)) {
        return -1;
    }

    if (!wmGenData.destinationMarkerFrmImage.lock(InterfaceFrameId::WorldMapMoveTargetMarker1)) {
        return -1;
    }

    if (!wmGenData.locationMarkerFrmImage.lock(InterfaceFrameId::WorldMapLocationMarker)) {
        return -1;
    }

    for (int index = 0; index < WORLD_MAP_ENCOUNTER_FRM_COUNT; index++) {
        if (!wmGenData.encounterCursorFrmImages[index].lock(wmRndCursorFrmIds[index])) {
            return -1;
        }
    }

    for (int index = 0; index < wmMaxTileNum; index++) {
        wmTileInfoList[index].handle = INVALID_CACHE_ENTRY;
    }

    if (!wmGenData.tabsBackgroundFrmImage.lock(InterfaceFrameId::WorldMapTownTabsUnderlay)) {
        return -1;
    }

    if (!wmGenData.tabsBorderFrmImage.lock(InterfaceFrameId::WorldMapTownTabsEdgingOverlay)) {
        return -1;
    }

    wmGenData.dialFrm = artLock(InterfaceFrameId::WorldMapNightDayDial, &(wmGenData.dialFrmHandle));
    if (wmGenData.dialFrm == nullptr) {
        return -1;
    }

    wmGenData.dialFrmWidth = artGetWidth(wmGenData.dialFrm);
    wmGenData.dialFrmHeight = artGetHeight(wmGenData.dialFrm);

    if (!wmGenData.carOverlayFrmImage.lock(InterfaceFrameId::WorldMapOverlayScreen)) {
        return -1;
    }

    if (!wmGenData.globeOverlayFrmImage.lock(InterfaceFrameId::WorldMapGlobeStampOverlay)) {
        return -1;
    }

    wmGenData.redButtonNormalFrmImage.lock(InterfaceFrameId::LittleRedButtonUp);

    wmGenData.redButtonPressedFrmImage.lock(InterfaceFrameId::LittleRedButtonDown);

    if (!wmGenData.monthsFrmImage.lock(InterfaceFrameId::PipBoyMonthStrings)) {
        return -1;
    }

    if (!wmGenData.numbersFrmImage.lock(InterfaceFrameId::HitPointsNumbers)) {
        return -1;
    }

    // create town/world switch button
    int switchBtn = buttonCreate(wmBkWin,
        worldmapLayout.switchX(),
        worldmapLayout.switchY(),
        wmGenData.redButtonNormalFrmImage.getWidth(),
        wmGenData.redButtonNormalFrmImage.getHeight(),
        -1,
        -1,
        -1,
        KEY_UPPERCASE_T,
        wmGenData.redButtonNormalFrmImage.getData(),
        wmGenData.redButtonPressedFrmImage.getData(),
        nullptr,
        BUTTON_FLAG_TRANSPARENT);

    // SFALL: Add missing button sounds.
    if (switchBtn != -1) {
        buttonSetCallbacks(switchBtn, _gsound_red_butt_press, _gsound_red_butt_release);
    }

    for (int index = 0; index < worldmapLayout.visibleSlots(); index++) {
        wmTownMapSubButtonIds[index] = buttonCreate(wmBkWin,
            worldmapLayout.rightX(508),
            138 + WM_TOWN_LIST_SLOT_HEIGHT * index,
            wmGenData.redButtonNormalFrmImage.getWidth(),
            wmGenData.redButtonNormalFrmImage.getHeight(),
            -1,
            -1,
            -1,
            townListButtonEvent + index,
            wmGenData.redButtonNormalFrmImage.getData(),
            wmGenData.redButtonPressedFrmImage.getData(),
            nullptr,
            BUTTON_FLAG_TRANSPARENT);

        // SFALL: Add missing button sounds.
        if (wmTownMapSubButtonIds[index] != -1) {
            buttonSetCallbacks(wmTownMapSubButtonIds[index], _gsound_red_butt_press, _gsound_red_butt_release);
        }
    }

    constexpr InterfaceFrmId kScrollUpButtonFrmIds[WORLDMAP_ARROW_FRM_COUNT] = {
        InterfaceFrameId::CharacterEditorUpArrowOff,
        InterfaceFrameId::CharacterEditorUpArrowOn,
    };

    for (int index = 0; index < WORLDMAP_ARROW_FRM_COUNT; index++) {
        if (!wmGenData.scrollUpButtonFrmImages[index].lock(kScrollUpButtonFrmIds[index])) {
            return -1;
        }
    }

    constexpr InterfaceFrmId kScrollDownButtonFrmIds[WORLDMAP_ARROW_FRM_COUNT] = {
        InterfaceFrameId::CharacterEditorDownArrowOff,
        InterfaceFrameId::CharacterEditorDownArrowOn,
    };

    for (int index = 0; index < WORLDMAP_ARROW_FRM_COUNT; index++) {
        if (!wmGenData.scrollDownButtonFrmImages[index].lock(kScrollDownButtonFrmIds[index])) {
            return -1;
        }
    }

    // Scroll up button.
    int scrollUpBtn = buttonCreate(wmBkWin,
        worldmapLayout.scrollX(),
        WM_TOWN_LIST_SCROLL_UP_Y,
        wmGenData.scrollUpButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getWidth(),
        wmGenData.scrollUpButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getHeight(),
        -1,
        -1,
        -1,
        KEY_CTRL_ARROW_UP,
        wmGenData.scrollUpButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getData(),
        wmGenData.scrollUpButtonFrmImages[WORLDMAP_ARROW_FRM_PRESSED].getData(),
        nullptr,
        BUTTON_FLAG_TRANSPARENT);

    // SFALL: Add missing button sounds.
    if (scrollUpBtn != -1) {
        buttonSetCallbacks(scrollUpBtn, _gsound_red_butt_press, _gsound_red_butt_release);
    }

    // Scroll down button.
    int scrollDownBtn = buttonCreate(wmBkWin,
        worldmapLayout.scrollX(),
        WM_TOWN_LIST_SCROLL_DOWN_Y,
        wmGenData.scrollDownButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getWidth(),
        wmGenData.scrollDownButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getHeight(),
        -1,
        -1,
        -1,
        KEY_CTRL_ARROW_DOWN,
        wmGenData.scrollDownButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getData(),
        wmGenData.scrollDownButtonFrmImages[WORLDMAP_ARROW_FRM_PRESSED].getData(),
        nullptr,
        BUTTON_FLAG_TRANSPARENT);

    // SFALL: Add missing button sounds.
    if (scrollDownBtn != -1) {
        buttonSetCallbacks(scrollDownBtn, _gsound_red_butt_press, _gsound_red_butt_release);
    }

    if (wmGenData.isInCar) {
        if (!wmLockCarInterfaceArt(carInterfaceArtFrmId, &(wmGenData.carImageFrm), &(wmGenData.carImageFrmHandle))) {
            carInterfaceArtFrmId = kDefaultCarInterfaceArtFrmId;

            if (!wmLockCarInterfaceArt(carInterfaceArtFrmId, &(wmGenData.carImageFrm), &(wmGenData.carImageFrmHandle))) {
                return -1;
            }
        }

        wmGenData.carImageFrmWidth = artGetWidth(wmGenData.carImageFrm);
        wmGenData.carImageFrmHeight = artGetHeight(wmGenData.carImageFrm);
    }

    tickersAdd(wmMouseBkProc);

    if (wmMakeTabsLabelList(&wmLabelList, &wmLabelCount) == -1) {
        return -1;
    }

    wmGenData.tabsOffsetY = std::clamp(wmGenData.tabsOffsetY, 0,
        wmTabsScrollLimit());
    wmGenData.oldTabsOffsetY = wmGenData.tabsOffsetY;
    wmGenData.tabsScrollingDelta = 0;
    wmInterfaceWasInitialized = 1;

    if (wmInterfaceRefresh() == -1) {
        return -1;
    }

    windowRefresh(wmBkWin);
    wmTransitionSuspendScripts();

    return 0;
}

// 0x4C2E44
static int wmInterfaceExit()
{
    int i;
    TileInfo* tile;

    tickersRemove(wmMouseBkProc);

    _backgroundFrmImage.unlock();

    if (wmBkWin != -1) {
        windowDestroy(wmBkWin);
        wmBkWin = -1;
    }

    wmGenData.hotspotNormalFrmImage.unlock();
    wmGenData.hotspotPressedFrmImage.unlock();

    wmGenData.destinationMarkerFrmImage.unlock();
    wmGenData.locationMarkerFrmImage.unlock();

    for (i = 0; i < 4; i++) {
        wmGenData.encounterCursorFrmImages[i].unlock();
    }

    for (CitySize citySize = CITY_SIZE_FIRST; citySize < CITY_SIZE_COUNT; citySize++) {
        CitySizeDescription* citySizeDescription = &(wmSphereData[citySize]);
        citySizeDescription->frmImage.unlock();
    }

    for (i = 0; i < wmMaxTileNum; i++) {
        tile = &(wmTileInfoList[i]);
        if (tile->handle != INVALID_CACHE_ENTRY) {
            artUnlock(tile->handle);
            tile->handle = INVALID_CACHE_ENTRY;
            tile->data = nullptr;

            if (tile->walkMaskData != nullptr) {
                internal_free(tile->walkMaskData);
                tile->walkMaskData = nullptr;
            }
        }
    }

    wmGenData.tabsBackgroundFrmImage.unlock();
    wmGenData.tabsBorderFrmImage.unlock();

    if (wmGenData.dialFrm != nullptr) {
        artUnlock(wmGenData.dialFrmHandle);
        wmGenData.dialFrmHandle = INVALID_CACHE_ENTRY;
        wmGenData.dialFrm = nullptr;
    }

    wmGenData.carOverlayFrmImage.unlock();
    wmGenData.globeOverlayFrmImage.unlock();

    wmGenData.redButtonNormalFrmImage.unlock();
    wmGenData.redButtonPressedFrmImage.unlock();

    for (i = 0; i < 2; i++) {
        wmGenData.scrollUpButtonFrmImages[i].unlock();
        wmGenData.scrollDownButtonFrmImages[i].unlock();
    }

    wmGenData.monthsFrmImage.unlock();
    wmGenData.numbersFrmImage.unlock();

    if (wmGenData.carImageFrm != nullptr) {
        artUnlock(wmGenData.carImageFrmHandle);
        wmGenData.carImageFrmHandle = INVALID_CACHE_ENTRY;
        wmGenData.carImageFrm = nullptr;

        wmGenData.carImageFrmWidth = 0;
        wmGenData.carImageFrmHeight = 0;
    }

    wmEncounterStagingClear();

    // CE: Enable tile engine and interface.
    interfaceBarShow();
    tileEnable();
    isoEnable();
    colorCycleEnable();

    fontSetCurrent(wmGenData.oldFont);

    // NOTE: Uninline.
    wmFreeTabsLabelList(&wmLabelList, &wmLabelCount);

    // CE: Free offscreen buffer for safe city overlay rendering
    if (wmOverlayOffscreenBuf != nullptr) {
        internal_free(wmOverlayOffscreenBuf);
        wmOverlayOffscreenBuf = nullptr;
    }

    wmInterfaceWasInitialized = 0;

    wmTransitionResumeScripts();

    return 0;
}

// NOTE: Inlined.
//
// 0x4C31E8
static int wmInterfaceScroll(int dx, int dy, bool* successPtr)
{
    wmViewScrolledByHand = true;
    return wmInterfaceScrollPixel(20, 20, dx, dy, successPtr, 1);
}

// FIXME: There is small bug in this function. There is [success] flag returned
// by reference so that calling code can update scrolling mouse cursor to invalid
// range. It works OK on straight directions. But in diagonals when scrolling in
// one direction is possible (and in fact occured), it will still be reported as
// error.
//
// 0x4C3200
int wmInterfaceScrollPixel(int stepX, int stepY, int dx, int dy, bool* success, bool shouldRefresh)
{
    if (success != nullptr) {
        *success = true;
    }

    if (dy < 0) {
        if (wmWorldOffsetY > 0) {
            wmWorldOffsetY -= stepY;
            if (wmWorldOffsetY < 0) {
                wmWorldOffsetY = 0;
            }
        } else {
            if (success != nullptr) {
                *success = false;
            }
        }
    } else if (dy > 0) {
        if (wmWorldOffsetY < wmGenData.viewportMaxY) {
            wmWorldOffsetY += stepY;
            if (wmWorldOffsetY > wmGenData.viewportMaxY) {
                wmWorldOffsetY = wmGenData.viewportMaxY;
            }
        } else {
            if (success != nullptr) {
                *success = false;
            }
        }
    }

    if (dx < 0) {
        if (wmWorldOffsetX > 0) {
            wmWorldOffsetX -= stepX;
            if (wmWorldOffsetX < 0) {
                wmWorldOffsetX = 0;
            }
        } else {
            if (success != nullptr) {
                *success = false;
            }
        }
    } else if (dx > 0) {
        if (wmWorldOffsetX < wmGenData.viewportMaxX) {
            wmWorldOffsetX += stepX;
            if (wmWorldOffsetX > wmGenData.viewportMaxX) {
                wmWorldOffsetX = wmGenData.viewportMaxX;
            }
        } else {
            if (success != nullptr) {
                *success = false;
            }
        }
    }

    if (shouldRefresh) {
        if (wmInterfaceRefresh() == -1) {
            return -1;
        }
    }

    return 0;
}

// 0x4C32EC
static void wmMouseBkProc()
{
    // 0x51DEB0
    static unsigned int lastTime = 0;

    // 0x51DEB4
    static bool couldScroll = true;

    int x;
    int y;
    mouseGetPosition(&x, &y);

    int dx = 0;
    if (x == screenGetWidth() - 1) {
        dx = 1;
    } else if (x == 0) {
        dx = -1;
    }

    int dy = 0;
    if (y == screenGetHeight() - 1) {
        dy = 1;
    } else if (y == 0) {
        dy = -1;
    }

    MouseCursorType oldMouseCursor = gameMouseGetCursor();
    MouseCursorType newMouseCursor = oldMouseCursor;

    if (dx != 0 || dy != 0) {
        if (dx > 0) {
            if (dy > 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_SE;
            } else if (dy < 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_NE;
            } else {
                newMouseCursor = MOUSE_CURSOR_SCROLL_E;
            }
        } else if (dx < 0) {
            if (dy > 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_SW;
            } else if (dy < 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_NW;
            } else {
                newMouseCursor = MOUSE_CURSOR_SCROLL_W;
            }
        } else {
            if (dy < 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_N;
            } else if (dy > 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_S;
            }
        }

        unsigned int tick = getRealTicks();
        if (getTicksBetween(tick, lastTime) > 50) {
            lastTime = tick;
            // NOTE: Uninline.
            wmInterfaceScroll(dx, dy, &couldScroll);
        }

        if (!couldScroll) {
            newMouseCursor = newMouseCursor + MOUSE_CURSOR_SCROLL_OFFSET_INVALID;
        }
    } else {
        if (oldMouseCursor != MOUSE_CURSOR_ARROW) {
            newMouseCursor = MOUSE_CURSOR_ARROW;
        }
    }

    if (oldMouseCursor != newMouseCursor) {
        gameMouseSetCursor(newMouseCursor);
    }
}

// Load tile art if needed.
//
// 0x4C37EC
static int wmTileGrabArt(int tileIdx)
{
    TileInfo* tile = &(wmTileInfoList[tileIdx]);
    if (tile->data != nullptr) {
        return 0;
    }

    Art* art = artLock(FrmId(tile->fid), &(tile->handle));
    if (art != nullptr) {
        tile->data = artGetFrameData(art, 0, ROTATION_NE);
        if (tile->data != nullptr) {
            return 0;
        }
    }

    wmInterfaceExit();

    return -1;
}

// 0x4C3830
int wmInterfaceRefresh()
{
    const int windowWidth = worldmapLayout.width();
    const int viewWidth = worldmapLayout.viewWidth();
    const int viewHeight = worldmapLayout.viewHeight();

    if (wmInterfaceWasInitialized != 1) {
        return 0;
    }

    int v17 = wmWorldOffsetX % WM_TILE_WIDTH;
    int v18 = wmWorldOffsetY % WM_TILE_HEIGHT;
    int v20 = WM_TILE_HEIGHT - v18;
    int v21 = WM_TILE_WIDTH * v18;
    int v19 = WM_TILE_WIDTH - v17;

    // Render tiles.
    int y = 0;
    int x = 0;
    int v0 = wmWorldOffsetY / WM_TILE_HEIGHT * wmNumHorizontalTiles + wmWorldOffsetX / WM_TILE_WIDTH % wmNumHorizontalTiles;
    while (y < viewHeight) {
        x = 0;
        int v23 = 0;
        int height = WM_TILE_HEIGHT;
        while (x < viewWidth) {
            if (wmTileGrabArt(v0) == -1) {
                return -1;
            }

            int width = WM_TILE_WIDTH;

            int srcX = 0;
            if (x == 0) {
                srcX = v17;
                width = v19;
            }

            if (width + x > viewWidth) {
                width = viewWidth - x;
            }

            height = WM_TILE_HEIGHT;
            if (y == 0) {
                height = v20;
                srcX += v21;
            }

            if (height + y > viewHeight) {
                height = viewHeight - y;
            }

            TileInfo* tileInfo = &(wmTileInfoList[v0]);
            blitBufferToBuffer(tileInfo->data + srcX,
                width,
                height,
                WM_TILE_WIDTH,
                wmBkWinBuf + windowWidth * (y + WM_VIEW_Y) + WM_VIEW_X + x,
                windowWidth);
            v0++;

            x += width;
            v23++;
        }

        v0 += wmNumHorizontalTiles - v23;
        y += height;
    }

    // Render cities.
    for (int index = 0; index < wmMaxAreaNum; index++) {
        CityInfo* cityInfo = &(wmAreaInfoList[index]);
        if (cityInfo->state != CITY_STATE_UNKNOWN) {
            CitySizeDescription* citySizeDescription = &(wmSphereData[cityInfo->size]);
            int cityX = cityInfo->x - wmWorldOffsetX;
            int cityY = cityInfo->y - wmWorldOffsetY;
            // CE: Use safe overlay drawing with proper bounds checking instead of hardcoded limits
            wmInterfaceDrawCircleOverlaySafe(cityInfo, citySizeDescription, wmBkWinBuf, cityX, cityY);
        }
    }

    // Hide unknown subtiles, dim unvisited.
    int v25 = wmWorldOffsetX / WM_TILE_WIDTH % wmNumHorizontalTiles + wmWorldOffsetY / WM_TILE_HEIGHT * wmNumHorizontalTiles;
    int v30 = 0;
    while (v30 < viewHeight) {
        int v24 = 0;
        int v33 = 0;
        int v29 = WM_TILE_HEIGHT;
        while (v33 < viewWidth) {
            int v31 = WM_TILE_WIDTH;
            if (v33 == 0) {
                v31 = WM_TILE_WIDTH - v17;
            }

            if (v33 + v31 > viewWidth) {
                v31 = viewWidth - v33;
            }

            v29 = WM_TILE_HEIGHT;
            if (v30 == 0) {
                v29 -= v18;
            }

            if (v30 + v29 > viewHeight) {
                v29 = viewHeight - v30;
            }

            int v32;
            if (v30 != 0) {
                v32 = WM_VIEW_Y;
            } else {
                v32 = WM_VIEW_Y - v18;
            }

            int v13 = 0;
            int v34 = v30 + v32;

            for (int row = 0; row < SUBTILE_GRID_HEIGHT; row++) {
                int v35;
                if (v33 != 0) {
                    v35 = WM_VIEW_X;
                } else {
                    v35 = WM_VIEW_X - v17;
                }

                int v15 = v33 + v35;
                for (int column = 0; column < SUBTILE_GRID_WIDTH; column++) {
                    TileInfo* tileInfo = &(wmTileInfoList[v25]);
                    wmInterfaceDrawSubTileList(tileInfo, column, row, v15, v34, 1);

                    v15 += WM_SUBTILE_SIZE;
                    v35 += WM_SUBTILE_SIZE;
                }

                v32 += WM_SUBTILE_SIZE;
                v34 += WM_SUBTILE_SIZE;
            }

            v25++;
            v24++;
            v33 += v31;
        }

        v25 += wmNumHorizontalTiles - v24;
        v30 += v29;
    }

    wmDrawCursorStopped();

    wmRefreshInterfaceOverlay(true);

    return 0;
}

// 0x4C3C9C
void wmInterfaceRefreshDate(bool shouldRefreshWindow)
{
    // CE: Headless guard — the core travel tick (worldmapTravelClockTick,
    // ledger H-13) advances the game clock through wmGameTimeIncrement, which
    // refreshes the date display. Without the worldmap window there is
    // nothing to draw into. Inert in UI runs: the window buffer always exists
    // while the worldmap loop is running.
    if (wmBkWinBuf == nullptr) {
        return;
    }

    const int windowWidth = worldmapLayout.width();

    int month;
    int day;
    int year;
    gameTimeGetDate(&month, &day, &year);

    month--;

    unsigned char* dest = wmBkWinBuf;

    int numbersFrmWidth = wmGenData.numbersFrmImage.getWidth();
    int numbersFrmHeight = wmGenData.numbersFrmImage.getHeight();
    unsigned char* numbersFrmData = wmGenData.numbersFrmImage.getData();

    dest += windowWidth * 12 + worldmapLayout.rightX(487);
    blitBufferToBuffer(numbersFrmData + 9 * (day / 10), 9, numbersFrmHeight, numbersFrmWidth, dest, windowWidth);
    blitBufferToBuffer(numbersFrmData + 9 * (day % 10), 9, numbersFrmHeight, numbersFrmWidth, dest + 9, windowWidth);

    int monthsFrmWidth = wmGenData.monthsFrmImage.getWidth();
    unsigned char* monthsFrmData = wmGenData.monthsFrmImage.getData();
    blitBufferToBuffer(monthsFrmData + monthsFrmWidth * 15 * month, 29, 14, 29, dest + windowWidth + 26, windowWidth);

    dest += 98;
    for (int index = 0; index < 4; index++) {
        dest -= 9;
        blitBufferToBuffer(numbersFrmData + 9 * (year % 10), 9, numbersFrmHeight, numbersFrmWidth, dest, windowWidth);
        year /= 10;
    }

    int gameTimeHour = gameTimeGetHour();
    dest += 72;
    for (int index = 0; index < 4; index++) {
        blitBufferToBuffer(numbersFrmData + 9 * (gameTimeHour % 10), 9, numbersFrmHeight, numbersFrmWidth, dest, windowWidth);
        dest -= 9;
        gameTimeHour /= 10;
    }

    if (shouldRefreshWindow) {
        Rect rect;
        rect.left = worldmapLayout.rightX(487);
        rect.top = 12;
        rect.bottom = numbersFrmHeight + 12;
        rect.right = worldmapLayout.rightX(630);
        windowRefreshRect(wmBkWin, &rect);
    }
}

// Helper function that dims specified rectangle in given buffer. It's used to
// slightly darken subtile which is known, but not visited.
//
// 0x4C40A8
static void wmInterfaceDrawSubTileRectFogged(unsigned char* dest, int width, int height, int pitch)
{
    int skipY = pitch - width;

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            unsigned char color = *dest;
            *dest++ = intensityColorTable[color][75];
        }
        dest += skipY;
    }
}

// 0x4C40E4
static int wmInterfaceDrawSubTileList(TileInfo* tileInfo, int column, int row, int x, int y, int a6)
{
    const int windowWidth = worldmapLayout.width();
    const int viewWidth = worldmapLayout.viewWidth();
    const int viewHeight = worldmapLayout.viewHeight();

    SubtileInfo* subtileInfo = &(tileInfo->subtiles[row][column]);

    int destY = y;
    int destX = x;

    int height = WM_SUBTILE_SIZE;
    if (y < WM_VIEW_Y) {
        if (y < 0) {
            height = y + 29;
        } else {
            height = WM_SUBTILE_SIZE - (WM_VIEW_Y - y);
        }
        destY = WM_VIEW_Y;
    }

    if (height + y > WM_VIEW_Y + viewHeight) {
        height -= height + y - (WM_VIEW_Y + viewHeight);
    }

    int width = WM_SUBTILE_SIZE * a6;
    if (x < WM_VIEW_X) {
        destX = WM_VIEW_X;
        width -= WM_VIEW_X - x;
    }

    if (width + x > WM_VIEW_X + viewWidth) {
        width -= width + x - (WM_VIEW_X + viewWidth);
    }

    if (width > 0 && height > 0) {
        unsigned char* dest = wmBkWinBuf + windowWidth * destY + destX;
        switch (subtileInfo->state) {
        case SUBTILE_STATE_UNKNOWN:
            bufferFill(dest, width, height, windowWidth, COLOR_BLACK);
            break;
        case SUBTILE_STATE_KNOWN:
            wmInterfaceDrawSubTileRectFogged(dest, width, height, windowWidth);
            break;
        default:
            break;
        }
    }

    return 0;
}

// 0x4C41EC
static int wmDrawCursorStopped()
{
    const int windowWidth = worldmapLayout.width();
    const int viewWidth = worldmapLayout.viewWidth();
    const int viewHeight = worldmapLayout.viewHeight();

    unsigned char* src;
    int width;
    int height;

    bool isWalkingNow = wmGenData.walkDestinationX > 0 || wmGenData.walkDestinationY > 0;

    if (isWalkingNow) {
        // moving cursor
        if (wmGenData.encounterIconIsVisible) {
            src = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getData();
            width = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getWidth();
            height = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getHeight();
        } else {
            // current location (+)
            src = wmGenData.locationMarkerFrmImage.getData();
            width = wmGenData.locationMarkerFrmImage.getWidth();
            height = wmGenData.locationMarkerFrmImage.getHeight();
        }

        if (wmGenData.worldPosX >= wmWorldOffsetX && wmGenData.worldPosX < wmWorldOffsetX + viewWidth
            && wmGenData.worldPosY >= wmWorldOffsetY && wmGenData.worldPosY < wmWorldOffsetY + viewHeight) {
            blitBufferToBufferTrans(src, width, height, width, wmBkWinBuf + windowWidth * (WM_VIEW_Y - wmWorldOffsetY + wmGenData.worldPosY - height / 2) + WM_VIEW_X - wmWorldOffsetX + wmGenData.worldPosX - width / 2, windowWidth);
        }

        if (wmGenData.walkDestinationX >= wmWorldOffsetX && wmGenData.walkDestinationX < wmWorldOffsetX + viewWidth
            && wmGenData.walkDestinationY >= wmWorldOffsetY && wmGenData.walkDestinationY < wmWorldOffsetY + viewHeight) {
            blitBufferToBufferTrans(wmGenData.destinationMarkerFrmImage.getData(),
                wmGenData.destinationMarkerFrmImage.getWidth(),
                wmGenData.destinationMarkerFrmImage.getHeight(),
                wmGenData.destinationMarkerFrmImage.getWidth(),
                wmBkWinBuf + windowWidth * (WM_VIEW_Y - wmWorldOffsetY + wmGenData.walkDestinationY - wmGenData.destinationMarkerFrmImage.getHeight() / 2) + WM_VIEW_X - wmWorldOffsetX + wmGenData.walkDestinationX - wmGenData.destinationMarkerFrmImage.getWidth() / 2,
                windowWidth);
        }
    } else {
        if (wmGenData.encounterIconIsVisible) {
            src = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getData();
            width = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getWidth();
            height = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getHeight();
        } else {
            src = mousePressed ? wmGenData.hotspotPressedFrmImage.getData() : wmGenData.hotspotNormalFrmImage.getData();
            width = wmGenData.hotspotNormalFrmImage.getWidth();
            height = wmGenData.hotspotNormalFrmImage.getHeight();
        }

        if (wmGenData.worldPosX >= wmWorldOffsetX && wmGenData.worldPosX < wmWorldOffsetX + viewWidth
            && wmGenData.worldPosY >= wmWorldOffsetY && wmGenData.worldPosY < wmWorldOffsetY + viewHeight) {
            blitBufferToBufferTrans(src, width, height, width, wmBkWinBuf + windowWidth * (WM_VIEW_Y - wmWorldOffsetY + wmGenData.worldPosY - height / 2) + WM_VIEW_X - wmWorldOffsetX + wmGenData.worldPosX - width / 2, windowWidth);
        }
    }

    // Dotted Trail logic

    if (worldmapTrailMarkers) {
        // Clear the trail when player stops - needs to be done when reloading map too
        if (!isWalkingNow) {
            wmResetTrailMarkers();
        }

        // Render the trail dots
        for (int i = 0; i < trailMarkerState.dotCount; i++) {
            int x = trailMarkerState.dots[i].x;
            int y = trailMarkerState.dots[i].y;
            if (x >= wmWorldOffsetX && x < wmWorldOffsetX + viewWidth
                && y >= wmWorldOffsetY && y < wmWorldOffsetY + viewHeight) {
                int screenY = WM_VIEW_Y - wmWorldOffsetY + y;
                int screenX = WM_VIEW_X - wmWorldOffsetX + x;
                unsigned char* dst = wmBkWinBuf
                    + windowWidth * screenY
                    + screenX;
                *dst = worldmapTrailMarkerColor;
            }
        }
    }

    wmInterfaceDrawTerrainInfo();

    return 0;
}

// 0x4C4490
bool wmCursorIsVisible()
{
    return wmGenData.worldPosX >= wmWorldOffsetX
        && wmGenData.worldPosY >= wmWorldOffsetY
        && wmGenData.worldPosX < wmWorldOffsetX + worldmapLayout.viewWidth()
        && wmGenData.worldPosY < wmWorldOffsetY + worldmapLayout.viewHeight();
}

// 0x4C4850
void wmTownMap()
{
    wmWorldMapFunc(1);
}

// 0x4C485C
// `entranceIdxPtr` (optional) reports WHICH entrance was picked, not just where it
// leads. A viewer needs the index rather than the map: it sends the index upstream and
// the server resolves the destination from its own table.
// ►► THE TOWN MAP, FOR A VIEWER. Streaming used to send an unconditional "enter", so a
// co-op player always landed on a city's FIRST map — no districts, no named gates,
// anywhere in the game. The picker is city ART plus buttons, which is ours to draw and
// the server has none of, so we run vanilla's own screen and send back the ENTRANCE
// INDEX; the server resolves what that means (never a map index off the wire).
//
// Returns true if something was sent upstream. Escaping the picker sends NOTHING — the
// player changed their mind, exactly as cancelling an elevator never rides it. A city
// whose layout we have not seen has nothing to pick from, so it falls back to the plain
// enter, which is what the server answers with its front door.
static bool wmViewerEnterCurrentArea()
{
    if (wmGenData.currentAreaId == -1) {
        clientViewerWmEnter();
        return true;
    }

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);
    if (city->visitedState != VisitedState::Visited || city->mapFid == -1) {
        clientViewerWmEnter();
        return true;
    }

    Map townMap = MAP_INVALID;
    int entranceIndex = -1;
    if (wmTownMapFunc(&townMap, &entranceIndex) == -1) {
        return false; // the screen itself failed; do not guess a destination
    }

    if (entranceIndex < 0) {
        return false; // escaped — no travel, no message
    }

    clientViewerWmEnterEntrance(entranceIndex);
    return true;
}

static int wmTownMapFunc(Map* mapIdxPtr, int* entranceIdxPtr)
{
    *mapIdxPtr = MAP_INVALID;
    if (entranceIdxPtr != nullptr) {
        *entranceIdxPtr = -1;
    }

    if (wmTownMapInit() == -1) {
        wmTownMapExit();
        return -1;
    }

    if (wmGenData.currentAreaId == CITY_INVALID) {
        return -1;
    }

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);
    const bool streamed = gWorldmapStreaming;

    for (;;) {
        int keyCode = inputGetInput();
        if (streamed && !gWorldmapStreaming) {
            break; // the server ended the trip: a map is loading, or a fight
        }
        if (keyCode == KEY_CTRL_Q || keyCode == KEY_CTRL_X || keyCode == KEY_F10) {
            showQuitConfirmationDialog();
        }

        if (_game_user_wants_to_quit) {
            break;
        }

        if (keyCode != -1) {
            if (keyCode == KEY_ESCAPE) {
                break;
            }

            if (keyCode >= KEY_1 && keyCode < KEY_1 + city->entrancesLength) {
                EntranceInfo* entrance = &(city->entrances[keyCode - KEY_1]);

                // SFALL: Prevent using number keys to enter unvisited areas on
                // a town map.
                if (gTownMapHotkeysFix) {
                    if (entrance->state == 0 || entrance->x == -1 || entrance->y == -1) {
                        continue;
                    }
                }

                *mapIdxPtr = entrance->map;
                if (entranceIdxPtr != nullptr) {
                    *entranceIdxPtr = keyCode - KEY_1;
                }

                mapSetEnteringLocation(entrance->elevation, entrance->tile, entrance->rotation);

                break;
            }

            if (wmQuickDestinationRow(keyCode) != -1) {
                int quickDestinationIndex = wmGenData.tabsOffsetY / WM_TOWN_LIST_SLOT_HEIGHT
                    + wmQuickDestinationRow(keyCode);
                if (quickDestinationIndex < wmLabelCount) {
                    City areaIdx = static_cast<City>(wmLabelList[quickDestinationIndex]);
                    CityInfo* city = &(wmAreaInfoList[areaIdx]);
                    if (!wmAreaIsKnown(city->areaId)) {
                        break;
                    }

                    if (areaIdx != wmGenData.currentAreaId) {
                        int destX;
                        int destY;
                        wmAreaGetMarkWorldPos(city, &destX, &destY);
                        wmPartyInitWalking(destX, destY);

                        mousePressed = false;

                        break;
                    }
                }
            } else {
                if (keyCode == KEY_CTRL_ARROW_UP) {
                    wmInterfaceScrollTabsStart(-WM_TOWN_LIST_SLOT_HEIGHT);
                } else if (keyCode == KEY_CTRL_ARROW_DOWN) {
                    wmInterfaceScrollTabsStart(WM_TOWN_LIST_SLOT_HEIGHT);
                } else if (keyCode == 2069) {
                    if (wmTownMapRefresh() == -1) {
                        return -1;
                    }
                }

                if (keyCode == KEY_UPPERCASE_T || keyCode == KEY_LOWERCASE_T || keyCode == KEY_UPPERCASE_W || keyCode == KEY_LOWERCASE_W) {
                    keyCode = KEY_ESCAPE;
                }

                if (keyCode == KEY_ESCAPE) {
                    break;
                }
            }
        }

        renderFpsCounter();
        scheduler.finishUpdate();
    }

    if (wmTownMapExit() == -1) {
        return -1;
    }

    return 0;
}

// 0x4C4A6C
static int wmTownMapInit()
{
    wmTownMapCurArea = wmGenData.currentAreaId;

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);

    if (!_townFrmImage.lock(FrmId(city->mapFid))) {
        return -1;
    }

    for (int index = 0; index < city->entrancesLength; index++) {
        wmTownMapButtonId[index] = -1;
    }

    for (int index = 0; index < city->entrancesLength; index++) {
        EntranceInfo* entrance = &(city->entrances[index]);
        if (entrance->state == 0) {
            continue;
        }

        if (entrance->x == -1 || entrance->y == -1) {
            continue;
        }

        wmTownMapButtonId[index] = buttonCreate(wmBkWin,
            worldmapLayout.townX(entrance->x),
            worldmapLayout.townY(entrance->y),
            wmGenData.hotspotNormalFrmImage.getWidth(),
            wmGenData.hotspotNormalFrmImage.getHeight(),
            -1,
            2069,
            -1,
            KEY_1 + index,
            wmGenData.hotspotNormalFrmImage.getData(),
            wmGenData.hotspotPressedFrmImage.getData(),
            nullptr,
            BUTTON_FLAG_TRANSPARENT);

        if (wmTownMapButtonId[index] == -1) {
            return -1;
        }
    }

    tickersRemove(wmMouseBkProc);

    if (wmTownMapRefresh() == -1) {
        return -1;
    }

    return 0;
}

// 0x4C4BD0
static int wmTownMapRefresh()
{
    const int viewWidth = worldmapLayout.viewWidth();
    const int viewHeight = worldmapLayout.viewHeight();

    Buffer2D dest(wmBkWinBuf, worldmapLayout.width(), worldmapLayout.height());
    for (int y = WM_VIEW_Y; y < WM_VIEW_Y + viewHeight; y++) {
        memset(dest.data + y * dest.width + WM_VIEW_X, 0, viewWidth);
    }
    if (worldmapLayout.expanded && (_townFrmImage.getWidth() < WorldmapLayout::townWidth || _townFrmImage.getHeight() < WorldmapLayout::townHeight)) {
        blitBuffer2DScaled(_townFrmImage.getBuffer(), dest, WM_VIEW_X, WM_VIEW_Y, WorldmapLayout::scaledTownWidth, WorldmapLayout::scaledTownHeight);
    } else {
        blitBuffer2D(_townFrmImage.getBuffer(), 0, 0,
            std::min(_townFrmImage.getWidth(), viewWidth),
            std::min(_townFrmImage.getHeight(), viewHeight),
            dest, WM_VIEW_X, WM_VIEW_Y);
    }

    wmRefreshInterfaceOverlay(false);

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);

    for (int index = 0; index < city->entrancesLength; index++) {
        EntranceInfo* entrance = &(city->entrances[index]);
        if (entrance->state == 0) {
            continue;
        }

        if (entrance->x == -1 || entrance->y == -1) {
            continue;
        }

        MessageListItem messageListItem;
        messageListItem.num = 200 + 10 * wmTownMapCurArea + index;
        if (messageListGetItem(&wmMsgFile, &messageListItem)) {
            if (messageListItem.text != nullptr) {
                int width = fontGetStringWidth(messageListItem.text);
                // CE: Slightly increase whitespace between marker and entrance name.
                windowDrawText(wmBkWin,
                    messageListItem.text,
                    width,
                    wmGenData.hotspotNormalFrmImage.getWidth() / 2 + worldmapLayout.townX(entrance->x) - width / 2,
                    wmGenData.hotspotNormalFrmImage.getHeight() + worldmapLayout.townY(entrance->y) + 4,
                    COLOR_GREEN | DRAW_TEXT_FLAG_NO_BG | DRAW_TEXT_FLAG_SHADOWED);
            }
        }
    }

    windowRefresh(wmBkWin);

    return 0;
}

// 0x4C4D00
static int wmTownMapExit()
{
    _townFrmImage.unlock();

    if (wmTownMapCurArea != -1) {
        CityInfo* city = &(wmAreaInfoList[wmTownMapCurArea]);
        for (int index = 0; index < city->entrancesLength; index++) {
            if (wmTownMapButtonId[index] != -1) {
                buttonDestroy(wmTownMapButtonId[index]);
                wmTownMapButtonId[index] = -1;
            }
        }
    }

    if (wmInterfaceRefresh() == -1) {
        return -1;
    }

    tickersAdd(wmMouseBkProc);

    return 0;
}

// 0x4C50F4
int wmRefreshInterfaceOverlay(bool shouldRefreshWindow)
{
    const int windowWidth = worldmapLayout.width();

    blitBufferToBufferTrans(_backgroundFrmImage.getData(),
        _backgroundFrmImage.getWidth(),
        _backgroundFrmImage.getHeight(),
        _backgroundFrmImage.getWidth(),
        wmBkWinBuf,
        windowWidth);

    wmRefreshTabs();

    // NOTE: Uninline.
    wmInterfaceDialSyncTime(false);

    wmRefreshInterfaceDial(false);

    if (wmGenData.isInCar) {
        unsigned char* data = artGetFrameData(wmGenData.carImageFrm, wmGenData.carImageCurrentFrameIndex);
        if (data == nullptr) {
            return -1;
        }

        blitBufferToBuffer(data,
            wmGenData.carImageFrmWidth,
            wmGenData.carImageFrmHeight,
            wmGenData.carImageFrmWidth,
            wmBkWinBuf + windowWidth * worldmapLayout.carY() + worldmapLayout.carX(),
            windowWidth);

        blitBufferToBufferTrans(wmGenData.carOverlayFrmImage.getData(),
            wmGenData.carOverlayFrmImage.getWidth(),
            wmGenData.carOverlayFrmImage.getHeight(),
            wmGenData.carOverlayFrmImage.getWidth(),
            wmBkWinBuf + windowWidth * worldmapLayout.carOverlayY() + worldmapLayout.carOverlayX(),
            windowWidth);

        wmInterfaceRefreshCarFuel();
    } else {
        blitBufferToBufferTrans(wmGenData.globeOverlayFrmImage.getData(),
            wmGenData.globeOverlayFrmImage.getWidth(),
            wmGenData.globeOverlayFrmImage.getHeight(),
            wmGenData.globeOverlayFrmImage.getWidth(),
            wmBkWinBuf + windowWidth * worldmapLayout.globeY() + worldmapLayout.globeX(),
            windowWidth);
    }

    wmInterfaceRefreshDate(false);

    if (shouldRefreshWindow) {
        windowRefresh(wmBkWin);
    }

    return 0;
}

// 0x4C5244
static void wmInterfaceRefreshCarFuel()
{
    const int windowWidth = worldmapLayout.width();

    int ratio = (WM_WINDOW_CAR_FUEL_BAR_HEIGHT * wmGenData.carFuel) / CAR_FUEL_MAX;
    if ((ratio & 1) != 0) {
        ratio -= 1;
    }

    unsigned char* dest = wmBkWinBuf + windowWidth * worldmapLayout.fuelY() + worldmapLayout.fuelX();

    for (int index = WM_WINDOW_CAR_FUEL_BAR_HEIGHT; index > ratio; index--) {
        *dest = 14;
        dest += windowWidth;
    }

    while (ratio > 0) {
        *dest = 196;
        dest += windowWidth;

        *dest = 14;
        dest += windowWidth;

        ratio -= 2;
    }
}

// 0x4C52B0
static int wmRefreshTabs()
{
    Buffer2D dest(wmBkWinBuf, worldmapLayout.width(), worldmapLayout.height());
    ConstBuffer2D tabs = wmGenData.tabsBackgroundFrmImage.getBuffer();
    blitBuffer2DScaledTrans(tabs, 9, WM_TOWN_LIST_SLOT_HEIGHT + wmGenData.tabsOffsetY,
        WM_TOWN_LIST_WIDTH, worldmapLayout.listHeight(), dest,
        worldmapLayout.listX(), WM_TOWN_LIST_Y, WM_TOWN_LIST_WIDTH, worldmapLayout.listHeight());

    int firstLabel = wmGenData.tabsOffsetY / WM_TOWN_LIST_SLOT_HEIGHT;
    int offset = wmGenData.tabsOffsetY % WM_TOWN_LIST_SLOT_HEIGHT;
    int listBottom = WM_TOWN_LIST_Y + worldmapLayout.listHeight();
    for (int slot = 0; slot < worldmapLayout.visibleSlots() && firstLabel + slot < wmLabelCount; slot++) {
        CityInfo* city = &wmAreaInfoList[wmLabelList[firstLabel + slot]];
        const FrmId labelId(city->labelFid);
        if (!labelId.valid()) {
            continue;
        }
        FrmImage label;
        if (!label.lock(labelId)) {
            return -1;
        }
        int y = 138 + slot * WM_TOWN_LIST_SLOT_HEIGHT - offset;
        int top = std::max(y, WM_TOWN_LIST_Y);
        int bottom = std::min(y + label.getHeight(), listBottom);
        if (bottom > top) {
            blitBuffer2D(label.getBuffer(), 0, top - y, label.getWidth(), bottom - top,
                dest, worldmapLayout.rightX(530), top);
        }
    }

    // The expanded frame already includes its border; WMTBEDGE is only 178px tall.
    if (!worldmapLayout.expanded) {
        ConstBuffer2D border = wmGenData.tabsBorderFrmImage.getBuffer();
        blitBuffer2DScaledTrans(border, dest, worldmapLayout.listX(), WM_TOWN_LIST_Y, border.width, border.height);
    }
    return 0;
}

// Creates array of cities available as quick destinations.
//
// 0x4C55D4
static int wmMakeTabsLabelList(int** quickDestinationsPtr, int* quickDestinationsLengthPtr)
{
    int* quickDestinations = *quickDestinationsPtr;

    // NOTE: Uninline.
    wmFreeTabsLabelList(quickDestinationsPtr, quickDestinationsLengthPtr);

    int capacity = 10;

    quickDestinations = (int*)internal_malloc(sizeof(*quickDestinations) * capacity);
    *quickDestinationsPtr = quickDestinations;

    if (quickDestinations == nullptr) {
        return -1;
    }

    int quickDestinationsLength = *quickDestinationsLengthPtr;
    for (City index = CITY_FIRST; index < wmMaxAreaNum; index++) {
        if (wmAreaIsKnown(index) && wmAreaInfoList[index].labelFid != -1) {
            quickDestinationsLength++;
            *quickDestinationsLengthPtr = quickDestinationsLength;

            if (capacity <= quickDestinationsLength) {
                capacity += 10;

                quickDestinations = (int*)internal_realloc(quickDestinations, sizeof(*quickDestinations) * capacity);
                if (quickDestinations == nullptr) {
                    return -1;
                }

                *quickDestinationsPtr = quickDestinations;
            }

            quickDestinations[quickDestinationsLength - 1] = index;
        }
    }

    qsort(quickDestinations, quickDestinationsLength, sizeof(*quickDestinations), wmTabsCompareNames);

    return 0;
}

// 0x4C56C8
static int wmTabsCompareNames(const void* a1, const void* a2)
{
    int index1 = *(int*)a1;
    int index2 = *(int*)a2;

    CityInfo* city1 = &(wmAreaInfoList[index1]);
    CityInfo* city2 = &(wmAreaInfoList[index2]);

    return compat_stricmp(city1->name, city2->name);
}

// NOTE: Inlined.
//
// 0x4C5710
static int wmFreeTabsLabelList(int** quickDestinationsListPtr, int* quickDestinationsLengthPtr)
{
    if (*quickDestinationsListPtr != nullptr) {
        internal_free(*quickDestinationsListPtr);
        *quickDestinationsListPtr = nullptr;
    }

    *quickDestinationsLengthPtr = 0;

    return 0;
}

// 0x4C5734
static void wmRefreshInterfaceDial(bool shouldRefreshWindow)
{
    unsigned char* data = artGetFrameData(wmGenData.dialFrm, wmGenData.dialFrmCurrentFrameIndex);
    blitBufferToBufferTrans(data,
        wmGenData.dialFrmWidth,
        wmGenData.dialFrmHeight,
        wmGenData.dialFrmWidth,
        wmBkWinBuf + worldmapLayout.width() * WM_WINDOW_DIAL_Y + worldmapLayout.dialX(),
        worldmapLayout.width());

    if (shouldRefreshWindow) {
        Rect rect;
        rect.left = worldmapLayout.dialX();
        rect.top = WM_WINDOW_DIAL_Y - 1;
        rect.right = rect.left + wmGenData.dialFrmWidth;
        rect.bottom = rect.top + wmGenData.dialFrmHeight;
        windowRefreshRect(wmBkWin, &rect);
    }
}

// NOTE: Inlined.
//
// 0x4C57BC
void wmInterfaceDialSyncTime(bool shouldRefreshWindow)
{
    // CE: Headless guard — see wmInterfaceRefreshDate. Without it this relies
    // on artGetFrameCount(nullptr) returning -1 to no-op.
    if (wmBkWinBuf == nullptr) {
        return;
    }

    int gameHour;
    int frame;

    gameHour = gameTimeGetHour();
    frame = (gameHour / 100 + 12) % artGetFrameCount(wmGenData.dialFrm);
    if (frame != wmGenData.dialFrmCurrentFrameIndex) {
        wmGenData.dialFrmCurrentFrameIndex = frame;
        wmRefreshInterfaceDial(shouldRefreshWindow);
    }
}

void wmFadeOut()
{
    if (!wmFaded) {
        paletteFadeTo(gPaletteBlack);
        wmFaded = true;
    }
}

void wmFadeIn()
{
    if (wmFaded) {
        paletteFadeTo(_cmap);
        wmFaded = false;
    }
}

void wmFadeReset()
{
    wmFaded = false;
    paletteSetEntries(_cmap);
}

void wmBlinkRndEncounterIcon(bool special)
{
    wmGenData.encounterIconIsVisible = true;

    // CE: Original code cycles circled bright and non-circled dark icons.
    int dark;
    int bright;
    if (special) {
        dark = WORLD_MAP_ENCOUNTER_FRM_SPECIAL_DARK;
        bright = WORLD_MAP_ENCOUNTER_FRM_SPECIAL_BRIGHT;
    } else {
        dark = WORLD_MAP_ENCOUNTER_FRM_RANDOM_DARK;
        bright = WORLD_MAP_ENCOUNTER_FRM_RANDOM_BRIGHT;
    }

    for (int index = 0; index < 7; index++) {
        wmGenData.encounterCursorId = index % 2 == 0 ? dark : bright;

        if (wmInterfaceRefresh() == -1) {
            return;
        }

        scheduler.presentNow();
        inputBlockForTocks(200);
    }

    wmGenData.encounterIconIsVisible = false;
}

static bool wmSelectLayout()
{
    worldmapLayout = {};
    int expandMode = settings.ui.expand_world_map;
    if (expandMode > 0 && screenGetWidth() >= WorldmapLayout::expandedWidth && screenGetHeight() >= WorldmapLayout::expandedHeight
        && _backgroundFrmImage.lock(FrmId(OBJ_TYPE_INTERFACE, "worldmap.frm"))) {
        worldmapLayout = WorldmapLayout::select(expandMode, screenGetWidth(), screenGetHeight(),
            _backgroundFrmImage.getWidth(), _backgroundFrmImage.getHeight(),
            WM_TILE_WIDTH * wmNumHorizontalTiles,
            WM_TILE_HEIGHT * (wmMaxTileNum / std::max(wmNumHorizontalTiles, 1)));
        if (!worldmapLayout.expanded) {
            _backgroundFrmImage.unlock();
        }
    }
    if (!_backgroundFrmImage.isLocked()
        && !_backgroundFrmImage.lock(InterfaceFrameId::WorldMapDialogBox)) {
        return false;
    }

    wmUpdateViewportBounds();

    return true;
}

int worldmapGetWindow()
{
    return windowGetWindow(wmBkWin) != nullptr ? wmBkWin : -1;
}

static int wmQuickDestinationRow(int keyCode)
{
    if (keyCode >= KEY_CTRL_F1 && keyCode <= KEY_CTRL_F7) {
        return keyCode - KEY_CTRL_F1;
    }
    if (keyCode >= townListButtonEvent && keyCode < townListButtonEvent + worldmapLayout.visibleSlots()) {
        return keyCode - townListButtonEvent;
    }
    return -1;
}

static int wmTabsScrollLimit()
{
    // Preserve space for the skipped first tab and trailing artwork in WMTABS.
    constexpr int tabsArtworkPadding = 41;
    return std::max(0, wmGenData.tabsBackgroundFrmImage.getHeight() - (WM_TOWN_LIST_SLOT_HEIGHT * worldmapLayout.visibleSlots() + tabsArtworkPadding));
}

// CE: Safe city overlay drawing with proper bounds checking
static int wmInterfaceDrawCircleOverlaySafe(CityInfo* city, CitySizeDescription* citySizeDescription, unsigned char* dest, int xArg, int yArg)
{
    const int windowWidth = worldmapLayout.width();

    MessageListItem messageListItem;
    char name[CITY_NAME_SIZE];
    if (!wmTownNamesHidden) {
        if (wmAreaIsKnown(city->areaId)) {
            wmGetAreaName(city, name);
        } else {
            strncpy(name, getmsg(&wmMsgFile, &messageListItem, 1004), CITY_NAME_SIZE - 1);
            name[CITY_NAME_SIZE - 1] = '\0';
        }
    }

    // Basic dimensions
    int circleWidth = citySizeDescription->frmImage.getWidth();
    int circleHeight = citySizeDescription->frmImage.getHeight();
    int textWidth = wmTownNamesHidden ? 0 : fontGetStringWidth(name);
    int textHeight = wmTownNamesHidden ? 0 : fontGetLineHeight();
    const int spacing = 3;

    // 1. Relative Ideal Positions (Origin at 0,0 for circle's top-left)
    int xTextRel = (circleWidth - textWidth) / 2;
    int yTextRel = circleHeight + spacing;

    // 2. Content Bounding Box (Relative to circle's 0,0 origin)
    int contentMinXRel = std::min(0, xTextRel);
    int contentMaxXRel = std::max(circleWidth, xTextRel + textWidth);

    int contentActualWidth = contentMaxXRel - contentMinXRel;
    int contentActualHeight = circleHeight + (wmTownNamesHidden ? 0 : spacing + textHeight);

    // Viewport boundaries
    int viewportLeft = WM_VIEW_X;
    int viewportTop = WM_VIEW_Y;
    int viewportRight = WM_VIEW_X + worldmapLayout.viewWidth();
    int viewportBottom = WM_VIEW_Y + worldmapLayout.viewHeight();

    // Overall screen position for the content bounding box's top-left
    int screenContentBoxX = xArg + contentMinXRel;
    int screenContentBoxY = yArg; // yArg is for circle's top

    // Check if the entire content box is outside the viewport
    if (screenContentBoxX + contentActualWidth < viewportLeft || screenContentBoxX >= viewportRight || screenContentBoxY + contentActualHeight < viewportTop || screenContentBoxY >= viewportBottom) {
        return 0; // Completely outside viewport
    }

    // 3. Positioning Content Bounding Box within wmOverlayOffscreenBuf
    // This is the top-left of where our combined content will sit in the offscreen buffer.
    int bufferContentStartX = (WM_OVERLAY_BUFFER_SIZE - contentActualWidth) / 2;
    int bufferContentStartY = (WM_OVERLAY_BUFFER_SIZE - contentActualHeight) / 2;

    // Clear/prepare the offscreen buffer
    memset(wmOverlayOffscreenBuf, 0, WM_OVERLAY_BUFFER_SIZE * WM_OVERLAY_BUFFER_SIZE);

    // Copy background from main screen buffer to offscreen buffer
    // Determine the part of the screen that corresponds to our offscreen content area
    int bgCopySrcXOnScreen = screenContentBoxX;
    int bgCopySrcYOnScreen = screenContentBoxY;

    int bgCopyClippedSrcX = std::max(bgCopySrcXOnScreen, viewportLeft);
    int bgCopyClippedSrcY = std::max(bgCopySrcYOnScreen, viewportTop);

    int bgCopyClippedEndX = std::min(bgCopySrcXOnScreen + contentActualWidth, viewportRight);
    int bgCopyClippedEndY = std::min(bgCopySrcYOnScreen + contentActualHeight, viewportBottom);

    int bgFinalCopyWidth = bgCopyClippedEndX - bgCopyClippedSrcX;
    int bgFinalCopyHeight = bgCopyClippedEndY - bgCopyClippedSrcY;

    if (bgFinalCopyWidth > 0 && bgFinalCopyHeight > 0) {
        // Offset into the offscreen buffer where this background piece should go
        int bgDstXInBuffer = bufferContentStartX + (bgCopyClippedSrcX - bgCopySrcXOnScreen);
        int bgDstYInBuffer = bufferContentStartY + (bgCopyClippedSrcY - bgCopySrcYOnScreen);

        if (bgDstXInBuffer >= 0 && bgDstYInBuffer >= 0 && bgDstXInBuffer + bgFinalCopyWidth <= WM_OVERLAY_BUFFER_SIZE && bgDstYInBuffer + bgFinalCopyHeight <= WM_OVERLAY_BUFFER_SIZE) {

            blitBufferToBuffer(
                dest + bgCopyClippedSrcY * windowWidth + bgCopyClippedSrcX, // Source from main screen
                bgFinalCopyWidth,
                bgFinalCopyHeight,
                windowWidth,
                wmOverlayOffscreenBuf + bgDstYInBuffer * WM_OVERLAY_BUFFER_SIZE + bgDstXInBuffer, // Dest in offscreen
                WM_OVERLAY_BUFFER_SIZE);
        }
    }

    // 4. Absolute Drawing Coordinates within wmOverlayOffscreenBuf
    // (relative to top-left of wmOverlayOffscreenBuf)
    int circleDrawAbsX = bufferContentStartX - contentMinXRel;
    int circleDrawAbsY = bufferContentStartY; // since content_min_y_rel is 0

    int textDrawAbsX = bufferContentStartX - contentMinXRel + xTextRel;
    int textDrawAbsY = bufferContentStartY + yTextRel;

    // Draw circle onto offscreen buffer
    if (circleDrawAbsX >= 0 && circleDrawAbsY >= 0 && circleDrawAbsX + circleWidth <= WM_OVERLAY_BUFFER_SIZE && circleDrawAbsY + circleHeight <= WM_OVERLAY_BUFFER_SIZE) {
        _dark_translucent_trans_buf_to_buf(
            citySizeDescription->frmImage.getData(),
            circleWidth, circleHeight, circleWidth,
            wmOverlayOffscreenBuf,
            circleDrawAbsX, circleDrawAbsY,
            WM_OVERLAY_BUFFER_SIZE,
            0x10000, circleBlendTable, _commonGrayTable);
    }

    // Draw text onto offscreen buffer
    if (!wmTownNamesHidden && textDrawAbsX >= 0 && textDrawAbsY >= 0 && textDrawAbsX + textWidth <= WM_OVERLAY_BUFFER_SIZE && textDrawAbsY + textHeight <= WM_OVERLAY_BUFFER_SIZE) {
        fontDrawText(
            wmOverlayOffscreenBuf + textDrawAbsY * WM_OVERLAY_BUFFER_SIZE + textDrawAbsX,
            name, textWidth, WM_OVERLAY_BUFFER_SIZE,
            COLOR_GREEN | DRAW_TEXT_FLAG_SHADOWED);
    }

    // 5. Final Blit to Screen (dest buffer)
    // Source from offscreen buffer (top-left of our centered content)
    int finalBlitSrcXOffscreen = bufferContentStartX;
    int finalBlitSrcYOffscreen = bufferContentStartY;

    // Destination on screen (top-left of where content box should appear)
    int finalBlitDstXScreen = screenContentBoxX;
    int finalBlitDstYScreen = screenContentBoxY;

    // Clip the source region for blitting based on what's visible in the viewport
    // relative to the screen_content_box origin.
    int clippedFinalSrcXOffscreen = finalBlitSrcXOffscreen + std::max(0, viewportLeft - finalBlitDstXScreen);
    int clippedFinalSrcYOffscreen = finalBlitSrcYOffscreen + std::max(0, viewportTop - finalBlitDstYScreen);

    // Clipped destination on screen
    int clippedFinalDstXScreen = std::max(finalBlitDstXScreen, viewportLeft);
    int clippedFinalDstYScreen = std::max(finalBlitDstYScreen, viewportTop);

    // Calculate width and height of the actual region to blit
    int blitWidth = std::min(finalBlitDstXScreen + contentActualWidth, viewportRight) - clippedFinalDstXScreen;
    int blitHeight = std::min(finalBlitDstYScreen + contentActualHeight, viewportBottom) - clippedFinalDstYScreen;

    if (blitWidth > 0 && blitHeight > 0 && clippedFinalSrcXOffscreen >= 0 && clippedFinalSrcYOffscreen >= 0 && clippedFinalSrcXOffscreen + blitWidth <= WM_OVERLAY_BUFFER_SIZE && clippedFinalSrcYOffscreen + blitHeight <= WM_OVERLAY_BUFFER_SIZE && clippedFinalDstXScreen >= 0 && clippedFinalDstYScreen >= 0 && clippedFinalDstXScreen + blitWidth <= windowWidth && clippedFinalDstYScreen + blitHeight <= worldmapLayout.height()) {
        blitBufferToBuffer(
            wmOverlayOffscreenBuf + clippedFinalSrcYOffscreen * WM_OVERLAY_BUFFER_SIZE + clippedFinalSrcXOffscreen,
            blitWidth, blitHeight,
            WM_OVERLAY_BUFFER_SIZE,
            dest + clippedFinalDstYScreen * windowWidth + clippedFinalDstXScreen,
            windowWidth);
    }
    return 0;
}

static void wmInterfaceDrawTerrainInfo()
{
    if (!wmTerrainInfoIsVisible || !wmCursorIsVisible()) {
        return;
    }

    const char* text = wmGetHotspotText();
    if (text == nullptr) {
        return;
    }

    int textWidth = std::min(fontGetStringWidth(text), 200);
    int textX = WM_VIEW_X + wmGenData.worldPosX - wmWorldOffsetX - textWidth / 2;
    textX = std::clamp(textX, WM_VIEW_X, WM_VIEW_X + worldmapLayout.viewWidth() - textWidth);

    int textY = WM_VIEW_Y + wmGenData.worldPosY - wmWorldOffsetY - 17;
    textY = std::clamp(textY, WM_VIEW_Y, WM_VIEW_Y + worldmapLayout.viewHeight() - fontGetLineHeight());

    fontDrawText(
        wmBkWinBuf + worldmapLayout.width() * textY + textX,
        text,
        textWidth,
        worldmapLayout.width(),
        COLOR_GREEN | DRAW_TEXT_FLAG_SHADOWED);
}

static const char* wmGetHotspotText()
{
    if (wmGenData.currentAreaId != CITY_INVALID) {
        return wmGetTownTitle(wmGenData.currentAreaId);
    }

    return worldmapTerrainInfo ? wmGetCurrentTerrainName() : nullptr;
}

} // namespace fallout
