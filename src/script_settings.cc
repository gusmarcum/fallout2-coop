#include "script_settings.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "combat.h"
#include "critter.h"
#include "perk.h"
#include "pipboy.h"
#include "presenter.h"
#include "proto.h"
#include "reaction.h"
#include "skill.h"
#include "stat.h"
#include "worldmap.h"

namespace fallout {

namespace {

    struct Setting {
        int value = 0;
        std::string text;
        bool changed = false;
    };

    using SettingKey = std::tuple<ScriptSetting, int, int>;

    std::map<SettingKey, Setting> settingsSet;
    bool anyChanged = false;

    // Both ends print the same line, so a test can lay them side by side.
    void traceRow(const char* what, const ScriptSettingRow& row)
    {
        static const bool tracing = getenv("F2_TRACE_EVENTS") != nullptr;
        if (tracing) {
            fprintf(stderr, "[setting] %s kind=%d a=%d b=%d value=%d %s\n",
                what, static_cast<int>(row.kind), row.a, row.b, row.value, row.text);
        }
    }

    int* protoNumber(int pid, int rawOffset)
    {
        const ProtoId protoId(pid);
        Proto* proto;
        if (rawOffset < 0 || rawOffset % static_cast<int>(sizeof(int)) != 0 || protoGetProto(protoId, &proto) != 0) {
            return nullptr;
        }

        const size_t offset = static_cast<size_t>(rawOffset);
        const size_t size = proto_size(protoId.objectType());
        if (offset > size || size - offset < sizeof(int)) {
            return nullptr;
        }
        return reinterpret_cast<int*>(reinterpret_cast<unsigned char*>(proto) + offset);
    }

    void send(bool everything)
    {
        std::vector<ScriptSettingRow> rows;
        for (auto& [key, setting] : settingsSet) {
            const auto& [kind, a, b] = key;
            if (kind == ScriptSetting::ProtoData) {
                // Protos are read again from the data as maps come and go, so what the
                // server has now is the truth, not what was once written.
                const int* number = protoNumber(a, b);
                if (number != nullptr) {
                    setting.value = *number;
                }
            }
            if (everything || setting.changed) {
                rows.push_back({ kind, a, b, setting.value, setting.text.c_str() });
                traceRow("sent", rows.back());
            }
            setting.changed = false;
        }
        anyChanged = false;

        constexpr size_t kRowsPerEvent = 200;
        for (size_t first = 0; first < rows.size(); first += kRowsPerEvent) {
            const size_t count = std::min(kRowsPerEvent, rows.size() - first);
            presenter()->scriptSettings(rows.data() + first, static_cast<int>(count));
        }
    }

} // namespace

bool scriptProtoDataSet(int pid, int rawOffset, int value)
{
    int* number = protoNumber(pid, rawOffset);
    if (number == nullptr) {
        return false;
    }
    *number = value;

    const ProtoId protoId(pid);
    const size_t offset = static_cast<size_t>(rawOffset);
    constexpr size_t baseStatsOffset = offsetof(CritterProto, data) + offsetof(CritterProtoData, baseStats);
    constexpr size_t bonusStatsOffset = offsetof(CritterProto, data) + offsetof(CritterProtoData, bonusStats);
    if (protoId.objectType() == OBJ_TYPE_CRITTER && offset >= baseStatsOffset
        && offset < bonusStatsOffset + sizeof(CritterProtoData::bonusStats)) {
        const bool bonus = offset >= bonusStatsOffset;
        const Stat stat = static_cast<Stat>((offset - (bonus ? bonusStatsOffset : baseStatsOffset)) / sizeof(int));
        critterUpdateInheritedStat(protoId, stat, value, bonus);
    }
    return true;
}

void scriptSettingRecord(ScriptSetting kind, int a, int b, int value, const char* text)
{
    const auto [it, isNew] = settingsSet.try_emplace(SettingKey { kind, a, b });
    Setting& setting = it->second;
    if (isNew || setting.value != value || setting.text != text) {
        setting.value = value;
        setting.text = text;
        setting.changed = true;
        anyChanged = true;
    }
}

void scriptSettingsSendChanges()
{
    if (anyChanged) {
        send(false);
    }
}

void scriptSettingsSendAll()
{
    send(true);
}

void scriptSettingsReset()
{
    settingsSet.clear();
    anyChanged = false;
    pcLevelRatesReset();

    constexpr int kRestHours[] = { 8, 12, 18, 0 };
    for (int index = 0; index < 4; index++) {
        pipboyRestOptionSet(static_cast<PipboyRestDuration>(PIPBOY_REST_DURATION_UNTIL_MORNING + index), kRestHours[index]);
    }
}

void scriptSettingApply(const ScriptSettingRow& row)
{
    traceRow("got", row);
    switch (row.kind) {
    case ScriptSetting::ProtoData:
        scriptProtoDataSet(row.a, row.b, row.value);
        break;
    case ScriptSetting::SkillMaximum:
        skillSetMaximum(row.value);
        break;
    case ScriptSetting::PcStatMaximum:
        statSetPcMaximum(static_cast<Stat>(row.a), row.value);
        break;
    case ScriptSetting::PcStatMinimum:
        statSetPcMinimum(static_cast<Stat>(row.a), row.value);
        break;
    case ScriptSetting::NpcStatMaximum:
        statSetNpcMaximum(static_cast<Stat>(row.a), row.value);
        break;
    case ScriptSetting::NpcStatMinimum:
        statSetNpcMinimum(static_cast<Stat>(row.a), row.value);
        break;
    case ScriptSetting::PerkProperty:
        perkSetProperty(static_cast<Perk>(row.a), static_cast<PerkProperty>(row.b), row.value);
        break;
    case ScriptSetting::PerkName:
        perkSetName(static_cast<Perk>(row.a), row.text);
        break;
    case ScriptSetting::PerkDescription:
        perkSetDescription(static_cast<Perk>(row.a), row.text);
        break;
    case ScriptSetting::Fo1HitChance:
        combatSetFo1HitChance(row.value != 0);
        break;
    case ScriptSetting::ReactionThresholds:
        reactionSetThresholds(row.b, row.value);
        break;
    case ScriptSetting::RestMessages:
        pipboyRestOptionMsgsSetBase(row.value);
        break;
    case ScriptSetting::RestHour:
        pipboyRestOptionSet(static_cast<PipboyRestDuration>(row.a), row.value);
        break;
    case ScriptSetting::RestOnMap:
        wmSetRestOverride(row.a, row.b, row.value != 0);
        break;
    case ScriptSetting::RestMode:
        wmSetRestMode(static_cast<RestModeFlag>(row.value));
        break;
    case ScriptSetting::TownTitle:
        wmSetTownTitle(static_cast<City>(row.a), row.text);
        break;
    case ScriptSetting::TownNamesHidden:
        wmRemoveTownNames(row.value != 0);
        break;
    case ScriptSetting::TerrainName:
        if (wmTerrainNameIsValidSubtile(row.a, row.b)) {
            // Each call adds an entry; the same name again is not worth one.
            const char* now = wmGetTerrainName(row.a, row.b);
            if (now == nullptr || strcmp(now, row.text) != 0) {
                wmSetTerrainName(row.a, row.b, row.text);
            }
        }
        break;
    }
}

} // namespace fallout
