#include "client_say.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "client_barter.h"
#include "client_dialog.h"
#include "client_net.h"
#include "client_trade.h"
#include "color.h"
#include "game.h"
#include "input.h"
#include "interface.h"
#include "kb.h"
#include "svga.h"
#include "text_font.h"
#include "window_manager.h"

namespace fallout {

// The log's own font and the chat channel's own colour, so what you type looks like
// what everyone is about to read (msg_channel.h kMsgChannelChat = white).
#define SAY_FONT (101) // == DISPLAY_MONITOR_FONT
static constexpr int kSayColorIndex = (31 << 10) | (31 << 5) | 31; // white
static constexpr int kSayPromptColorIndex = (0 << 10) | (31 << 5) | 0; // vanilla green

// Cap the draft well inside the server's 256-byte control-line buffer, with room
// for the "say " prefix and the terminator. Chat does not need more.
static constexpr int kMaxSayLength = 120;

static constexpr int kSayBoxHeight = 20;
static constexpr int kSayTextInsetX = 6;
static constexpr int kSayTextInsetY = 5;

static bool gSayActive = false;
static int gSayWindow = -1;
static char gSayBuffer[kMaxSayLength + 1];
static int gSayLength = 0;
static int gSayWindowY = 0;

// What was said while a screen covers the message log (a conversation, a trade, the travel
// map, the Pip-Boy, the character sheet): the last rows, at the top of the screen for a
// while. The log has them too, for afterwards.
struct HeardRow {
    std::string text;
    unsigned int at;
};
static constexpr int kHeardWidth = 640;
static constexpr size_t kHeardRows = 3;
static constexpr unsigned int kHeardMs = 12000;
static std::vector<HeardRow> gHeard;
static int gHeardWindow = -1;
static int gHeardWindowY = 0;
static bool gHeardChanged = false;
static unsigned int gSayTouchedAt = 0;

// A box the game closed swallows what the player is still typing for a moment, so the
// rest of a word is not read as hotkeys.
static constexpr unsigned int kSayGuardMs = 1000;
static constexpr unsigned int kSayIdleMs = 4000;
static bool gSayGuard = false;
static unsigned int gSayGuardAt = 0;

bool clientSayActive()
{
    return gSayActive;
}

// While the box is open it takes the keyboard from whatever screen is up: a trade, a
// travel map or a yes/no box that opens under a typing player gets none of the letters.
static bool sayKeyCapture(int keyCode)
{
    if (gSayActive) {
        clientSayHandleKey(keyCode);
        clientSayRender();
        return true;
    }

    if (gSayGuard && getTicksSince(gSayGuardAt) < kSayGuardMs) {
        return true;
    }

    gSayGuard = false;
    return false;
}

static void sayDestroyWindow()
{
    if (gSayWindow != -1) {
        windowDestroy(gSayWindow);
        gSayWindow = -1;
    }
}

static bool sayLogCovered()
{
    return clientDialogActive() || clientBarterActive() || clientTradeActive()
        || (GameMode::getCurrentGameMode() & (GameMode::kWorldmap | GameMode::kPipboy | GameMode::kEditor)) != 0;
}

void clientSayHeard(const char* line)
{
    int oldFont = fontGetCurrent();
    fontSetCurrent(SAY_FONT);

    int room = kHeardWidth - kSayTextInsetX * 2;
    std::string rest = line;
    while (!rest.empty()) {
        // As much as fits, up to a space where there is one.
        size_t fits = rest.size();
        while (fits > 1 && fontGetStringWidth(rest.substr(0, fits).c_str()) > room) {
            fits--;
        }
        if (fits < rest.size()) {
            size_t space = rest.rfind(' ', fits);
            if (space != std::string::npos && space > 0) {
                fits = space;
            }
        }
        gHeard.push_back({ rest.substr(0, fits), getTicks() });
        rest.erase(0, fits);
        rest.erase(0, rest.find_first_not_of(' ') == std::string::npos ? rest.size() : rest.find_first_not_of(' '));
    }
    fontSetCurrent(oldFont);

    if (gHeard.size() > kHeardRows) {
        gHeard.erase(gHeard.begin(), gHeard.end() - kHeardRows);
    }
    gHeardChanged = true;
}

static void sayHeardRender()
{
    while (!gHeard.empty() && getTicksSince(gHeard.front().at) >= kHeardMs) {
        gHeard.erase(gHeard.begin());
        gHeardChanged = true;
    }

    int y = gSayActive ? kSayBoxHeight : 0;
    bool wanted = !gHeard.empty() && sayLogCovered();
    if (gHeardWindow != -1 && (!wanted || gHeardChanged || y != gHeardWindowY)) {
        windowDestroy(gHeardWindow);
        gHeardWindow = -1;
    }
    gHeardChanged = false;
    if (!wanted || gHeardWindow != -1) {
        return;
    }

    int oldFont = fontGetCurrent();
    fontSetCurrent(SAY_FONT);
    int rowHeight = fontGetLineHeight() + 1;
    int height = rowHeight * static_cast<int>(gHeard.size()) + 6;
    gHeardWindowY = y;
    gHeardWindow = windowCreate((screenGetWidth() - kHeardWidth) / 2, y, kHeardWidth, height, _colorTable[0], WINDOW_MOVE_ON_TOP);
    if (gHeardWindow != -1) {
        windowFill(gHeardWindow, 0, 0, kHeardWidth, height, _colorTable[0]);
        for (size_t row = 0; row < gHeard.size(); row++) {
            windowDrawText(gHeardWindow, gHeard[row].text.c_str(), 0, kSayTextInsetX, 3 + rowHeight * static_cast<int>(row),
                _colorTable[kSayColorIndex] | DRAW_TEXT_FLAG_NONE);
        }
        windowRefresh(gHeardWindow);
    }
    fontSetCurrent(oldFont);
}

void clientSayOpen()
{
    if (gSayActive) {
        return;
    }
    gSayActive = true;
    gSayBuffer[0] = '\0';
    gSayLength = 0;
    gSayTouchedAt = getTicks();
    inputSetKeyCapture(sayKeyCapture);
}

void clientSayFightStarted()
{
    if (gSayActive && gSayLength == 0 && getTicksSince(gSayTouchedAt) >= kSayIdleMs) {
        clientSayCancel();
        gSayGuard = true;
        gSayGuardAt = getTicks();
    }
}

void clientSayCancel()
{
    // Idempotent on purpose: this is the force-close path (combat entry), called
    // without asking whether the box is even open.
    gSayActive = false;
    gSayBuffer[0] = '\0';
    gSayLength = 0;
    sayDestroyWindow();
}

bool clientSayHandleKey(int keyCode)
{
    if (!gSayActive) {
        return false;
    }

    gSayTouchedAt = getTicks();

    switch (keyCode) {
    case KEY_RETURN:
        if (gSayLength > 0) {
            clientViewerSay(gSayBuffer);
        }
        clientSayCancel();
        return true;
    case KEY_ESCAPE:
        clientSayCancel();
        return true;
    case KEY_BACKSPACE:
        if (gSayLength > 0) {
            gSayBuffer[--gSayLength] = '\0';
        }
        return true;
    default:
        break;
    }

    // Printable ASCII only. The engine's keycodes ARE the ASCII values for this
    // range (kb.h), so no translation is needed. Anything else — function keys,
    // arrows, the -1 idle frame — is swallowed rather than falling through to the
    // gameplay dispatch below us: while the box is open, typing "a" must not
    // toggle combat and "b" must not swap weapon hands.
    if (keyCode >= 32 && keyCode <= 126) {
        if (gSayLength < kMaxSayLength) {
            gSayBuffer[gSayLength++] = (char)keyCode;
            gSayBuffer[gSayLength] = '\0';
        }
        return true;
    }

    return true;
}

void clientSayRender()
{
    sayHeardRender();

    if (!gSayActive) {
        sayDestroyWindow(); // covers a cancel that came from anywhere but our own key path
        return;
    }

    // Sit directly above the interface bar, spanning the screen like the message
    // log it feeds. Placed from the live screen size so the hi-res modes are fine.
    int width = screenGetWidth();
    int x = 0;
    // Under a screen that covers the log, at the top: below are its answers and buttons.
    int y = screenGetHeight() - INTERFACE_BAR_HEIGHT - kSayBoxHeight;
    if (y < 0 || sayLogCovered()) {
        y = 0;
        width = kHeardWidth;
        x = (screenGetWidth() - width) / 2;
    }
    if (y != gSayWindowY) {
        sayDestroyWindow();
        gSayWindowY = y;
    }

    if (gSayWindow == -1) {
        gSayWindow = windowCreate(x, y, width, kSayBoxHeight, _colorTable[0],
            WINDOW_MOVE_ON_TOP);
        if (gSayWindow == -1) {
            // No window to type into — do not strand the player in a state that
            // eats every keypress.
            clientSayCancel();
            return;
        }
    }

    windowFill(gSayWindow, 0, 0, width, kSayBoxHeight, _colorTable[0]);

    int oldFont = fontGetCurrent();
    fontSetCurrent(SAY_FONT);

    windowDrawText(gSayWindow, "Say:", 0, kSayTextInsetX, kSayTextInsetY,
        _colorTable[kSayPromptColorIndex] | DRAW_TEXT_FLAG_NONE);
    int promptWidth = fontGetStringWidth("Say: ");

    // A blinking caret would need a clock; a static one is honest and cheap.
    char line[kMaxSayLength + 2];
    snprintf(line, sizeof(line), "%s_", gSayBuffer);
    // windowDrawText draws nothing at all when the text is too wide, so a long draft
    // shows its end, after dots for what is off to the left.
    int room = width - kSayTextInsetX * 2 - promptWidth;
    const char* tail = line;
    bool cut = fontGetStringWidth(line) > room;
    while (cut && *tail != '\0' && fontGetStringWidth(tail) > room - fontGetStringWidth("...")) {
        tail++;
    }
    char shown[kMaxSayLength + 5];
    snprintf(shown, sizeof(shown), "%s%s", cut ? "..." : "", tail);
    windowDrawText(gSayWindow, shown, 0, kSayTextInsetX + promptWidth, kSayTextInsetY,
        _colorTable[kSayColorIndex] | DRAW_TEXT_FLAG_NONE);

    fontSetCurrent(oldFont);
    windowRefresh(gSayWindow);
}

} // namespace fallout
