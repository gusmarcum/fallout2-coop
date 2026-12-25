#ifndef FALLOUT_SCRIPT_SETTINGS_H_
#define FALLOUT_SCRIPT_SETTINGS_H_

namespace fallout {

// Co-op: the rules and labels a mod's scripts set through sfall (an item's numbers, the
// skill limit, a perk's requirements, a town's name on the travel map, the Pip-Boy's rest
// choices). Scripts run on the server only, while each player's own screens read those
// same tables in their own process. The server keeps what was set and sends it after every
// baseline and whenever it changes; a client puts each one in its own tables.
//
// The numbers are on the wire: add at the end.
enum class ScriptSetting : unsigned char {
    ProtoData = 1, // pid, offset, value
    SkillMaximum = 2, // -, -, value
    PcStatMaximum = 3, // stat, -, value
    PcStatMinimum = 4,
    NpcStatMaximum = 5,
    NpcStatMinimum = 6,
    PerkProperty = 7, // perk, property, value
    PerkName = 8, // perk, text
    PerkDescription = 9,
    Fo1HitChance = 10, // -, -, on
    ReactionThresholds = 11, // -, neutral, good
    RestMessages = 12, // -, -, first message
    RestHour = 13, // option, -, hour
    RestOnMap = 14, // map, elevation, allowed
    RestMode = 15, // -, -, flags
    TownTitle = 16, // area, text
    TownNamesHidden = 17, // -, -, on
    TerrainName = 18, // x, y, text
};

struct ScriptSettingRow {
    ScriptSetting kind;
    int a;
    int b;
    int value;
    const char* text; // "" where the setting has none
};

// A script set this. Most are set while the world is still being made, before the server
// has anybody to tell. In a game that serves nobody it is only noted.
void scriptSettingRecord(ScriptSetting kind, int a, int b, int value, const char* text = "");

// Server: send what changed since the last time / everything there is.
void scriptSettingsSendChanges();
void scriptSettingsSendAll();

// Client: put one in this process's own tables.
void scriptSettingApply(const ScriptSettingRow& row);

void scriptSettingsReset();

// Writes one number of a proto, as sfall's set_proto_data does. `rawOffset` is in bytes.
// False if there is no such proto or no such number in it.
bool scriptProtoDataSet(int pid, int rawOffset, int value);

} // namespace fallout

#endif /* FALLOUT_SCRIPT_SETTINGS_H_ */
