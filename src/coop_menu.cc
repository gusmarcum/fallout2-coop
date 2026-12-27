#include "coop_menu.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include <SDL.h>

#include "art.h"
#include "color.h"
#include "coop_data.h"
#include "coop_launch.h"
#include "db.h"
#include "dbox.h"
#include "debug.h"
#include "game.h"
#include "game_sound.h"
#include "input.h"
#include "kb.h"
#include "mainmenu.h"
#include "map.h"
#include "message.h"
#include "worldmap.h"
#include "mouse.h"
#include "platform_compat.h"
#include "preferences.h"
#include "savegame.h"
#include "scheduler.h"
#include "settings.h"
#include "svga.h"
#include "text_font.h"
#include "window_manager.h"
#include "wire_defs.h" // kCoopRelease

namespace fallout {

static const char kJoinSettingsPath[] = "join-settings.cmd";
static const char kHostSettingsPath[] = "coop-menu.cfg";
static const char kServerLogPath[] = "coop-server.log";

constexpr int kQuickSaveSlot = 16;
constexpr int kFirstAutoSaveSlot = 11;

constexpr int kPreviewWidth = 224;
constexpr int kPreviewHeight = 133;
constexpr int kPreviewOffset = 131;

static bool gActive = false;
static bool gCloseRequested = false;
static CoopHostSettings gHostSettings;

// The texts, English here and translatable in ce.msg.
static const char* text(int number, const char* english)
{
    static MessageListItem item;
    item.num = number;
    if (messageListGetItem(&gCeMessageList, &item) && item.text != nullptr && item.text[0] != '\0') {
        return item.text;
    }
    return english;
}

void coopMenuDecide(int argc, char** argv)
{
    gActive = false;
    if (getenv("F2_CLIENT_CONNECT") != nullptr || getenv("F2_HEADLESS_PROBE") != nullptr) {
        return;
    }
    for (int index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--single") == 0 || strncmp(argv[index], "--dev-", 6) == 0) {
            return;
        }
    }
    gActive = coopServerProgramPresent();
}

bool coopMenuActive()
{
    return gActive;
}

const char* coopMenuVersion()
{
    static char version[64];
    snprintf(version, sizeof(version), "FALLOUT 2 CO-OP %s", kCoopRelease);
    return version;
}

const char* coopMenuAuthor()
{
    return "GUS MARCUM";
}

const char* coopMenuHostLabel()
{
    return text(2000, "HOST GAME");
}

const char* coopMenuJoinLabel()
{
    return text(2001, "JOIN GAME");
}

const char* coopMenuPictureName()
{
    if (!gActive) {
        return nullptr;
    }
    const std::string game = coopDataName();
    if (game.compare(0, 15, "plain Fallout 2") != 0 && game.compare(0, 19, "Restoration Project") != 0) {
        return nullptr;
    }
    return screenGetWidth() * 10 >= screenGetHeight() * 15 ? "coopmenw.png" : "coopmenu.png";
}

// ---------------------------------------------------------------------------
// The picture
// ---------------------------------------------------------------------------

void coopMenuDrawPicture(ConstBuffer2D picture, Buffer2D dest, int x, int y, int width, int height)
{
    if (picture.data == nullptr || width <= 0 || height <= 0) {
        return;
    }

    // The palette's few purples look like stains in an orange sky, and its last
    // entries are the ones the game animates.
    std::vector<int> usable;
    int palette[256][3];
    for (int index = 0; index < 256; index++) {
        for (int channel = 0; channel < 3; channel++) {
            palette[index][channel] = _cmap[index * 3 + channel] * 255 / 63;
        }
        const int red = palette[index][0];
        const int green = palette[index][1];
        const int blue = palette[index][2];
        const bool purple = blue > green + 6 && red > green + 6 && blue * 100 > red * 45;
        if (index > 0 && index < 229 && !purple) {
            usable.push_back(index);
        }
    }
    std::vector<short> nearest(32 * 32 * 32, -1);
    const auto colorFor = [&](int red, int green, int blue) {
        short& entry = nearest[(red >> 3) << 10 | (green >> 3) << 5 | (blue >> 3)];
        if (entry < 0) {
            int best = 0x7FFFFFFF;
            for (int index : usable) {
                const int dr = palette[index][0] - red;
                const int dg = palette[index][1] - green;
                const int db = palette[index][2] - blue;
                const int distance = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                if (distance < best) {
                    best = distance;
                    entry = static_cast<short>(index);
                }
            }
        }
        return static_cast<int>(entry);
    };

    // What rounding to a palette color loses is handed on to the neighbors.
    std::vector<int> error((width + 2) * 3, 0);
    std::vector<int> nextError((width + 2) * 3, 0);
    for (int row = 0; row < height; row++) {
        const int top = row * picture.height / height;
        const int bottom = std::max(top + 1, (row + 1) * picture.height / height);
        std::fill(nextError.begin(), nextError.end(), 0);
        for (int column = 0; column < width; column++) {
            const int left = column * picture.width / width;
            const int right = std::max(left + 1, (column + 1) * picture.width / width);
            int sum[3] = { 0, 0, 0 };
            for (int sourceY = top; sourceY < bottom; sourceY++) {
                for (int sourceX = left; sourceX < right; sourceX++) {
                    const int* color = palette[picture.data[sourceY * picture.width + sourceX]];
                    sum[0] += color[0];
                    sum[1] += color[1];
                    sum[2] += color[2];
                }
            }
            const int count = (bottom - top) * (right - left);
            int wanted[3];
            for (int channel = 0; channel < 3; channel++) {
                wanted[channel] = std::clamp(sum[channel] / count + error[(column + 1) * 3 + channel] / 16, 0, 255);
            }
            const int index = colorFor(wanted[0], wanted[1], wanted[2]);
            for (int channel = 0; channel < 3; channel++) {
                const int rest = wanted[channel] - palette[index][channel];
                error[(column + 2) * 3 + channel] += rest * 7;
                nextError[column * 3 + channel] += rest * 3;
                nextError[(column + 1) * 3 + channel] += rest * 5;
                nextError[(column + 2) * 3 + channel] += rest;
            }
            if (x + column >= 0 && x + column < dest.width && y + row >= 0 && y + row < dest.height) {
                dest.data[(y + row) * dest.width + x + column] = static_cast<unsigned char>(index);
            }
        }
        std::swap(error, nextError);
    }
}

// ---------------------------------------------------------------------------
// The server
// ---------------------------------------------------------------------------

static CoopProcess gServer;
static CoopConsole gConsole;
static CoopServerInfo gInfo;
static CoopServerInfo gIncomingInfo;
static bool gHaveInfo = false;
static bool gInfoAsked = false;
static bool gLookingForServer = false; // at start: is one running already?
static bool gFoundServer = false; // it was, so there is no process to watch
static int gServerPort = kCoopDefaultPort;
static unsigned int gInfoTime = 0;
static unsigned int gConnectTime = 0;
static std::string gCommandAnswer;
static std::deque<std::string> gEvents;

static int consolePort()
{
    return gServerPort + 1;
}

static void addEvent(const std::string& event)
{
    time_t now = time(nullptr);
    char clock[16];
    strftime(clock, sizeof(clock), "%H:%M", localtime(&now));
    gEvents.push_back(std::string(clock) + "  " + event);
    while (gEvents.size() > 8) {
        gEvents.pop_front();
    }
}

static const CoopServerPlayer* playerIn(const CoopServerInfo& info, const std::string& name)
{
    for (const CoopServerPlayer& player : info.players) {
        if (player.name == name) {
            return &player;
        }
    }
    return nullptr;
}

