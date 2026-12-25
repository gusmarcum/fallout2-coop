#include "coop_data.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "content_config.h"
#include "db.h"

namespace fallout {

unsigned int gCoopIfaceTags[kCoopTagSlots];

// What the server's object numbers, maps and art numbers are read from. Only the
// text of each entry counts, so copies of one game from different shops agree.
static const char* const kDataFiles[] = {
    "scripts\\scripts.lst",
    "data\\maps.txt",
    "data\\city.txt",
    "data\\vault13.gam",
    "proto\\items\\items.lst",
    "proto\\critters\\critters.lst",
    "proto\\scenery\\scenery.lst",
    "proto\\walls\\walls.lst",
    "proto\\tiles\\tiles.lst",
    "proto\\misc\\misc.lst",
    "art\\items\\items.lst",
    "art\\critters\\critters.lst",
    "art\\scenery\\scenery.lst",
    "art\\walls\\walls.lst",
    "art\\tiles\\tiles.lst",
    "art\\misc\\misc.lst",
};

static std::string readWholeFile(const char* path)
{
    int size = 0;
    if (dbGetFileSize(path, &size) != 0 || size <= 0) return std::string();
    std::string text(static_cast<size_t>(size), '\0');
    if (dbGetFileContents(path, &text[0]) != 0) return std::string();
    return text;
}

static void hashText(unsigned int& hash, const std::string& text)
{
    for (unsigned char ch : text) {
        hash = (hash ^ ch) * 16777619u; // FNV-1a
    }
}

// Comments, spacing, case and line endings differ between copies that play the same.
static void hashDataFile(unsigned int& hash, const char* path)
{
    std::string text = readWholeFile(path);
    bool isList = strstr(path, ".lst") != nullptr; // where a line's number counts
    int blanks = 0;
    hashText(hash, path);
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;

        std::string entry;
        for (size_t i = 0; i < line.size(); i++) {
            unsigned char ch = line[i];
            if (ch == ';' || (ch == '/' && i + 1 < line.size() && line[i + 1] == '/')) break;
            if (!isspace(ch) && ch != 0x1A) entry += static_cast<char>(tolower(ch));
        }
        size_t locals = line.find("local_vars=");
        if (locals != std::string::npos) {
            entry += line.substr(locals, line.find_first_not_of("0123456789", locals + 11) - locals);
        }

        if (entry.empty()) {
            blanks++;
            continue;
        }
        if (isList) hashText(hash, std::string(blanks, '\n'));
        blanks = 0;
        hashText(hash, entry + '\n');
    }
}

// The mod's own version line. Sonora keeps it in data\mod.cfg until its extras
// are copied in.
static std::string modVersion()
{
    char* value = nullptr;
    configGetString(&gContentConfig, CONTENT_CONFIG_MAIN_MENU_SECTION, "version_string", &value, "");
    std::string version = value != nullptr ? value : "";
    if (version.empty()) {
        std::string cfg = readWholeFile("data\\mod.cfg");
        size_t at = cfg.find("\nVersionString=");
        if (at != std::string::npos) {
            at += strlen("\nVersionString=");
            version = cfg.substr(at, cfg.find_first_of(";\r\n", at) - at);
        }
    }
    return version;
}

// "plain Fallout 2" unless the folder says it is one of the three big mods: a
// version line somebody typed for themselves is not a different game.
static std::string modName()
{
    std::string version = modVersion();
    std::string shown; // single spaces, as written
    std::string upper;
    for (unsigned char ch : version) {
        bool space = isspace(ch) != 0;
        if (space && (shown.empty() || shown.back() == ' ')) continue;
        shown += space ? ' ' : static_cast<char>(ch);
        upper += space ? ' ' : static_cast<char>(toupper(ch));
    }
    while (!shown.empty() && shown.back() == ' ') shown.pop_back();
    upper.resize(shown.size());

    size_t at = upper.find(" RP ");
    if (at != std::string::npos) return "Restoration Project " + shown.substr(at + 4, 12);
    at = upper.find("ET TU");
    if (at != std::string::npos) return "Fallout Et Tu" + shown.substr(at + 5, 12);
    at = upper.find("SONORA");
    if (at != std::string::npos) return "Fallout Sonora" + shown.substr(at + 6, 12);
    return "plain Fallout 2";
}

const char* coopDataName()
{
    static const std::string name = modName();
    return name.c_str();
}

bool coopDataSameGame(const char* hostName)
{
    static const char* const games[] = { "Restoration Project", "Fallout Et Tu", "Fallout Sonora" };
    for (const char* game : games) {
        size_t length = strlen(game);
        if ((strncmp(hostName, game, length) == 0) != (strncmp(coopDataName(), game, length) == 0)) {
            return false;
        }
    }
    return true;
}

unsigned int coopDataFingerprint()
{
    static unsigned int fingerprint = 0;
    if (fingerprint == 0) {
        unsigned int hash = 2166136261u;
        for (const char* path : kDataFiles) {
            hashDataFile(hash, path);
        }
        hashText(hash, coopDataName());
        fingerprint = hash != 0 ? hash : 1;
    }
    return fingerprint;
}

} // namespace fallout
