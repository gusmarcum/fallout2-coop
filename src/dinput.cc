#include "dinput.h"

#include "client_net.h"
#include "input_replay.h"
#include "svga.h"

#include "debug.h"
#include "settings.h"
#include "sfall_kb_helpers.h"
#include "svga.h"
#include "win32.h"

#include <utility>

namespace fallout {

static int gMouseWheelDeltaX = 0;
static int gMouseWheelDeltaY = 0;
static int mouseWindowMappingWindowWidth = 0;
static int mouseWindowMappingWindowHeight = 0;
static int mouseWindowMappingLogicalWidth = 0;
static int mouseWindowMappingLogicalHeight = 0;
static bool mouseRelativeMode = false;
static SDL_Point sampledMotion {};
static SDL_Point lastFocusedPosition { -1, -1 };
static unsigned int motionGeneration = 0;

static void mouseDeviceMapWindowToLogicalPosition(int* x, int* y);

// 0x4E0400
bool directInputInit()
{
    mouseDeviceRefreshWindowMapping();

    if (!mouseDeviceInit()) {
        debugPrint("directInputInit: mouseDeviceInit failed: %s\n", SDL_GetError());
        goto err;
    }

    if (!keyboardDeviceInit()) {
        goto err;
    }

    return true;

err:

    directInputFree();

    return false;
}

// 0x4E0478
void directInputFree()
{
}

static bool viewerWindowUnfocused()
{
    return clientViewerActive() && gSdlWindow != nullptr
        && (SDL_GetWindowFlags(gSdlWindow) & SDL_WINDOW_INPUT_FOCUS) == 0;
}

// Where the cursor of an unfocused viewer window stands: where it was when the window last
// had the focus, or the middle if it never had it.
static SDL_Point unfocusedPosition()
{
    if (lastFocusedPosition.x >= 0) {
        return lastFocusedPosition;
    }
    return { mouseWindowMappingLogicalWidth / 2, mouseWindowMappingLogicalHeight / 2 };
}

bool mouseDeviceUsesRelativeMode()
{
    // A recorded trace holds movements, whatever mode the window is in.
    return mouseRelativeMode || inputReplayIsReplaying();
}

// A headless run (SDL "dummy" video driver: golden probes, CI) cannot set a
// mouse mode and does not need one. Anything else failing is a real failure.
static bool mouseDeviceDriverIsHeadless()
{
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver != nullptr && SDL_strcmp(driver, "dummy") == 0;
}

unsigned int mouseDeviceMotionGeneration()
{
    return motionGeneration;
}

bool mouseDeviceInitMode()
{
    sampledMotion = {};
    ++motionGeneration;
    // "Relative mode" means cursor position is owned by the application, and we move based on mouse deltas
    // "Absolute mode" means cursor position is controlled by the OS, and we read it directly.
    // Mouse sensitivity settings can only apply in relative mode.

    bool wantsRelativeMode = gProgramIsActive && (screenIsExclusiveFullscreen() || settings.screen.mouse_lock);

    if (wantsRelativeMode) {
        if (SDL_SetRelativeMouseMode(SDL_TRUE) == 0) {
            mouseRelativeMode = true;
            return true;
        }
        // Headless: report success, but do not claim relative mode we do
        // not have. Absolute is the honest state and nothing reads a
        // pointer here anyway.
        mouseRelativeMode = false;
        return mouseDeviceDriverIsHeadless();
    }

    if (SDL_SetRelativeMouseMode(SDL_FALSE) != 0) {
        return mouseDeviceDriverIsHeadless();
    }

    mouseRelativeMode = false;
    mouseDeviceRefreshWindowMapping();
    return true;
}

// 0x4E04E8
bool mouseDeviceAcquire()
{
    return true;
}

// 0x4E0514
bool mouseDeviceUnacquire()
{
    return true;
}

// 0x4E053C
bool mouseDeviceGetData(MouseData* mouseState)
{
    // Phase 0: replayed traces bypass the physical device entirely.
    if (inputReplayOverrideMouse(mouseState)) {
        return true;
    }

    // CE: This function is sometimes called outside loops calling `get_input`
    // and subsequently `GNW95_process_message`, so mouse events might not be
    // handled by SDL yet.
    //
    // TODO: Move mouse events processing into `GNW95_process_message` and
    // update mouse position manually.
    SDL_PumpEvents();
    Uint32 buttons = mouseDeviceUsesRelativeMode()
        ? SDL_GetRelativeMouseState(&(mouseState->x), &(mouseState->y))
        : SDL_GetMouseState(&(mouseState->x), &(mouseState->y));
    if (!mouseDeviceUsesRelativeMode()) {
        mouseDeviceMapWindowToLogicalPosition(&(mouseState->x), &(mouseState->y));
    } else {
        const auto motion = std::exchange(sampledMotion, SDL_Point {});
        mouseState->x += motion.x;
        mouseState->y += motion.y;
    }
    mouseState->buttons[0] = (buttons & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
    mouseState->buttons[1] = (buttons & SDL_BUTTON(SDL_BUTTON_RIGHT)) != 0;
    mouseState->wheelX = gMouseWheelDeltaX;
    mouseState->wheelY = gMouseWheelDeltaY;

    gMouseWheelDeltaX = 0;
    gMouseWheelDeltaY = 0;

    // Viewer: relative-mode raw deltas arrive globally on Linux, so N viewer
    // processes on one desktop all track the same physical mouse. Only the
    // focused window may consume input; the read above still drained SDL's
    // accumulator, so no delta burst lands on refocus.
    if (viewerWindowUnfocused()) {
        if (mouseDeviceUsesRelativeMode()) {
            mouseState->x = 0;
            mouseState->y = 0;
        } else {
            // In a window these are a position, not a movement: 0, 0 would throw the
            // cursor into the top left corner and scroll the map for as long as another
            // window has the focus. It stays where it was.
            const SDL_Point held = unfocusedPosition();
            mouseState->x = held.x;
            mouseState->y = held.y;
        }
        mouseState->buttons[0] = false;
        mouseState->buttons[1] = false;
        mouseState->wheelX = 0;
        mouseState->wheelY = 0;
    } else if (!mouseDeviceUsesRelativeMode()) {
        lastFocusedPosition = { mouseState->x, mouseState->y };
    }

    inputReplayRecordMouse(mouseState);

    return true;
}

SDL_Point mouseDeviceSamplePosition()
{
    if (inputReplayIsReplaying()) {
        return sampledMotion; // the trace is applied at the update; nothing moves in between
    }

    SDL_Point point;
    if (mouseRelativeMode) {
        // Reading SDL's relative motion consumes it. Keep the sum for the update.
        SDL_GetRelativeMouseState(&point.x, &point.y);
        sampledMotion.x += point.x;
        sampledMotion.y += point.y;
        return sampledMotion;
    }

    SDL_GetMouseState(&point.x, &point.y);
    mouseDeviceMapWindowToLogicalPosition(&point.x, &point.y);
    if (viewerWindowUnfocused()) {
        return unfocusedPosition();
    }
    return point;
}

// 0x4E05A8
bool keyboardDeviceAcquire()
{
    return true;
}

// 0x4E05D4
bool keyboardDeviceUnacquire()
{
    return true;
}

// 0x4E05FC
bool keyboardDeviceReset()
{
    SDL_FlushEvents(SDL_KEYDOWN, SDL_TEXTINPUT);
    sfall_kb_clear_synthetic_key_events();
    return true;
}

// 0x4E0650
bool keyboardDeviceGetData(KeyboardData* keyboardData)
{
    return true;
}

// 0x4E070C
bool mouseDeviceInit()
{
    mouseDeviceRefreshWindowMapping();
    return mouseDeviceInitMode();
}

// 0x4E078C
void mouseDeviceFree()
{
}

// 0x4E07B8
bool keyboardDeviceInit()
{
    return true;
}

// 0x4E0874
void keyboardDeviceFree()
{
}

void handleMouseEvent(SDL_Event* event)
{
    // Mouse movement and buttons are accumulated in SDL itself and will be
    // processed later in `mouseDeviceGetData` via `SDL_GetRelativeMouseState`.

    if (event->type == SDL_MOUSEWHEEL) {
        gMouseWheelDeltaX += event->wheel.x;
        gMouseWheelDeltaY += event->wheel.y;
    }
}

static void mouseDeviceMapWindowToLogicalPosition(int* x, int* y)
{
    if (mouseWindowMappingWindowWidth <= 0 || mouseWindowMappingWindowHeight <= 0) {
        return;
    }

    *x = *x * mouseWindowMappingLogicalWidth / mouseWindowMappingWindowWidth;
    *y = *y * mouseWindowMappingLogicalHeight / mouseWindowMappingWindowHeight;
}

void mouseDeviceRefreshWindowMapping()
{
    // When mouse is in "absolute mode" and scaling is > 1, we need to transform screen coordinates to game coordinates.
    // Cache the window sizes so we have them available in mouseDeviceMapWindowToLogicalPosition.
    // Note: if we add letterboxing or other more complex scaling, we'll have to account for it here.
    mouseWindowMappingLogicalWidth = screenGetWidth();
    mouseWindowMappingLogicalHeight = screenGetHeight();

    if (gSdlWindow != nullptr) {
        SDL_GetWindowSize(gSdlWindow, &mouseWindowMappingWindowWidth, &mouseWindowMappingWindowHeight);
    } else {
        mouseWindowMappingWindowWidth = 0;
        mouseWindowMappingWindowHeight = 0;
    }
}

void mouseDeviceSetLogicalPosition(int x, int y)
{
    if (mouseDeviceUsesRelativeMode()
        || gSdlWindow == nullptr
        || mouseWindowMappingLogicalWidth <= 0
        || mouseWindowMappingLogicalHeight <= 0
        || mouseWindowMappingWindowWidth <= 0
        || mouseWindowMappingWindowHeight <= 0) {
        return;
    }

    int windowX = x * mouseWindowMappingWindowWidth / mouseWindowMappingLogicalWidth;
    int windowY = y * mouseWindowMappingWindowHeight / mouseWindowMappingLogicalHeight;
    SDL_WarpMouseInWindow(gSdlWindow, windowX, windowY);
}

} // namespace fallout