static void noteChanges(const CoopServerInfo& before, const CoopServerInfo& after)
{
    char line[128];
    for (const CoopServerPlayer& player : after.players) {
        const CoopServerPlayer* old = playerIn(before, player.name);
        const bool was = old != nullptr && old->online;
        if (player.online && !was) {
            snprintf(line, sizeof(line), text(2002, "%s joined"), player.name.c_str());
            addEvent(line);
        } else if (!player.online && was) {
            snprintf(line, sizeof(line), text(2003, "%s left"), player.name.c_str());
            addEvent(line);
        }
        if (old != nullptr && player.level > old->level && old->level > 0) {
            snprintf(line, sizeof(line), text(2004, "%s is level %d now"), player.name.c_str(), player.level);
            addEvent(line);
        }
    }
    for (const CoopServerPlayer& player : before.players) {
        // Not in the save that was loaded.
        if (player.online && playerIn(after, player.name) == nullptr) {
            snprintf(line, sizeof(line), text(2003, "%s left"), player.name.c_str());
            addEvent(line);
        }
    }
    if (!after.place.empty() && !before.place.empty() && after.place != before.place) {
        snprintf(line, sizeof(line), text(2005, "The party is in %s"), after.place.c_str());
        addEvent(line);
    }
}

bool coopMenuServerRunning()
{
    return gFoundServer || gServer.running();
}

static void forgetServer()
{
    gConsole.close();
    gFoundServer = false;
    gLookingForServer = false;
    gHaveInfo = false;
    gInfoAsked = false;
    gInfo = CoopServerInfo();
    gIncomingInfo = CoopServerInfo();
}

