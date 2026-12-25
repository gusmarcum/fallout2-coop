#include "elevator.h"

#include <string.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <string_view>

#include <SDL.h>

#include "art.h"
#include "cycle.h"
#include "dbox.h"
#include "debug.h"
#include "draw.h"
#include "game_mouse.h"
#include "game_sound.h"
#include "geometry.h"
#include "input.h"
#include "interface.h"
#include "kb.h"
#include "map.h"
#include "pipboy.h"
#include "scheduler.h"
#include "scripts.h"
#include "settings.h"
#include "sfall_config.h"
#include "svga.h"
#include "touch.h"
#include "window_manager.h"
#include "worldmap.h"

namespace fallout {

// The maximum number of elevator levels.
#define ELEVATOR_LEVEL_MAX (4)

// Max number of elevators that can be loaded from elevators.ini. This limit is
// emposed by Sfall.
#define ELEVATORS_MAX 50

typedef enum ElevatorFrm {
    ELEVATOR_FRM_BUTTON_DOWN,
    ELEVATOR_FRM_BUTTON_UP,
    ELEVATOR_FRM_GAUGE,
    ELEVATOR_FRM_COUNT,
} ElevatorFrm;

typedef struct ElevatorBackground {
    InterfaceFrameId backgroundFrmId;
    InterfaceFrameId panelFrmId;
} ElevatorBackground;

static int elevatorWindowInit(int elevator);
static void elevatorWindowFree();
static int elevatorGetLevelFromKeyCode(int elevator, int keyCode);

// 0x43E950 grph_id_2
static constexpr InterfaceFrmId kElevatorFrmIds[ELEVATOR_FRM_COUNT] = {
    InterfaceFrameId::MapElevatorButtonIn,
    InterfaceFrameId::MapElevatorButtonOut,
    InterfaceFrameId::MapElevatorGaj000,
};

// 0x43E95C intotal
static constexpr std::array<ElevatorBackground, ELEVATORS_MAX> defaultElevatorBackgrounds = { {
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorMast1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMast1, InterfaceFrameId::MapElevatorMast2 },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::MapElevatorMil2 },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::MapElevatorMil3 },
    { InterfaceFrameId::MapElevatorVault, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::MapElevatorMil2 },
    { InterfaceFrameId::MapElevatorSierraBase, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorVault, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorVault, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorVault, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
} };

// NOTE: These values are also used as key bindings.
//
// 0x43EEFC keytable
static constexpr std::array<std::array<char, ELEVATOR_LEVEL_MAX>, ELEVATORS_MAX> defaultElevatorLevelLabels = { {
    { '1', '2', '3', '4' },
    { 'G', '1', '\0', '\0' },
    { '1', '2', '3', '\0' },
    { '3', '4', '\0', '\0' },
    { '1', '2', '3', '\0' },
    { '3', '4', '\0', '\0' },
    { '1', '2', '3', '\0' },
    { '3', '4', '6', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '3', '\0' },
    { '3', '4', '\0', '\0' },
    { '1', '2', '3', '4' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
} };

static auto gElevatorBackgrounds = defaultElevatorBackgrounds;
static auto gElevatorLevelLabels = defaultElevatorLevelLabels;

// 0x51862C sfxtable
static const char* gElevatorSoundEffects[ELEVATOR_LEVEL_MAX - 1][ELEVATOR_LEVEL_MAX] = {
    {
        "ELV1_1",
        "ELV1_1",
        "ERROR",
        "ERROR",
    },
    {
        "ELV1_2",
        "ELV1_2",
        "ELV1_1",
        "ERROR",
    },
    {
        "ELV1_3",
        "ELV1_3",
        "ELV2_3",
        "ELV1_1",
    },
};

// 0x570A54 elev_win
static int gElevatorWindow;

// 0x570A6C win_buf_2
static unsigned char* gElevatorWindowBuffer;

// 0x570A70 bk_enable_2
static bool gElevatorWindowIsoWasEnabled;

static FrmImage _elevatorFrmImages[ELEVATOR_FRM_COUNT];
static FrmImage _elevatorBackgroundFrmImage;
static FrmImage _elevatorPanelFrmImage;

static bool gElevatorWindowScriptsWereEnabled;

static float elevatorAdvanceGauge(float position, float target, float step)
{
    // Snap to the destination before drawing when the final step crosses it.
    return step < 0.0f ? std::max(position + step, target) : std::min(position + step, target);
}

// Presents elevator dialog for player to pick a desired level. Returns the button
// index, -1 when escaped, -2 when the screen could not open.
int elevatorPickLevel(int elevator, int startLevel)
{
    if (elevator < 0 || elevator >= ELEVATORS_MAX) {
        return -2;
    }

    if (elevatorLevelCount(elevator) < 2 || elevatorLevelCount(elevator) > ELEVATOR_LEVEL_MAX) {
        char message[80];
        snprintf(message, sizeof(message), "Elevator type %d not found.", elevator);
        const char* body = "Check configuration";
        showDialogBox(message, &body, 1, 192, 135, COLOR_AMBER, nullptr, COLOR_AMBER, DialogBoxOptions::Large);
        debugPrint("\nElevator select: invalid button count type=%d buttonCount=%d",
            elevator,
            elevatorLevelCount(elevator));
        return -2;
    }

    // SFALL
    if (elevatorWindowInit(elevator) == -1) {
        return -2;
    }

    touch_set_touchscreen_mode(true);

    int elevationValue = std::clamp(startLevel, 0, elevatorLevelCount(elevator) - 1);

    debugPrint("\n the start elev level %d\n", elevationValue);

    int gaugeSliceSize = (_elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth() * _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getHeight()) / 13;
    float gaugeUnitsPerLevel = 12.0f / (float)(elevatorLevelCount(elevator) - 1);
    blitBufferToBuffer(
        _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getData() + gaugeSliceSize * (int)((float)(elevationValue) * gaugeUnitsPerLevel),
        _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth(),
        _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getHeight() / 13,
        _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth(),
        gElevatorWindowBuffer + _elevatorBackgroundFrmImage.getWidth() * 41 + 121,
        _elevatorBackgroundFrmImage.getWidth());
    windowRefresh(gElevatorWindow);

    bool done = false;
    bool skipGauge = false;
    int keyCode;
    while (!done) {
        keyCode = inputGetInput();
        if (keyCode == KEY_ESCAPE) {
            skipGauge = true;
            done = true;
        }

        if (keyCode >= 500 && keyCode < 500 + elevatorLevelCount(elevator)) {
            done = true;
        }

        if (keyCode > 0 && keyCode < 500) {
            int level = elevatorGetLevelFromKeyCode(elevator, keyCode);
            if (level != 0) {
                keyCode = 500 + level - 1;
                done = true;
            }
        }

        scheduler.finishUpdate();
    }

    if (!skipGauge) {
        keyCode -= 500;

        if (elevationValue != keyCode) {
            float levelStep = (float)(elevatorLevelCount(elevator) - 1) / 12.0f;

            const auto delay = static_cast<unsigned int>(std::max(static_cast<int>(levelStep * 276.92307f / settings.ui.anim_speed), 1));

            if (keyCode < elevationValue) {
                levelStep = -levelStep;
            }

            int numberOfLevelsTravelled = keyCode - elevationValue;
            if (numberOfLevelsTravelled < 0) {
                numberOfLevelsTravelled = -numberOfLevelsTravelled;
            }

            soundPlayFile(gElevatorSoundEffects[elevatorLevelCount(elevator) - 2][numberOfLevelsTravelled]);

            float targetGaugePosition = (float)keyCode * gaugeUnitsPerLevel;
            float currentGaugePosition = (float)(elevationValue) * gaugeUnitsPerLevel;
            do {
                unsigned int tick = getTicks();
                currentGaugePosition = elevatorAdvanceGauge(currentGaugePosition, targetGaugePosition, levelStep);
                blitBufferToBuffer(
                    _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getData() + gaugeSliceSize * (int)currentGaugePosition,
                    _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth(),
                    _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getHeight() / 13,
                    _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth(),
                    gElevatorWindowBuffer + _elevatorBackgroundFrmImage.getWidth() * 41 + 121,
                    _elevatorBackgroundFrmImage.getWidth());

                windowRefresh(gElevatorWindow);

                _GNW95_process_message();
                const auto elapsed = getTicks() - tick;
                if (elapsed < delay) {
                    scheduler.presentFor(std::chrono::milliseconds(delay - elapsed));
                }
                _GNW95_process_message();

                scheduler.finishUpdate();
            } while (currentGaugePosition != targetGaugePosition);

            inputPauseForTocks(200);
        }
    }

    elevatorWindowFree();
    touch_set_touchscreen_mode(false);

    if (skipGauge || keyCode < 0 || keyCode >= elevatorLevelCount(elevator)) {
        return -1;
    }

    return keyCode;
}

// 0x43EF5C elevator_select
int elevatorSelectLevel(int elevator, int* mapPtr, int* elevationPtr, int* tilePtr)
{
    int startLevel = 0;
    if (elevator >= 0 && elevator < ELEVATORS_MAX) {
        startLevel = elevatorResolveStartLevel(elevator, *mapPtr, *elevationPtr);
    }

    int level = elevatorPickLevel(elevator, startLevel);
    if (level == -2) {
        return -1;
    }

    // Escape takes the exit on the current floor, when there is one.
    if (level < 0) {
        level = elevatorFindExitLevel(elevator, *mapPtr, gElevation);
    }

    if (level >= 0) {
        elevatorResolveDestination(elevator, level, mapPtr, elevationPtr, tilePtr);
    }

    return 0;
}

// 0x43F324 elevator_start
static int elevatorWindowInit(int elevator)
{
    gElevatorWindowIsoWasEnabled = isoDisable();
    colorCycleDisable();

    gameMouseSetCursor(MOUSE_CURSOR_ARROW);
    gameMouseObjectsHide();

    gameMouseSetCursor(MOUSE_CURSOR_ARROW);
    gElevatorWindowScriptsWereEnabled = scriptsAreEnabled();
    scriptsDisable();

    int index;
    for (index = 0; index < ELEVATOR_FRM_COUNT; index++) {
        if (!_elevatorFrmImages[index].lock(kElevatorFrmIds[index])) {
            break;
        }
    }

    if (index != ELEVATOR_FRM_COUNT) {
        for (int reversedIndex = index - 1; reversedIndex >= 0; reversedIndex--) {
            _elevatorFrmImages[reversedIndex].unlock();
        }

        if (gElevatorWindowIsoWasEnabled) {
            isoEnable();
        }

        colorCycleEnable();
        gameMouseSetCursor(MOUSE_CURSOR_ARROW);
        return -1;
    }

    const ElevatorBackground* elevatorBackground = &(gElevatorBackgrounds[elevator]);
    bool backgroundsLoaded = true;

    const InterfaceFrmId backgroundFrmId = elevatorBackground->backgroundFrmId;
    if (_elevatorBackgroundFrmImage.lock(backgroundFrmId)) {
        if (elevatorBackground->panelFrmId != InterfaceFrameId::Invalid) {
            const InterfaceFrmId panelFrmId = elevatorBackground->panelFrmId;
            if (!_elevatorPanelFrmImage.lock(panelFrmId)) {
                backgroundsLoaded = false;
            }
        }
    } else {
        backgroundsLoaded = false;
    }

    if (!backgroundsLoaded) {
        _elevatorBackgroundFrmImage.unlock();
        _elevatorPanelFrmImage.unlock();

        for (int index = 0; index < ELEVATOR_FRM_COUNT; index++) {
            _elevatorFrmImages[index].unlock();
        }

        if (gElevatorWindowIsoWasEnabled) {
            isoEnable();
        }

        colorCycleEnable();
        gameMouseSetCursor(MOUSE_CURSOR_ARROW);
        return -1;
    }

    int elevatorWindowX = (screenGetWidth() - _elevatorBackgroundFrmImage.getWidth()) / 2;
    int elevatorWindowY = (screenGetHeight() - INTERFACE_BAR_HEIGHT - 1 - _elevatorBackgroundFrmImage.getHeight()) / 2;
    gElevatorWindow = windowCreate(
        elevatorWindowX,
        elevatorWindowY,
        _elevatorBackgroundFrmImage.getWidth(),
        _elevatorBackgroundFrmImage.getHeight(),
        static_cast<ColorWithFlags>(256),
        WINDOW_MODAL | WINDOW_DONT_MOVE_TOP);
    if (gElevatorWindow == -1) {
        _elevatorBackgroundFrmImage.unlock();
        _elevatorPanelFrmImage.unlock();

        for (int index = 0; index < ELEVATOR_FRM_COUNT; index++) {
            _elevatorFrmImages[index].unlock();
        }

        if (gElevatorWindowIsoWasEnabled) {
            isoEnable();
        }

        colorCycleEnable();
        gameMouseSetCursor(MOUSE_CURSOR_ARROW);
        return -1;
    }

    gElevatorWindowBuffer = windowGetBuffer(gElevatorWindow);
    memcpy(gElevatorWindowBuffer, _elevatorBackgroundFrmImage.getData(), static_cast<size_t>(_elevatorBackgroundFrmImage.getWidth()) * _elevatorBackgroundFrmImage.getHeight());

    if (_elevatorPanelFrmImage.isLocked()) {
        blitBufferToBuffer(_elevatorPanelFrmImage.getData(),
            _elevatorPanelFrmImage.getWidth(),
            _elevatorPanelFrmImage.getHeight(),
            _elevatorPanelFrmImage.getWidth(),
            gElevatorWindowBuffer + static_cast<size_t>(_elevatorBackgroundFrmImage.getWidth()) * (_elevatorBackgroundFrmImage.getHeight() - _elevatorPanelFrmImage.getHeight()),
            _elevatorBackgroundFrmImage.getWidth());
    }

    int y = 40;
    for (int level = 0; level < elevatorLevelCount(elevator); level++) {
        int btn = buttonCreate(gElevatorWindow,
            13,
            y,
            _elevatorFrmImages[ELEVATOR_FRM_BUTTON_DOWN].getWidth(),
            _elevatorFrmImages[ELEVATOR_FRM_BUTTON_DOWN].getHeight(),
            -1,
            -1,
            -1,
            500 + level,
            _elevatorFrmImages[ELEVATOR_FRM_BUTTON_UP].getData(),
            _elevatorFrmImages[ELEVATOR_FRM_BUTTON_DOWN].getData(),
            nullptr,
            BUTTON_FLAG_TRANSPARENT);
        if (btn != -1) {
            buttonSetCallbacks(btn, _gsound_red_butt_press, nullptr);
        }
        y += 60;
    }

    return 0;
}

// 0x43F6D0 elevator_end
static void elevatorWindowFree()
{
    windowDestroy(gElevatorWindow);

    _elevatorBackgroundFrmImage.unlock();
    _elevatorPanelFrmImage.unlock();

    for (int index = 0; index < ELEVATOR_FRM_COUNT; index++) {
        _elevatorFrmImages[index].unlock();
    }

    // Only if they were on: a co-op viewer runs with scripts off, and turning them on
    // here ran NPC scripts locally until the next load (bugs/029).
    if (gElevatorWindowScriptsWereEnabled) {
        scriptsEnable();
    }

    if (gElevatorWindowIsoWasEnabled) {
        isoEnable();
    }

    colorCycleEnable();

    gameMouseSetCursor(MOUSE_CURSOR_ARROW);
}

// 0x43F73C Check4Keys
static int elevatorGetLevelFromKeyCode(int elevator, int keyCode)
{
    if (keyCode <= KEY_SPACE || keyCode > KEY_TILDE) {
        return 0;
    }

    int shortcut = SDL_toupper(keyCode);
    for (int index = 0; index < ELEVATOR_LEVEL_MAX; index++) {
        char c = gElevatorLevelLabels[elevator][index];
        if (c == '\0') {
            break;
        }

        if (c == shortcut) {
            return index + 1;
        }
    }
    return 0;
}

static void elevatorLoadButtonKeys(Config* config, const char* section, int buttonCount, std::array<char, ELEVATOR_LEVEL_MAX>& labels)
{
    char* value;
    if (!configGetString(config, section, "ButtonKeys", &value)) {
        return;
    }

    std::string_view keys(value);
    int keyCount = keys.empty() ? 0 : 1 + static_cast<int>(std::count(keys.begin(), keys.end(), ','));
    if (keyCount != buttonCount) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
            "Elevator [%s]: ignoring ButtonKeys with %d entries, expected %d for the configured levels.",
            section, keyCount, buttonCount);
        return;
    }

    std::array<char, ELEVATOR_LEVEL_MAX> shortcuts {};
    for (int index = 0; index < keyCount; index++) {
        auto comma = keys.find(',');
        auto key = keys.substr(0, comma);
        keys.remove_prefix(comma == std::string_view::npos ? keys.size() : comma + 1);

        auto first = key.find_first_not_of(" \t");
        if (first == std::string_view::npos || first != key.find_last_not_of(" \t")
            || key[first] <= KEY_SPACE || key[first] > KEY_TILDE) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                "Elevator [%s]: ignoring ButtonKeys because each button needs a printable character.",
                section);
            return;
        }

        char shortcut = static_cast<char>(SDL_toupper(key[first]));
        if (std::find(shortcuts.begin(), shortcuts.begin() + index, shortcut) != shortcuts.begin() + index) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                "Elevator [%s]: ignoring ButtonKeys because '%c' is assigned to more than one button.",
                section, shortcut);
            return;
        }
        shortcuts[index] = shortcut;
    }
    labels = shortcuts;
}