// Runs in every loop of the menu, as a ticker.
static void serverTick()
{
    const unsigned int now = SDL_GetTicks();

    if (gConsole.closed()) {
        if (gFoundServer) {
            forgetServer();
            return;
        }
        gInfoAsked = false;
        if (gLookingForServer) {
            gLookingForServer = false; // nobody there
        } else if (gServer.started() && now - gConnectTime >= 500) {
            gConnectTime = now;
            gConsole.open(consolePort());
        }
    }

    if (gConsole.connected() && !gInfoAsked && (!gHaveInfo || now - gInfoTime >= 2000)) {
        gConsole.send("info");
        gInfoAsked = true;
        gInfoTime = now;
    }

    std::string line;
    while (gConsole.poll(line)) {
        if (line.compare(0, 5, "save:") == 0 || line.compare(0, 5, "load:") == 0 || line.compare(0, 6, "nobody") == 0) {
            gCommandAnswer = line;
        } else if (coopServerInfoLine(gIncomingInfo, line)) {
            if (gIncomingInfo.folder != coopFolder()) {
                // The world of another game folder on this computer. Hands off.
                gConsole.close();
                gInfoAsked = false;
                break;
            }
            if (gHaveInfo) {
                noteChanges(gInfo, gIncomingInfo);
            }
            gInfo = gIncomingInfo;
            gHaveInfo = true;
            gInfoAsked = false;
            if (gLookingForServer) {
                gLookingForServer = false;
                gFoundServer = true;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

constexpr int kFontText = 101;
constexpr int kFontLabel = 103;
constexpr int kFontTitle = 104;

enum {
    kKeyDone = 500,
    kKeyBack = 501,
    kKeyList = 502,
    kKeyUp = 503,
    kKeyDown = 504,
    kKeyRow = 520, // and up, one for each row of buttons
    kKeyField = 540, // and up, one for each field
};

// A window over the middle of the menu.
class MenuWindow {
public:
    MenuWindow(int width, int height)
        : _width(width)
        , _height(height)
    {
        _window = windowCreate((screenGetWidth() - width) / 2, (screenGetHeight() - height) / 2, width, height,
            static_cast<ColorWithFlags>(256), WINDOW_MODAL | WINDOW_MOVE_ON_TOP);
        _buttonUp.lock(InterfaceFrameId::LittleRedButtonUp);
        _buttonDown.lock(InterfaceFrameId::LittleRedButtonDown);
        // The main menu hides the pointer when it hands over.
        _pointerWasHidden = cursorIsHidden();
        if (_pointerWasHidden) {
            mouseShowCursor();
        }
    }

    ~MenuWindow()
    {
        if (_pointerWasHidden) {
            mouseHideCursor();
        }
        if (_window != -1) {
            windowDestroy(_window);
        }
    }

    MenuWindow(const MenuWindow&) = delete;
    MenuWindow& operator=(const MenuWindow&) = delete;

    bool ok() const { return _window != -1; }
    int id() const { return _window; }
    Buffer2D buffer() { return Buffer2D(windowGetBuffer(_window), _width, _height); }

    void show()
    {
        windowRefresh(_window);
        mainMenuShowSubscreen(true);
    }

    void refresh() { windowRefresh(_window); }

    void picture(const char* name, int x, int y, int width, int height, bool smooth = false)
    {
        FrmImage image;
        if (image.lock(InterfaceFrmId(name))) {
            if (smooth) {
                coopMenuDrawPicture(image.getBuffer(), buffer(), x, y, width, height);
            } else {
                blitBuffer2DScaledTrans(image.getBuffer(), buffer(), x, y, width, height);
            }
        }
    }

    // The metal plate the menu's panels are made of.
    void plate()
    {
        FrmImage image;
        if (image.lock(InterfaceFrmId("HR_OPTIONS_BG.FRM")) || image.lock(InterfaceFrmId("OPBASE.FRM"))) {
            blitBuffer2DScaled(image.getBuffer(), buffer(), 0, 0, _width, _height);
        }
    }

    int textWidth(int font, const std::string& line) const
    {
        ScopedFont scoped(font);
        return fontGetStringWidth(line.c_str());
    }

    void write(int font, int x, int y, const std::string& line, Color color, int maxWidth = 0)
    {
        ScopedFont scoped(font);
        std::string shown = line;
        const int room = maxWidth > 0 ? maxWidth : _width - x;
        while (!shown.empty() && fontGetStringWidth(shown.c_str()) > room) {
            shown.pop_back();
        }
        if (y >= 0 && y + fontGetLineHeight() <= _height) {
            fontDrawText(windowGetBuffer(_window) + _width * y + x, shown.c_str(), room, _width, color);
        }
    }

    void writeCentered(int font, int y, const std::string& line, Color color)
    {
        write(font, std::max(0, (_width - textWidth(font, line)) / 2), y, line, color);
    }

    // The game's name box, stretched in the middle.
    void box(int x, int y, int width, int height)
    {
        FrmImage image;
        if (!image.lock(InterfaceFrameId::CharacterEditorNameBox)) {
            return;
        }
        const int edge = 6;
        const int from = image.getWidth();
        const int tall = image.getHeight();
        blitBuffer2DScaledTrans(image.getBuffer(), 0, 0, edge, tall, buffer(), x, y, edge, height);
        blitBuffer2DScaledTrans(image.getBuffer(), edge, 0, from - 2 * edge, tall, buffer(), x + edge, y, width - 2 * edge, height);
        blitBuffer2DScaledTrans(image.getBuffer(), from - edge, 0, edge, tall, buffer(), x + width - edge, y, edge, height);
    }

    void redButton(int x, int y, int key, const std::string& label, Color color)
    {
        const int button = buttonCreate(_window, x, y, _buttonDown.getWidth(), _buttonDown.getHeight(), -1, -1, -1, key,
            _buttonUp.getData(), _buttonDown.getData(), nullptr, BUTTON_FLAG_TRANSPARENT);
        if (button != -1) {
            buttonSetCallbacks(button, _gsound_red_butt_press, _gsound_red_butt_release);
        }
        if (!label.empty()) {
            write(kFontLabel, x + 21, y - 1, label, color);
            // The words work like the button.
            area(x + _buttonDown.getWidth(), y - 2, 21 + textWidth(kFontLabel, label) - _buttonDown.getWidth(), 18, key);
        }
    }

    void area(int x, int y, int width, int height, int key)
    {
        buttonCreate(_window, x, y, width, height, -1, -1, -1, key, nullptr, nullptr, nullptr, BUTTON_FLAG_TRANSPARENT);
    }

    void mouse(int* x, int* y) { mouseGetPositionInWindow(_window, x, y); }

private:
    int _window = -1;
    bool _pointerWasHidden = false;
    int _width;
    int _height;
    FrmImage _buttonUp;
    FrmImage _buttonDown;
};

static bool wantsOut()
{
    return gCloseRequested || _game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE;
}

static std::vector<std::string> wrapped(const std::string& message, int width)
{
    ScopedFont scoped(kFontText);
    std::vector<std::string> lines;
    std::string line;
    size_t at = 0;
    while (at < message.size()) {
        size_t end = message.find(' ', at);
        if (end == std::string::npos) {
            end = message.size();
        }
        const std::string word = message.substr(at, end - at);
        const std::string longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && fontGetStringWidth(longer.c_str()) > width) {
            lines.push_back(line);
            line = word;
        } else {
            line = longer;
        }
        at = end + 1;
    }
    if (!line.empty()) {
        lines.push_back(line);
    }
    return lines;
}

static bool messageBox(const char* title, const std::string& message, bool question)
{
    ScopedFont scoped(kFontText);
    const std::vector<std::string> lines = wrapped(message, 232);
    std::vector<const char*> body;
    for (const std::string& line : lines) {
        body.push_back(line.c_str());
    }
    debugPrint("coop-menu: %s: %s | %s\n", question ? "asked" : "told", title, message.c_str());
    fprintf(stderr, "coop-menu: %s: %s | %s\n", question ? "asked" : "told", title, message.c_str());
    mainMenuShowSubscreen(true); // the screen may still be faded out for the first panel
    const DialogBoxOptions options = question ? DialogBoxOptions::Large | DialogBoxOptions::YesNoButtons : DialogBoxOptions::Large;
    return showDialogBox(title, body.data(), static_cast<int>(body.size()), 169, 116, COLOR_AMBER, nullptr, COLOR_AMBER, options) == 1;
}

static void tell(const char* title, const std::string& message)
{
    messageBox(title, message, false);
}

static bool ask(const char* title, const std::string& message)
{
    return messageBox(title, message, true);
}

enum class Wait {
    Done,
    Back,
    TimeUp,
};

// Shows a line until `done` says so. Without a Back button nothing cuts it short but the
// time: closing the window must not end a save half way.
static Wait waitFor(const std::string& line, unsigned int limitMs, bool canStop, const std::function<bool()>& done)
{
    MenuWindow window(340, canStop ? 130 : 90);
    if (!window.ok()) {
        return Wait::Back;
    }
    window.plate();
    window.writeCentered(kFontLabel, 34, line, COLOR_DARK_YELLOW);
    if (canStop) {
        window.redButton(136, 90, kKeyBack, text(2006, "BACK"), COLOR_DARK_YELLOW);
    }
    window.show();

    const unsigned int start = SDL_GetTicks();
    while (!done()) {
        const int key = inputGetInput();
        if (canStop && (key == kKeyBack || key == KEY_ESCAPE || wantsOut())) {
            return Wait::Back;
        }
        if (SDL_GetTicks() - start > limitMs) {
            return Wait::TimeUp;
        }
        scheduler.finishUpdate();
    }
    return Wait::Done;
}

// ---------------------------------------------------------------------------
// The saves
// ---------------------------------------------------------------------------

struct SaveRow {
    int slot = 0; // 1 to 16, 0 = a new game
    time_t when = 0;
    bool readable = false;
    std::string title;
    std::string line;
    std::vector<std::string> details;
};

static std::string savePath(int slot, const char* file)
{
    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s\\SAVEGAME\\SLOT%.2d\\%s", settings.system.master_patches_path.c_str(), slot, file);
    compat_windows_path_to_native(path);
    compat_resolve_path(path);
    return path;
}

static bool saveTime(int slot, const char* file, time_t* when)
{
    struct stat info;
    if (stat(savePath(slot, file).c_str(), &info) != 0 || info.st_size == 0) {
        return false;
    }
    *when = info.st_mtime;
    return true;
}

// The file to look into: SAVE.BAK alone is a save that was cut off, and the server
// puts it back when it loads the slot.
static const char* saveFile(int slot, time_t* when)
{
    if (saveTime(slot, "SAVE.DAT", when)) {
        return "SAVE.DAT";
    }
    return saveTime(slot, "SAVE.BAK", when) ? "SAVE.BAK" : nullptr;
}

static std::string timeText(time_t when)
{
    const time_t now = time(nullptr);
    const tm today = *localtime(&now);
    const time_t dayAgo = now - 24 * 60 * 60;
    const tm yesterday = *localtime(&dayAgo);
    const tm then = *localtime(&when);
    char clock[32];
    strftime(clock, sizeof(clock), "%I:%M %p", &then);
    const std::string hour = clock[0] == '0' ? clock + 1 : clock;
    if (then.tm_year == today.tm_year && then.tm_yday == today.tm_yday) {
        return std::string(text(2007, "Today")) + " " + hour;
    }
    if (then.tm_year == yesterday.tm_year && then.tm_yday == yesterday.tm_yday) {
        return std::string(text(2008, "Yesterday")) + " " + hour;
    }
    char date[32];
    strftime(date, sizeof(date), then.tm_year == today.tm_year ? "%b %d" : "%b %d %Y", &then);
    return std::string(date) + "  " + hour;
}

static std::string bounded(const char* chars, size_t size)
{
    return std::string(chars, strnlen(chars, size));
}

static std::vector<SaveRow> listSaves()
{
    static const char* const months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

    // The names of the places are only in memory while a game runs in this program.
    const bool placeNames = messageListInit(&gMapMessageList)
        && messageListLoad(&gMapMessageList, (std::string(gGameMsgPath) + "map.msg").c_str());

    savegameRefreshPatchesPath();
    std::vector<SaveRow> rows;
    for (int slot = 1; slot <= kQuickSaveSlot; slot++) {
        SaveRow row;
        row.slot = slot;
        const char* file = saveFile(slot, &row.when);
        if (file == nullptr) {
            continue;
        }

        char title[48];
        if (slot == kQuickSaveSlot) {
            snprintf(title, sizeof(title), "- %s -", text(2009, "QUICKSAVE (F6)"));
        } else if (slot >= kFirstAutoSaveSlot) {
            snprintf(title, sizeof(title), "- %s -", text(2010, "AUTOSAVE"));
        } else {
            snprintf(title, sizeof(title), "- %s %.2d -", text(2011, "SLOT"), slot);
        }
        row.title = title;
        row.line = timeText(row.when);

        char path[COMPAT_MAX_PATH];
        snprintf(path, sizeof(path), "SAVEGAME\\SLOT%.2d\\%s", slot, file);
        if (File* stream = fileOpen(path, "rb")) {
            savegameSetSlot(slot - 1);
            if (lsgLoadHeaderInSlot(stream, slot - 1) != -1) {
                const LoadSaveSlotData& data = *savegameSlotData(slot - 1);
                row.readable = true;
                const std::string description = bounded(data.description, sizeof(data.description));
                if (slot < kFirstAutoSaveSlot && !description.empty()) {
                    row.line = description;
                }
                const std::string place = placeNames ? mapPlaceName(data.map, data.elevation) : "";
                if (!place.empty()) {
                    row.details.push_back(place);
                }
                row.details.push_back(bounded(data.characterName, sizeof(data.characterName)));
                char date[48];
                const int minutes = data.gameTime / 600;
                snprintf(date, sizeof(date), "%s %d %d   %.2d%.2d", months[std::clamp<int>(data.gameMonth, 1, 12) - 1],
                    data.gameDay, data.gameYear, minutes / 60 % 24, minutes % 60);
                row.details.push_back(date);
                row.details.push_back(timeText(row.when));
            }
            fileClose(stream);
        }
        if (!row.readable) {
            row.details.push_back(text(2012, "This save cannot be read."));
        }
        rows.push_back(row);
    }
    messageListFree(&gMapMessageList);

    // The co-op saves first, newest on top, then the slots by number.
    std::stable_sort(rows.begin(), rows.end(), [](const SaveRow& a, const SaveRow& b) {
        const bool ownA = a.slot >= kFirstAutoSaveSlot;
        const bool ownB = b.slot >= kFirstAutoSaveSlot;
        if (ownA != ownB) {
            return ownA;
        }
        return ownA && a.when > b.when;
    });
    return rows;
}

static bool drawPreview(MenuWindow& window, const SaveRow& row, int x, int y)
{
    time_t when;
    const char* file = row.slot != 0 ? saveFile(row.slot, &when) : nullptr;
    if (file == nullptr) {
        return false;
    }
    std::vector<unsigned char> preview(kPreviewWidth * kPreviewHeight, 0);
    FILE* stream = compat_fopen(savePath(row.slot, file).c_str(), "rb");
    if (stream == nullptr) {
        return false;
    }
    const bool read = fseek(stream, kPreviewOffset, SEEK_SET) == 0 && fread(preview.data(), preview.size(), 1, stream) == 1;
    fclose(stream);
    // The server has no screen to take a picture of, so its saves have an empty one.
    if (!read || std::all_of(preview.begin(), preview.end(), [&](unsigned char pixel) { return pixel == preview[0]; })) {
        return false;
    }
    blitBuffer2D(ConstBuffer2D(preview.data(), kPreviewWidth, kPreviewHeight), window.buffer(), x, y);
    return true;
}

// The game's load screen with this world's saves. Returns the slot, 0 for a new
// game, or -1.
static int pickSave(bool withNewGame)
{
    constexpr int listX = 55;
    constexpr int listY = 87;
    constexpr int listWidth = 230;
    constexpr int listHeight = 348;
    constexpr int rowHeight = 42;
    constexpr int rowsShown = 8;

    std::vector<SaveRow> rows = listSaves();
    // A new game stays in sight below the saves, however many there are.
    const int saveRowsShown = withNewGame ? rowsShown - 1 : rowsShown;
    const int saves = static_cast<int>(rows.size());
    if (withNewGame) {
        SaveRow row;
        row.readable = true;
        row.title = std::string("- ") + text(2013, "NEW GAME") + " -";
        row.line = text(2014, "Start from the beginning");
        row.details = { text(2013, "NEW GAME"), text(2014, "Start from the beginning") };
        rows.push_back(row);
    }
    if (rows.empty()) {
        tell(text(2015, "No saves yet"), text(2016, "There is no save in this folder to load."));
        return -1;
    }

    MenuWindow window(640, 480);
    FrmImage background;
    FrmImage arrows[4];
    if (!window.ok() || !background.lock(InterfaceFrameId::LoadSaveGame)
        || !arrows[0].lock(InterfaceFrameId::CharacterEditorUpArrowOff) || !arrows[1].lock(InterfaceFrameId::CharacterEditorUpArrowOn)
        || !arrows[2].lock(InterfaceFrameId::CharacterEditorDownArrowOff) || !arrows[3].lock(InterfaceFrameId::CharacterEditorDownArrowOn)) {
        return -1;
    }

    blitBuffer2D(background.getBuffer(), window.buffer());
    window.write(kFontLabel, 48, 27, withNewGame ? coopMenuHostLabel() : text(2017, "LOAD A SAVE"), COLOR_DARK_YELLOW);
    window.redButton(391, 349, kKeyDone, "", COLOR_DARK_YELLOW);
    window.write(kFontLabel, 410, 348, withNewGame ? text(2018, "START") : text(2019, "LOAD"), COLOR_DARK_YELLOW);
    window.redButton(495, 349, kKeyBack, "", COLOR_DARK_YELLOW);
    window.write(kFontLabel, 515, 348, text(2006, "BACK"), COLOR_DARK_YELLOW);
    if (saves > saveRowsShown) {
        buttonCreate(window.id(), 35, 58, arrows[1].getWidth(), arrows[1].getHeight(), -1, -1, -1, kKeyUp,
            arrows[0].getData(), arrows[1].getData(), nullptr, BUTTON_FLAG_TRANSPARENT);
        buttonCreate(window.id(), 35, 58 + arrows[1].getHeight(), arrows[3].getWidth(), arrows[3].getHeight(), -1, -1, -1, kKeyDown,
            arrows[2].getData(), arrows[3].getData(), nullptr, BUTTON_FLAG_TRANSPARENT);
    }
    window.area(listX, listY - 3, listWidth, listHeight, kKeyList);

    int selected = 0;
    int first = 0;
    bool draw = true;
    bool shown = false;
    unsigned int clickTime = 0;
    int result = -1;
    const auto rowAt = [&](int line) {
        if (withNewGame && line == std::min(saves, saveRowsShown)) {
            return saves;
        }
        return line < saveRowsShown && first + line < saves ? first + line : -1;
    };

    for (;;) {
        if (draw) {
            draw = false;
            if (selected < saves) {
                first = std::clamp(first, selected - saveRowsShown + 1, selected);
            }
            first = std::clamp(first, 0, std::max(0, saves - saveRowsShown));

            blitBuffer2D(background.getBuffer(), listX, listY - 4, listWidth, listHeight, window.buffer(), listX, listY - 4);
            for (int line = 0; line < rowsShown; line++) {
                const int index = rowAt(line);
                if (index != -1) {
                    const Color color = index == selected ? COLOR_LIGHT_YELLOW : COLOR_GREEN;
                    window.write(kFontText, listX + 3, listY - 3 + line * rowHeight, rows[index].title, color, listWidth - 6);
                    window.write(kFontText, listX + 3, listY + 10 + line * rowHeight, rows[index].line, color, listWidth - 6);
                }
            }

            blitBuffer2D(background.getBuffer(), 366, 58, kPreviewWidth, kPreviewHeight, window.buffer(), 366, 58);
            if (!drawPreview(window, rows[selected], 366, 58) && coopMenuPictureName() != nullptr) {
                window.picture("coopmenw.png", 366, 58, kPreviewWidth, kPreviewHeight, true);
            }

            blitBuffer2D(background.getBuffer(), 396, 251, 164, 62, window.buffer(), 396, 251);
            int y = 251;
            for (const std::string& detail : rows[selected].details) {
                window.write(kFontText, 398, y, detail, rows[selected].readable ? COLOR_GREEN : COLOR_AMBER, 162);
                y += 13;
            }
            if (shown) {
                window.refresh();
            } else {
                window.show();
                shown = true;
            }
        }

        int key = inputGetInput();
        const int last = static_cast<int>(rows.size()) - 1;
        if (key == kKeyList) {
            int x;
            int y;
            window.mouse(&x, &y);
            const int index = rowAt((y - (listY - 3)) / rowHeight);
            if (index != -1) {
                const unsigned int now = SDL_GetTicks();
                if (index == selected && now - clickTime < 500) {
                    key = kKeyDone;
                }
                clickTime = now;
                draw = index != selected;
                selected = index;
            }
        }
        convertMouseWheelToArrowKey(&key);
        if ((key == KEY_ARROW_UP || key == kKeyUp) && selected > 0) {
            selected--;
            draw = true;
        } else if ((key == KEY_ARROW_DOWN || key == kKeyDown) && selected < last) {
            selected++;
            draw = true;
        } else if (key == KEY_HOME || key == KEY_END) {
            selected = key == KEY_HOME ? 0 : last;
            draw = true;
        } else if (key == kKeyDone || key == KEY_RETURN) {
            if (rows[selected].readable) {
                if (key == KEY_RETURN) {
                    soundPlayFile("ib1p1xx1");
                }
                result = rows[selected].slot;
                break;
            }
            soundPlayFile("iisxxxx1");
        } else if (key == kKeyBack || key == KEY_ESCAPE || wantsOut()) {
            break;
        }
        scheduler.finishUpdate();
    }
    return result;
}

// ---------------------------------------------------------------------------
// Name and address
// ---------------------------------------------------------------------------

static bool allowedIn(bool address, int key)
{
    if (key < 0x20 || key > 0x7E) {
        return false;
    }
    return isalnum(key) || key == '-' || (address ? key == '.' || key == ':' : key == '_');
}

// The panel with the name and, for joining, the host's address.
static bool askWho(const char* title, const char* button, bool withAddress, CoopJoinSettings& who)
{
    const int height = withAddress ? 250 : 200;
    MenuWindow window(340, height);
    if (!window.ok()) {
        return false;
    }

    struct Field {
        std::string* value;
        const char* label;
        size_t limit;
        int y;
    };
    Field fields[] = {
        { &who.name, text(2020, "YOUR NAME"), 31, 78 },
        { &who.address, text(2021, "HOST ADDRESS"), 60, 136 },
    };
    const int fieldCount = withAddress ? 2 : 1;

    window.plate();
    window.writeCentered(kFontTitle, 14, title, COLOR_DARK_YELLOW);
    for (int index = 0; index < fieldCount; index++) {
        window.write(kFontLabel, 28, fields[index].y - 20, fields[index].label, COLOR_DARK_YELLOW);
        window.area(28, fields[index].y, 284, 24, kKeyField + index);
    }
    window.redButton(60, height - 42, kKeyDone, button, COLOR_DARK_YELLOW);
    window.redButton(200, height - 42, kKeyBack, text(2006, "BACK"), COLOR_DARK_YELLOW);

    std::vector<unsigned char> noteBackground;
    const int noteY = fields[fieldCount - 1].y + 32;
    const Buffer2D buffer = window.buffer();
    noteBackground.assign(buffer.data + noteY * buffer.width, buffer.data + (noteY + 30) * buffer.width);

    int active = withAddress && !who.name.empty() ? 1 : 0;
    std::string note = withAddress
        ? text(2022, "The host sees the address to send you.")
        : text(2023, "Your name is your character. Use the same one every time.");
    bool warning = false;
    bool draw = true;
    bool shown = false;
    bool cursor = true;
    unsigned int blink = SDL_GetTicks();
    bool result = false;

    beginTextInput(window.id(), 38, fields[active].y + 7, 260, 12);
    for (;;) {
        const unsigned int now = SDL_GetTicks();
        if (now - blink > 400) {
            blink = now;
            cursor = !cursor;
            draw = true;
        }
        if (draw) {
            draw = false;
            for (int index = 0; index < fieldCount; index++) {
                window.box(28, fields[index].y, 284, 24);
                std::string line = *fields[index].value;
                while (window.textWidth(kFontText, line) > 256) {
                    line.erase(0, 1);
                }
                if (index == active && cursor) {
                    line += "_";
                }
                window.write(kFontText, 38, fields[index].y + 7, line, COLOR_GREEN, 268);
            }
            memcpy(buffer.data + noteY * buffer.width, noteBackground.data(), noteBackground.size());
            int y = noteY;
            for (const std::string& line : wrapped(note, 284)) {
                window.write(kFontText, 28, y, line, warning ? COLOR_AMBER : COLOR_DARK_YELLOW, 284);
                y += 13;
            }
            if (shown) {
                window.refresh();
            } else {
                window.show();
                shown = true;
            }
        }

        const int key = inputGetInput();
        std::string& value = *fields[active].value;
        const bool isAddress = active == 1;
        if (key >= kKeyField && key < kKeyField + fieldCount) {
            active = key - kKeyField;
            draw = true;
        } else if (key == KEY_TAB || key == KEY_ARROW_DOWN || key == KEY_ARROW_UP) {
            active = (active + 1) % fieldCount;
            draw = true;
        } else if ((key == KEY_BACKSPACE || key == KEY_DELETE) && !value.empty()) {
            value.pop_back();
            draw = true;
        } else if (key == KEY_CTRL_V) {
            if (char* clipboard = SDL_GetClipboardText()) {
                std::string pasted;
                for (const char* ch = clipboard; *ch != '\0' && *ch != '\n'; ch++) {
                    if (isAddress && *ch == ' ' && !pasted.empty()) {
                        break; // "10.147.17.23   (ZeroTier)", as the server screen has it
                    }
                    if (allowedIn(isAddress, static_cast<unsigned char>(*ch)) && pasted.size() < fields[active].limit) {
                        pasted.push_back(*ch);
                    }
                }
                SDL_free(clipboard);
                if (!pasted.empty()) {
                    value = pasted;
                    draw = true;
                }
            }
        } else if (key == kKeyDone || key == KEY_RETURN) {
            if (key == KEY_RETURN && active + 1 < fieldCount && fields[active + 1].value->empty()) {
                active++;
            } else if (!coopNameOk(who.name)) {
                active = 0;
                warning = true;
                note = text(2024, "Type a name first: letters, digits, - and _ only.");
            } else if (withAddress && !coopAddressOk(who.address)) {
                active = 1;
                warning = true;
                note = text(2025, "Type the host's address, something like 10.147.17.23");
            } else {
                result = true;
                break;
            }
            draw = true;
        } else if (key == kKeyBack || key == KEY_ESCAPE || wantsOut()) {
            break;
        } else if (allowedIn(isAddress, key) && value.size() < fields[active].limit) {
            value.push_back(static_cast<char>(key));
            draw = true;
        }
        scheduler.finishUpdate();
    }
    endTextInput();
    return result;
}

// The zip extracted next to Fallout Et Tu's folder instead of into it plays plain Fallout 2.
static bool rightFolder()
{
    static bool told = false;
    if (told || compat_access("Fallout1in2\\Fallout2.cfg", 0) != 0) {
        return true;
    }
    told = ask(text(2026, "Plain Fallout 2?"),
        text(2027, "There is a Fallout Et Tu folder in here. From this folder you play plain Fallout 2. For Et Tu, put the co-op files into Fallout1in2 and start the game there. Go on with plain Fallout 2?"));
    return told;
}

// ---------------------------------------------------------------------------
// Playing
// ---------------------------------------------------------------------------

// Runs the game that joins, with this window out of the way, until it ends.
static bool playAs(const std::string& name, const std::string& address)
{
    CoopProcess game;
    CoopEnvironment set = {
        { "F2_CLIENT_CONNECT", address },
        { "F2_PLAYER_NAME", name },
        { "F2_PLAYER_CREATE", "ask" },
        { "F2_ALLOW_SECOND_COPY", "1" }, // this menu is the first
        { "F2_FROM_MENU", "1" }, // what it tells the player names the menu, not join.cmd
    };
    // Test hook: recorded keys for the game, as F2_INPUT_REPLAY has them for the menu.
    if (const char* replay = getenv("F2_MENU_GAME_REPLAY")) {
        set.push_back({ "F2_INPUT_REPLAY", replay });
    }
    fprintf(stderr, "coop-menu: joining %s as %s\n", address.c_str(), name.c_str());
    if (!game.start("", set, nullptr)) {
        tell(text(2028, "The game did not start"), text(2029, "Windows would not start the game a second time. Try again, or use join.cmd."));
        return false;
    }

    const unsigned int start = SDL_GetTicks();
    waitFor(text(2030, "STARTING THE GAME"), 20000, false, [&]() {
        return !game.running() || (SDL_GetTicks() - start > 1000 && game.windowReady());
    });

    if (game.running()) {
        backgroundSoundPause();
        SDL_HideWindow(gSdlWindow);
        while (game.running()) {
            _GNW95_process_message();
            serverTick();
            SDL_Delay(30);
        }
        SDL_ShowWindow(gSdlWindow);
        SDL_RaiseWindow(gSdlWindow);
        backgroundSoundResume();
    }
    gCloseRequested = false; // the close button of the other window, not of this one
    mainMenuForgetExit();
    settingsReload(); // the volume and so on may have been changed in the game
    gInfoTime = SDL_GetTicks() - 2000; // ask the server at once who is still in
    keyboardReset();
    inputEventQueueReset();
    windowRefreshAll(&_scr_size);

    fprintf(stderr, "coop-menu: the game ended with %d\n", game.exitCode());
    if (game.exitCode() != 0) {
        tell(text(2031, "The game closed"),
            text(2032, "The host may have stopped. If it happens again: everybody needs the same release and the same mod."));
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Hosting
// ---------------------------------------------------------------------------

static bool serverLogSays(const char* words)
{
    FILE* stream = fopen(kServerLogPath, "rb");
    if (stream == nullptr) {
        return false;
    }
    char line[512];
    bool found = false;
    while (!found && fgets(line, sizeof(line), stream) != nullptr) {
        found = strstr(line, words) != nullptr;
    }
    fclose(stream);
    return found;
}

static bool startServer(int slot)
{
    forgetServer();
    gEvents.clear();
    gServerPort = gHostSettings.port;

    const std::string port = std::to_string(gServerPort);
    CoopEnvironment set = {
        { "F2_SERVER_NET", port },
        { "F2_SERVER_PACE_MS", "100" },
        { "F2_AUTOSAVE_SECS", "300" },
        { "F2_SERVER_KEEPALIVE", "1" },
        { "F2_SERVER_NAME", "Fallout 2 Co-op" },
        { "F2_SERVER_ASK_EXIT", gHostSettings.askExit ? "1" : "0" },
        { "F2_SERVER_CMD", std::to_string(consolePort()) }, // answers on this computer only
    };
    if (slot > 0) {
        set.push_back({ "F2_SERVER_LOAD", std::to_string(slot) });
    } else {
        set.push_back({ "F2_SERVER_MAP", "new" });
    }

    fprintf(stderr, "coop-menu: starting the server, slot %d, port %s\n", slot, port.c_str());
    if (!gServer.start("f2_server", set, kServerLogPath)) {
        if (gServer.logBusy()) {
            // A second menu in this folder: the first one's server is there.
            gLookingForServer = true;
            gConsole.open(consolePort());
            waitFor(text(2090, "LOOKING FOR THE GAME"), 5000, true, []() { return coopMenuServerRunning() || !gLookingForServer; });
            if (coopMenuServerRunning()) {
                tell(text(2087, "Your server is running"), text(2096, "It was started from this folder before and goes on where it is. For another save, use LOAD A SAVE."));
                return true;
            }
            forgetServer();
            tell(text(2033, "The server did not start"), text(2097, "Another program has coop-server.log in this folder open. Close it, then try again."));
            return false;
        }
        tell(text(2033, "The server did not start"), text(2034, "f2_server.exe could not be started. Put all the files of the release into this folder again."));
        return false;
    }

    gConnectTime = SDL_GetTicks();
    bool consoleTaken = false; // the port after ours: then we would never hear from it
    unsigned int lookTime = gConnectTime;
    const Wait ready = waitFor(slot > 0 ? text(2035, "LOADING THE WORLD") : text(2036, "MAKING THE WORLD"), 180000, true, [&]() {
        const unsigned int now = SDL_GetTicks();
        if (!gHaveInfo && now - lookTime >= 1000) {
            lookTime = now;
            consoleTaken = serverLogSays("command channel disabled");
        }
        return consoleTaken || !gServer.running() || (gHaveInfo && gInfo.worldLoaded);
    });
    if (ready == Wait::Done && !consoleTaken && gServer.running()) {
        addEvent(text(2037, "The server is running"));
        return true;
    }

    if (gServer.running()) {
        gServer.kill(); // Nobody was in it yet.
    }
    if (ready == Wait::Back) {
        // The player's own wish.
    } else if (ready == Wait::TimeUp) {
        tell(text(2033, "The server did not start"), text(2095, "It was still not ready after three minutes. The reason may be at the end of coop-server.log in this folder."));
    } else if (consoleTaken || serverLogSays("bind(")) {
        tell(text(2033, "The server did not start"), text(2038, "Another server is running on this computer already. Close it first, or pick another port in Options."));
    } else {
        tell(text(2033, "The server did not start"), text(2039, "The reason is at the end of coop-server.log in this folder."));
    }
    forgetServer();
    return false;
}

static bool sendAndWait(const std::string& command, const char* line)
{
    gCommandAnswer.clear();
    gConsole.send(command);
    return waitFor(line, 15000, false, []() { return !gCommandAnswer.empty() || !coopMenuServerRunning(); }) == Wait::Done
        && !gCommandAnswer.empty();
}

static bool saveNow()
{
    // Into the autosaves: the quicksave may be a newer game than the one being played.
    if (sendAndWait("save auto", text(2040, "SAVING")) && gCommandAnswer.compare(0, 12, "save: wrote ") == 0) {
        addEvent(text(2041, "Game saved"));
        return true;
    }
    return false;
}

// The server runs, but the first player has never been in: it refuses with this.
static bool nobodyPlayedYet()
{
    return gCommandAnswer.compare(0, 21, "nobody has joined yet") == 0;
}

static std::string cannotSaveReason()
{
    if (nobodyPlayedYet()) {
        return text(2089, "Nobody has played yet.");
    }
    if (gCommandAnswer.find("everybody is dead") != std::string::npos) {
        return text(2042, "Everybody is dead.");
    }
    if (gCommandAnswer.find("not now") != std::string::npos) {
        return text(2043, "There is a fight, a talk or a trip going on.");
    }
    return text(2044, "The server could not write the save.");
}

// "Still playing: friend, sister. ", or nothing when nobody is in.
static std::string whoIsIn()
{
    std::string names;
    for (const CoopServerPlayer& player : gInfo.players) {
        if (player.online) {
            names += (names.empty() ? "" : ", ") + player.name;
        }
    }
    return names.empty() ? names : std::string(text(2093, "Still playing:")) + " " + names + ". ";
}

// False when the player would rather go on.
static bool saveAndStop()
{
    if (!saveNow() && coopMenuServerRunning() && !nobodyPlayedYet()
        && !ask(text(2045, "Not saved"), cannotSaveReason() + " " + text(2046, "Stop the server anyway? The newest autosave stays."))) {
        return false;
    }
    gConsole.send("quit");
    if (waitFor(text(2047, "STOPPING THE SERVER"), 15000, false, []() { return !coopMenuServerRunning(); }) != Wait::Done) {
        gServer.kill();
    }
    forgetServer();
    return true;
}

// The Pip-Boy while a server runs here.
static void serverScreen(const std::string& name)
{
    enum {
        kPlay,
        kSave,
        kLoad,
        kCopy,
        kStop,
        kButtonCount,
    };
    const char* const labels[kButtonCount] = {
        text(2048, "PLAY"),
        text(2049, "SAVE NOW"),
        text(2017, "LOAD A SAVE"),
        text(2050, "COPY ADDRESS"),
        text(2051, "SAVE AND STOP"),
    };

    std::vector<CoopAddress> addresses = coopLocalAddresses();
    std::string address = addresses.empty() ? "127.0.0.1" : addresses.front().ip;
    const std::string network = addresses.empty() ? "" : addresses.front().network;
    if (gServerPort != kCoopDefaultPort) {
        address += ":" + std::to_string(gServerPort);
    }

    while (coopMenuServerRunning()) {
        int pressed = -1;
        {
            MenuWindow window(640, 480);
            FrmImage background;
            if (!window.ok() || !background.lock(InterfaceFrameId::PipBoyWindow)) {
                return;
            }
            blitBuffer2D(background.getBuffer(), window.buffer());
            window.picture("OPBASE.FRM", 6, 328, 206, 146);
            for (int index = 0; index < kButtonCount; index++) {
                window.redButton(24, 343 + index * 25, kKeyRow + index, labels[index], COLOR_DARK_YELLOW);
            }

            constexpr int x = 272;
            constexpr int width = 330;
            unsigned int drawTime = 0;
            bool shown = false;
            while (pressed == -1 && coopMenuServerRunning()) {
                const unsigned int now = SDL_GetTicks();
                if (!shown || now - drawTime > 500) {
                    drawTime = now;
                    blitBuffer2D(background.getBuffer(), x, 55, width, 370, window.buffer(), x, 55);
                    window.write(kFontLabel, x, 62, text(2052, "SERVER IS RUNNING"), COLOR_GREEN, width);
                    int y = 92;
                    const auto line = [&](const std::string& words, Color color, int step = 17) {
                        window.write(kFontText, x, y, words, color, width);
                        y += step;
                    };
                    line(network.empty() ? text(2053, "Only works in the same house:") : text(2054, "Send this to your friends:"), COLOR_LIGHT_GREEN_3);
                    line(network.empty() ? address : address + "   (" + network + ")", COLOR_GREEN);
                    if (network.empty()) {
                        line(text(2055, "Friends elsewhere need ZeroTier, see the README."), COLOR_LIGHT_GREEN_3);
                    }
                    y += 14;

                    line(text(2056, "PLAYING NOW"), COLOR_LIGHT_GREEN_3);
                    int playing = 0;
                    for (const CoopServerPlayer& player : gInfo.players) {
                        if (player.online) {
                            char level[32];
                            snprintf(level, sizeof(level), text(2057, "level %d"), player.level);
                            window.write(kFontText, x + 200, y, level, COLOR_GREEN, 100);
                            window.write(kFontText, x, y, player.name, COLOR_GREEN, 190);
                            y += 17;
                            playing++;
                        }
                    }
                    if (playing == 0) {
                        line(text(2058, "Nobody"), COLOR_GREEN);
                    }
                    if (!gInfo.place.empty()) {
                        y += 14;
                        char where[128];
                        snprintf(where, sizeof(where), text(2098, "Where you are: %s"), gInfo.place.c_str());
                        line(where, COLOR_LIGHT_GREEN_3);
                    }
                    y += 14;

                    if (!gEvents.empty()) {
                        line(text(2059, "RECENT ACTIVITY"), COLOR_LIGHT_GREEN_3);
                    }
                    const int room = std::max(1, (420 - y) / 17);
                    const int skip = std::max(0, static_cast<int>(gEvents.size()) - room);
                    for (size_t index = skip; index < gEvents.size(); index++) {
                        line(gEvents[index], COLOR_GREEN);
                    }
                    if (shown) {
                        window.refresh();
                    } else {
                        window.show();
                        shown = true;
                    }
                }

                const int key = inputGetInput();
                if (key >= kKeyRow && key < kKeyRow + kButtonCount) {
                    pressed = key - kKeyRow;
                } else if (key == KEY_RETURN) {
                    pressed = kPlay;
                } else if (key == KEY_ESCAPE || wantsOut()) {
                    return; // it goes on running; Host Game comes back here
                }
                if (pressed == kCopy) {
                    SDL_SetClipboardText(address.c_str());
                    addEvent(text(2060, "Address copied"));
                    pressed = -1;
                    drawTime = now - 1000;
                }
                scheduler.finishUpdate();
            }

            if (pressed == kSave && !saveNow() && coopMenuServerRunning()) {
                tell(text(2045, "Not saved"), cannotSaveReason() + " " + text(2061, "Try again in a moment."));
            } else if (pressed == kLoad) {
                const int slot = pickSave(false);
                if (slot > 0 && ask(text(2017, "LOAD A SAVE"), text(2062, "Everybody who is playing goes back to that save. What happened since is lost. Somebody who has no character in it is sent out and can join again. Load it?"))) {
                    if (sendAndWait("load " + std::to_string(slot), text(2035, "LOADING THE WORLD")) && gCommandAnswer.find("reloading") != std::string::npos) {
                        addEvent(text(2063, "Save loaded"));
                    } else {
                        tell(text(2064, "Not loaded"), nobodyPlayedYet() ? text(2089, "Nobody has played yet.") : text(2065, "The server could not load that save."));
                    }
                }
            } else if (pressed == kStop) {
                const std::string others = whoIsIn();
                if ((others.empty() || ask(text(2051, "SAVE AND STOP"), others + text(2094, "The game ends for them too. Save and stop?"))) && saveAndStop()) {
                    return;
                }
            }
        }
        if (pressed == kPlay) {
            playAs(name, "127.0.0.1:" + std::to_string(gServerPort));
            if (gCloseRequested) {
                return;
            }
        }
    }

    forgetServer();
    tell(text(2066, "The server has stopped"), text(2067, "It ended by itself. Host Game starts it again: pick the newest save. The reason may be at the end of coop-server.log in this folder."));
}

// ---------------------------------------------------------------------------
// The menu's buttons
// ---------------------------------------------------------------------------

void coopMenuInit()
{
    if (!gActive) {
        return;
    }
    gHostSettings = coopHostSettingsRead(kHostSettingsPath);
    tickersAdd(serverTick);

    // A server started from here goes on when the menu is closed by force, so look
    // for one that is still there.
    gServerPort = gHostSettings.port;
    gLookingForServer = true;
    gConsole.open(consolePort());
}

void coopMenuExit()
{
    if (gActive) {
        tickersRemove(serverTick);
        gConsole.close();
    }
}

// Asks for the name once and remembers it.
static bool haveName(CoopJoinSettings& who)
{
    if (!who.name.empty()) {
        return true;
    }
    if (!askWho(coopMenuHostLabel(), text(2068, "NEXT"), false, who)) {
        return false;
    }
    coopJoinSettingsWrite(kJoinSettingsPath, who);
    return true;
}

static void host()
{
    CoopJoinSettings who = coopJoinSettingsRead(kJoinSettingsPath);
    if (coopMenuServerRunning()) {
        if (haveName(who)) {
            serverScreen(who.name);
        }
        return;
    }
    if (!rightFolder()) {
        return;
    }

    for (;;) {
        const int slot = pickSave(true);
        if (slot < 0) {
            return;
        }
        if (slot == 0) {
            bool ownSaves = false;
            for (const SaveRow& row : listSaves()) {
                ownSaves = ownSaves || row.slot >= kFirstAutoSaveSlot;
            }
            if (ownSaves && !ask(text(2069, "New game"), text(2070, "Its autosaves and quicksave will replace the ones in this folder as you play. To keep them, make a copy of the folder first. Start a new game?"))) {
                continue;
            }
        }
        if (slot == 0) {
            // A new game is a new character: ask, with the last name filled in.
            if (!askWho(coopMenuHostLabel(), text(2068, "NEXT"), false, who)) {
                continue;
            }
            coopJoinSettingsWrite(kJoinSettingsPath, who);
        } else if (!haveName(who)) {
            return;
        }
        if (startServer(slot)) {
            playAs(who.name, "127.0.0.1:" + std::to_string(gServerPort));
            if (!gCloseRequested) {
                serverScreen(who.name);
            }
        }
        return;
    }
}

void coopMenuHost()
{
    mainMenuBeginSubscreen();
    host();
    mainMenuCancelSubscreen();
}

// Said before the game starts, and before anybody makes a character for nothing.
static bool somebodyAnswers(const std::string& address)
{
    CoopConsole server;
    bool asked = false;
    const Wait answer = waitFor(text(2090, "LOOKING FOR THE GAME"), 12000, true, [&]() {
        std::string line;
        if (!asked) {
            asked = true;
            server.openAt(address); // with the line on the screen: looking up a name takes a while
        }
        server.poll(line);
        return server.connected() || server.closed();
    });
    if (server.connected()) {
        return true;
    }
    if (answer != Wait::Back) {
        tell(text(2091, "Nobody answers"), text(2092, "No server at that address. Is the host playing, and is the address right? The host's Windows Firewall must let f2_server.exe through."));
    }
    return false;
}

void coopMenuJoin()
{
    mainMenuBeginSubscreen();
    CoopJoinSettings who = coopJoinSettingsRead(kJoinSettingsPath);
    if (rightFolder()) {
        while (askWho(coopMenuJoinLabel(), text(2071, "JOIN"), true, who)) {
            coopJoinSettingsWrite(kJoinSettingsPath, who);
            const std::string address = coopAddressWithPort(who.address, coopDefaultPort());
            if (somebodyAnswers(address) && playAs(who.name, address)) {
                break;
            }
            if (gCloseRequested) {
                break;
            }
        }
    }
    mainMenuCancelSubscreen();
}

static std::vector<std::pair<int, int>> screenSizes()
{
    std::vector<std::pair<int, int>> sizes = {
        { 640, 480 }, { 800, 480 }, { 800, 600 }, { 1024, 768 }, { 1280, 720 }, { 1280, 960 }, { 1366, 768 },
        { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 }
    };
    SDL_DisplayMode desktop;
    if (SDL_GetDesktopDisplayMode(0, &desktop) == 0) {
        sizes.push_back({ desktop.w, desktop.h });
        sizes.erase(std::remove_if(sizes.begin(), sizes.end(), [&](const std::pair<int, int>& size) {
            return size.first > desktop.w || size.second > desktop.h;
        }),
            sizes.end());
    }
    sizes.push_back({ settings.screen.resolution_x, settings.screen.resolution_y });
    std::sort(sizes.begin(), sizes.end());
    sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
    return sizes;
}

static void options()
{
    enum {
        kMode,
        kSize,
        kAskExit,
        kPort,
        kGame,
        kRowCount,
    };

    int pressed = -1;
    bool changed = false;
    while (pressed != kKeyDone) {
        pressed = -1;
        {
            MenuWindow window(400, 280);
            if (!window.ok()) {
                return;
            }
            const char* const modes[] = { text(2072, "FULL SCREEN"), text(2073, "WINDOW"), text(2074, "FULL SCREEN WINDOW") };
            const std::string rows[kRowCount] = {
                std::string(text(2075, "SCREEN")) + ": " + modes[std::clamp(static_cast<int>(settings.screen.windowed), 0, 2)],
                std::string(text(2076, "SIZE")) + ": " + std::to_string(settings.screen.resolution_x) + " X " + std::to_string(settings.screen.resolution_y),
                std::string(text(2077, "ASK BEFORE LEAVING A MAP")) + ": " + (gHostSettings.askExit ? text(2078, "YES") : text(2079, "NO")),
                std::string(text(2080, "PORT WHEN YOU HOST")) + ": " + std::to_string(gHostSettings.port),
                text(2081, "GAME SETTINGS"),
            };
            window.plate();
            window.writeCentered(kFontTitle, 14, text(2082, "OPTIONS"), COLOR_DARK_YELLOW);
            for (int index = 0; index < kRowCount; index++) {
                window.redButton(28, 62 + index * 28, kKeyRow + index, rows[index], COLOR_DARK_YELLOW);
            }
            if (changed) {
                window.write(kFontText, 28, 206, text(2083, "The new size is used when you start or join."), COLOR_DARK_YELLOW, 350);
            }
            window.redButton(170, 238, kKeyDone, text(2084, "DONE"), COLOR_DARK_YELLOW);
            window.show();
            while (pressed == -1) {
                const int key = inputGetInput();
                if (key == kKeyDone || key == KEY_RETURN || key == KEY_ESCAPE || wantsOut()) {
                    pressed = kKeyDone;
                } else if (key >= kKeyRow && key < kKeyRow + kRowCount) {
                    pressed = key - kKeyRow;
                }
                scheduler.finishUpdate();
            }
        }

        if (pressed == kMode) {
            settings.screen.windowed = static_cast<WindowMode>((static_cast<int>(settings.screen.windowed) + 1) % 3);
            changed = true;
        } else if (pressed == kSize) {
            const std::vector<std::pair<int, int>> sizes = screenSizes();
            const std::pair<int, int> current = { settings.screen.resolution_x, settings.screen.resolution_y };
            size_t index = std::find(sizes.begin(), sizes.end(), current) - sizes.begin();
            index = (index + 1) % sizes.size();
            settings.screen.resolution_x = sizes[index].first;
            settings.screen.resolution_y = sizes[index].second;
            changed = true;
        } else if (pressed == kAskExit) {
            gHostSettings.askExit = !gHostSettings.askExit;
            coopHostSettingsWrite(kHostSettingsPath, gHostSettings);
        } else if (pressed == kPort) {
            const std::string current = std::to_string(gHostSettings.port);
            const char* typed = showDescriptionInputDialog(text(2085, "PORT"), current.c_str(), 5,
                (screenGetWidth() - 300) / 2, (screenGetHeight() - 140) / 2, text(2084, "DONE"), text(2006, "BACK"));
            if (typed != nullptr) {
                const int port = atoi(typed);
                if (port >= 1024 && port < 65535) {
                    gHostSettings.port = port;
                    coopHostSettingsWrite(kHostSettingsPath, gHostSettings);
                } else {
                    tell(text(2085, "PORT"), text(2086, "Pick a number from 1024 to 65534. 9300 is the usual one."));
                }
            }
        } else if (pressed == kGame) {
            doPreferences(true);
            settingsReload(); // it may have changed the size, too
        }
    }
    if (changed) {
        settingsSave();
    }
}

void coopMenuOptions()
{
    mainMenuBeginSubscreen();
    options();
    mainMenuCancelSubscreen();
}

bool coopMenuMayExit()
{
    // Left set, a wish to quit answers every question with yes.
    _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;
    gCloseRequested = false;
    if (!coopMenuServerRunning()) {
        return true;
    }
    mainMenuBeginSubscreen();
    const bool stopped = ask(text(2087, "Your server is running"), whoIsIn() + text(2088, "Save the game, stop the server and exit?")) && saveAndStop();
    mainMenuCancelSubscreen();
    gCloseRequested = false; // pressed again while the question was up
    mainMenuForgetExit();
    return stopped;
}

bool coopMenuTakesClose()
{
    if (!gActive || !coopMenuServerRunning()) {
        return false;
    }
    gCloseRequested = true;
    mainMenuRequestExit();
    return true;
}

} // namespace fallout