static void elevatorsLoadConfig(Config* elevatorsConfig)
{
    gElevatorBackgrounds = defaultElevatorBackgrounds;
    gElevatorLevelLabels = defaultElevatorLevelLabels;
    if (elevatorsConfig == nullptr) {
        return;
    }

    auto configuredBackgrounds = defaultElevatorBackgrounds;
    auto configuredLevelLabels = defaultElevatorLevelLabels;
    char sectionKey[4];
    int imageTypes[ELEVATORS_MAX];
    for (int index = 0; index < ELEVATORS_MAX; index++) {
        snprintf(sectionKey, sizeof(sectionKey), "%d", index);

        int type = index < ELEVATOR_COUNT ? index : 0;
        configGetInt(elevatorsConfig, sectionKey, "Image", &type);
        type = std::clamp(type, 0, ELEVATORS_MAX - 1);
        imageTypes[index] = type;

        if (index >= ELEVATOR_COUNT) {
            elevatorLoadButtonKeys(elevatorsConfig, sectionKey, elevatorConfiguredLevelCount(index), configuredLevelLabels[index]);
        }

        configGetEnum<InterfaceFrameId>(elevatorsConfig, sectionKey, "MainFrm", &(configuredBackgrounds[index].backgroundFrmId));
        configGetEnum<InterfaceFrameId>(elevatorsConfig, sectionKey, "ButtonsFrm", &(configuredBackgrounds[index].panelFrmId));
    }

    // Resolve Image from definitions, without following the target's Image.
    for (int index = 0; index < ELEVATORS_MAX; index++) {
        int type = imageTypes[index];
        gElevatorBackgrounds[index] = configuredBackgrounds[type];
        gElevatorLevelLabels[index] = configuredLevelLabels[type];
    }
}

void elevatorsInit()
{
    elevatorsDataInit();

    char* elevatorsFileName = nullptr;
    configGetString(&gSfallConfig, SFALL_CONFIG_MISC_KEY, SFALL_CONFIG_ELEVATORS_FILE_KEY, &elevatorsFileName);
    if (elevatorsFileName == nullptr || *elevatorsFileName == '\0') {
        debugPrint("\nElevators init: no ElevatorsFile configured, custom elevators disabled");
        elevatorsLoadConfig(nullptr);
        return;
    }

    ScopedConfig elevatorsConfig(elevatorsFileName, false);
    if (!elevatorsConfig) {
        debugPrint("\nElevators init: failed to load %s", elevatorsFileName);
        elevatorsLoadConfig(nullptr);
        return;
    }

    elevatorsLoadConfig(elevatorsConfig.get());
}

} // namespace fallout
