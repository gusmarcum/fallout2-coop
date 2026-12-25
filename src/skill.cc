#include "skill.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <assert.h>
#include <unordered_map>

#include "actions.h"
#include "art.h"
#include "art_defs.h"
#include "color.h"
#include "combat.h"
#include "critter.h"
#include "debug.h"
#include "display_monitor.h"
#include "game.h"
#include "game_config.h"
#include "interface.h"
#include "item.h"
#include "message.h"
#include "msg_channel.h" // kMsgChannelReward — skill-use XP is addressed to its earner
#include "object.h"
#include "palette.h"
#include "party_member.h"
#include "perk.h"
#include "pipboy.h"
#include "platform_compat.h"
#include "presenter.h"
#include "proto.h"
#include "random.h"
#include "scripts.h"
#include "player_sheet.h" // playerSheetMarkDirty — stream book/quest skill bumps
#include "server_loop.h" // serverDedicatedActive — co-op player revival policy
#include "server_players.h" // playerActorIs — the N-actor "is this the PC" predicate
#include "settings.h"
#include "sfall_config.h"
#include "sfall_script_hooks.h"
#include "stat.h"
#include "string_utils.h"
#include "trait.h"

namespace fallout {

#define SKILLS_MAX_USES_PER_DAY (3)
#define SKILLS_MAX_COST_LEVEL (512)
#define SKILLS_MIN_RAW_POINTS (-128)
#define SKILLS_MIN_VALUE (-999)

#define REPAIRABLE_DAMAGE_FLAGS_LENGTH (5)
#define HEALABLE_DAMAGE_FLAGS_LENGTH (5)

typedef struct SkillDescription {
    char* name;
    char* description;
    char* attributes;
    SkillDexFrameId frmId;
    int defaultValue;
    int statModifier;
    Stat stat1;
    Stat stat2;
    int baseValueMult;
    int experience;
    int gainXpFromSkillPenalty;
} SkillDescription;

static void _show_skill_use_messages(Object* obj, Skill skill, Object* target, int successCount, int skillBonus);
static void skillsInitDefaults();
static void skillsLoadCustomConfig();
static void skillsLoadCustomCosts(Config* config, Skill skill, const char* key);
static void skillsLoadCustomFormula(Config* config, Skill skill, const char* key);
static int skillGetCost(Skill skill, int skillValue);
static int skillGetFreeUsageSlot(Skill skill, Object* subject = nullptr);
static int skill_use_slot_clear();

// Damage flags which can be repaired using "Repair" skill.
//
// 0x4AA2F0
static const int gRepairableDamageFlags[REPAIRABLE_DAMAGE_FLAGS_LENGTH] = {
    DAM_BLIND,
    DAM_CRIP_ARM_LEFT,
    DAM_CRIP_ARM_RIGHT,
    DAM_CRIP_LEG_RIGHT,
    DAM_CRIP_LEG_LEFT,
};

// Damage flags which can be healed using "Doctor" skill.
//
// 0x4AA304
static const int gHealableDamageFlags[HEALABLE_DAMAGE_FLAGS_LENGTH] = {
    DAM_BLIND,
    DAM_CRIP_ARM_LEFT,
    DAM_CRIP_ARM_RIGHT,
    DAM_CRIP_LEG_RIGHT,
    DAM_CRIP_LEG_LEFT,
};

// 0x51D118 skill_data
static SkillDescription gSkillDescriptions[SKILL_COUNT] = {
    { nullptr, nullptr, nullptr, SkillDexFrameId::SmallGuns, 5, 4, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::BigGuns, 0, 2, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::EnergyWeapons, 0, 2, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Unarmed, 30, 2, STAT_AGILITY, STAT_STRENGTH, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::MeleeWeapons, 20, 2, STAT_AGILITY, STAT_STRENGTH, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Throwing, 0, 4, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::FirstAid, 0, 2, STAT_PERCEPTION, STAT_INTELLIGENCE, 1, 25, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Doctor, 5, 1, STAT_PERCEPTION, STAT_INTELLIGENCE, 1, 50, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Sneak, 5, 3, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Lockpick, 10, 1, STAT_PERCEPTION, STAT_AGILITY, 1, 25, 1 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Steal, 0, 3, STAT_AGILITY, STAT_INVALID, 1, 25, 1 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Traps, 10, 1, STAT_PERCEPTION, STAT_AGILITY, 1, 25, 1 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Science, 0, 4, STAT_INTELLIGENCE, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Repair, 0, 3, STAT_INTELLIGENCE, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Speech, 0, 5, STAT_CHARISMA, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Barter, 0, 4, STAT_CHARISMA, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Gambling, 0, 5, STAT_LUCK, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Outdoorsman, 0, 2, STAT_ENDURANCE, STAT_INTELLIGENCE, 1, 100, 0 },
};

static const SkillDescription defaultSkillDescriptions[SKILL_COUNT] = {
    { nullptr, nullptr, nullptr, SkillDexFrameId::SmallGuns, 5, 4, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::BigGuns, 0, 2, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::EnergyWeapons, 0, 2, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Unarmed, 30, 2, STAT_AGILITY, STAT_STRENGTH, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::MeleeWeapons, 20, 2, STAT_AGILITY, STAT_STRENGTH, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Throwing, 0, 4, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::FirstAid, 0, 2, STAT_PERCEPTION, STAT_INTELLIGENCE, 1, 25, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Doctor, 5, 1, STAT_PERCEPTION, STAT_INTELLIGENCE, 1, 50, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Sneak, 5, 3, STAT_AGILITY, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Lockpick, 10, 1, STAT_PERCEPTION, STAT_AGILITY, 1, 25, 1 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Steal, 0, 3, STAT_AGILITY, STAT_INVALID, 1, 25, 1 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Traps, 10, 1, STAT_PERCEPTION, STAT_AGILITY, 1, 25, 1 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Science, 0, 4, STAT_INTELLIGENCE, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Repair, 0, 3, STAT_INTELLIGENCE, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Speech, 0, 5, STAT_CHARISMA, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Barter, 0, 4, STAT_CHARISMA, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Gambling, 0, 5, STAT_LUCK, STAT_INVALID, 1, 0, 0 },
    { nullptr, nullptr, nullptr, SkillDexFrameId::Outdoorsman, 0, 2, STAT_ENDURANCE, STAT_INTELLIGENCE, 1, 100, 0 },
};

static double skillStatMultipliers[SKILL_COUNT][PRIMARY_STAT_COUNT];
static int skillCosts[SKILL_COUNT][SKILLS_MAX_COST_LEVEL];
static int tagSkillBonus = 20;
static bool tagPerkAppliesInitialBonus = false;
static bool tagSkillsDoublePointBonusDisabled = false;
static bool skillCostsBasedOnPoints = false;

// 0x51D430 gIsSteal
int _gIsSteal = 0;

// Something about stealing, base value?
//
// 0x51D434 gStealCount
int _gStealCount = 0;

// 0x51D438 gStealSize
int _gStealSize = 0;

// 0x667F98 timesSkillUsed
static int _timesSkillUsed[SKILL_COUNT][SKILLS_MAX_USES_PER_DAY];
static int gPlayerSkillUsage[kMaxPlayerActors - 1][SKILL_COUNT][SKILLS_MAX_USES_PER_DAY];

static int (*skillUsageRow(int slot))[SKILLS_MAX_USES_PER_DAY]
{
    return slot > 0 && slot < kMaxPlayerActors
        ? gPlayerSkillUsage[slot - 1] : _timesSkillUsed;
}

static int* skillUsageTimes(Skill skill, Object* subject)
{
    return skillUsageRow(playerActorSlotOf(subject != nullptr ? subject : gDude))[skill];
}

// 0x668070 tag_skill
static Skill gTaggedSkills[NUM_TAGGED_SKILLS];

// sfall's set_skill_max limit. Global scripts restore content-specific values
// after every game reset.
static int skillMaximum = 300;

// Tagged skills for EXTRA player actors, slots 1..kMaxPlayerActors-1 (index =
// slot - 1). Slot 0 is gTaggedSkills above — the same aliasing as the sheet's
// proto row, the PC-stat row and the trait row, for the same degeneracy reason
// (PLAYER_SHEET_DESIGN.md §2): with an empty registry no subject resolves here.
static Skill gPlayerActorTaggedSkills[kMaxPlayerActors - 1][NUM_TAGGED_SKILLS];

// The tagged-skill row for `subject`. THE resolver — nothing else may index
// either array. nullptr means "no subject in hand" and resolves to gDude, which
// is today's behavior verbatim and why the character-editor / selector / debug
// callers stay untouched.
static Skill* skillsTaggedRow(Object* subject)
{
    int slot = playerActorSlotOf(subject != nullptr ? subject : gDude);
    if (slot > 0) {
        return gPlayerActorTaggedSkills[slot - 1];
    }

    return gTaggedSkills;
}

struct PickpocketModifier {
    int maximum;
    int modifier;
};

static PickpocketModifier basePickpocketModifier = { 95, 0 };

// Runtime overrides are reapplied by scripts after loading a game.
static std::unordered_map<int, int> critterSkillMaximums;
static std::unordered_map<int, PickpocketModifier> critterPickpocketModifiers;

static int skillGetMaximum(Object* critter)
{
    auto it = critterSkillMaximums.find(critter->id);
    return it != critterSkillMaximums.end() ? it->second : skillMaximum;
}

static int skillApplyPickpocketModifier(Object* critter, int chance)
{
    auto it = critterPickpocketModifiers.find(critter->id);
    const auto& modifier = it != critterPickpocketModifiers.end() ? it->second : basePickpocketModifier;
    return std::min(chance + modifier.modifier, modifier.maximum);
}

// skill.msg
//
// 0x668080 skill_message_file
static MessageList gSkillsMessageList;

static void skillsInitDefaults()
{
    for (Skill skill = SKILL_FIRST; skill < SKILL_COUNT; skill++) {
        char* name = gSkillDescriptions[skill].name;
        char* description = gSkillDescriptions[skill].description;
        char* attributes = gSkillDescriptions[skill].attributes;

        gSkillDescriptions[skill] = defaultSkillDescriptions[skill];
        gSkillDescriptions[skill].name = name;
        gSkillDescriptions[skill].description = description;
        gSkillDescriptions[skill].attributes = attributes;

        for (Stat stat = STAT_FIRST; stat < PRIMARY_STAT_COUNT; stat++) {
            skillStatMultipliers[skill][stat] = 0.0;
        }

        SkillDescription* skillDescription = &(gSkillDescriptions[skill]);
        if (skillDescription->stat1 != STAT_INVALID) {
            skillStatMultipliers[skill][skillDescription->stat1] = skillDescription->statModifier;
        }

        if (skillDescription->stat2 != STAT_INVALID) {
            skillStatMultipliers[skill][skillDescription->stat2] = skillDescription->statModifier;
        }

        for (int level = 0; level < SKILLS_MAX_COST_LEVEL; level++) {
            skillCosts[skill][level] = skillsGetCost(level);
        }
    }

    tagSkillBonus = 20;
    tagPerkAppliesInitialBonus = false;
    tagSkillsDoublePointBonusDisabled = false;
    skillCostsBasedOnPoints = false;
}

static Stat skillStatFromConfigLetter(char ch)
{
    switch (ch) {
    case 's':
    case 'S':
        return STAT_STRENGTH;
    case 'p':
    case 'P':
        return STAT_PERCEPTION;
    case 'e':
    case 'E':
        return STAT_ENDURANCE;
    case 'c':
    case 'C':
        return STAT_CHARISMA;
    case 'i':
    case 'I':
        return STAT_INTELLIGENCE;
    case 'a':
    case 'A':
        return STAT_AGILITY;
    case 'l':
    case 'L':
        return STAT_LUCK;
    default:
        return STAT_INVALID;
    }
}

static void skillsLoadCustomConfig()
{
    char* skillsFile = nullptr;
    configGetString(&gSfallConfig, SFALL_CONFIG_MISC_KEY, SFALL_CONFIG_SKILLS_FILE_KEY, &skillsFile);
    if (skillsFile == nullptr || skillsFile[0] == '\0') {
        return;
    }

    ScopedConfig config { skillsFile, false };
    if (!config) {
        debugPrint("Skills config %s not found.\n", skillsFile);
        return;
    }

    int configuredTagSkillBonus = 0;
    if (configGetInt(config.get(), "Skills", "TagSkillBonus", &configuredTagSkillBonus) && configuredTagSkillBonus >= 0 && configuredTagSkillBonus <= 100) {
        tagSkillBonus = configuredTagSkillBonus;
    }

    int tagSkillMode = 0;
    configGetInt(config.get(), "Skills", "TagSkillMode", &tagSkillMode, 0);
    tagPerkAppliesInitialBonus = (tagSkillMode & 1) != 0;
    tagSkillsDoublePointBonusDisabled = (tagSkillMode & 2) != 0;

    int basedOnPoints = 0;
    configGetInt(config.get(), "Skills", "BasedOnPoints", &basedOnPoints, 0);
    skillCostsBasedOnPoints = basedOnPoints != 0;

    char key[32];
    for (Skill skill = SKILL_FIRST; skill < SKILL_COUNT; skill++) {
        snprintf(key, sizeof(key), "Skill%d", skill);
        skillsLoadCustomFormula(config.get(), skill, key);

        snprintf(key, sizeof(key), "SkillCost%d", skill);
        skillsLoadCustomCosts(config.get(), skill, key);

        snprintf(key, sizeof(key), "SkillBase%d", skill);
        configGetInt(config.get(), "Skills", key, &(gSkillDescriptions[skill].defaultValue), gSkillDescriptions[skill].defaultValue);

        int skillMulti = 0;
        snprintf(key, sizeof(key), "SkillMulti%d", skill);
        if (configGetInt(config.get(), "Skills", key, &skillMulti)) {
            if (skillMulti < 1) {
                skillMulti = 1;
            } else if (skillMulti > 10) {
                skillMulti = 10;
            }
            gSkillDescriptions[skill].baseValueMult = skillMulti;
        }

        snprintf(key, sizeof(key), "SkillImage%d", skill);
        configGetEnum<SkillDexFrameId>(config.get(), "Skills", key, &(gSkillDescriptions[skill].frmId), gSkillDescriptions[skill].frmId);
    }
}

static void skillsLoadCustomCosts(Config* config, Skill skill, const char* key)
{
    char* string = nullptr;
    if (!configGetString(config, "Skills", key, &string) || string == nullptr) {
        return;
    }

    char buffer[512];
    strncpy(buffer, string, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';

    int upto = 0;
    int price = 1;
    char* token = strtok(buffer, "|");
    while (token != nullptr && upto < SKILLS_MAX_COST_LEVEL) {
        if (token[0] != '\0') {
            int next = atoi(token);
            while (upto < next && upto < SKILLS_MAX_COST_LEVEL) {
                skillCosts[skill][upto++] = price;
            }
            price++;
        }
        token = strtok(nullptr, "|");
    }

    while (upto < SKILLS_MAX_COST_LEVEL) {
        skillCosts[skill][upto++] = price;
    }
}

static void skillsLoadCustomFormula(Config* config, Skill skill, const char* key)
{
    char* string = nullptr;
    if (!configGetString(config, "Skills", key, &string) || string == nullptr) {
        return;
    }

    for (Stat stat = STAT_FIRST; stat < PRIMARY_STAT_COUNT; stat++) {
        skillStatMultipliers[skill][stat] = 0.0;
    }

    gSkillDescriptions[skill].statModifier = 0;
    gSkillDescriptions[skill].stat1 = STAT_INVALID;
    gSkillDescriptions[skill].stat2 = STAT_INVALID;

    char buffer[64];
    strncpy(buffer, string, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';

    char* token = strtok(buffer, "|");
    while (token != nullptr) {
        if (strlen(token) >= 2) {
            Stat stat = skillStatFromConfigLetter(token[0]);
            if (stat != STAT_INVALID) {
                skillStatMultipliers[skill][stat] = atof(token + 1);
                if (gSkillDescriptions[skill].stat1 == STAT_INVALID) {
                    gSkillDescriptions[skill].stat1 = stat;
                } else if (gSkillDescriptions[skill].stat2 == STAT_INVALID) {
                    gSkillDescriptions[skill].stat2 = stat;
                }
            } else {
                debugPrint("Warning: Invalid SPECIAL stat '%c' in Skills config key %s.\n", token[0], key);
            }
        }
        token = strtok(nullptr, "|");
    }
}

// 0x4AA318
int skillsInit()
{
    skillsInitDefaults();

    if (!messageListInit(&gSkillsMessageList)) {
        return -1;
    }

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "skill.msg");

    if (!messageListLoad(&gSkillsMessageList, path)) {
        return -1;
    }

    for (Skill skill = SKILL_FIRST; skill < SKILL_COUNT; skill++) {
        MessageListItem messageListItem;

        messageListItem.num = 100 + skill;
        if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
            gSkillDescriptions[skill].name = messageListItem.text;
        }

        messageListItem.num = 200 + skill;
        if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
            gSkillDescriptions[skill].description = messageListItem.text;
        }

        messageListItem.num = 300 + skill;
        if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
            gSkillDescriptions[skill].attributes = messageListItem.text;
        }
    }

    skillsLoadCustomConfig();

    for (int index = 0; index < NUM_TAGGED_SKILLS; index++) {
        gTaggedSkills[index] = SKILL_INVALID;
    }

    // NOTE: Uninline.
    skill_use_slot_clear();

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_SKILL, &gSkillsMessageList);

    return 0;
}

// 0x4AA448
void skillsReset()
{
    skillMaximum = 300;
    basePickpocketModifier = { 95, 0 };
    critterSkillMaximums.clear();
    critterPickpocketModifiers.clear();

    for (int index = 0; index < NUM_TAGGED_SKILLS; index++) {
        gTaggedSkills[index] = SKILL_INVALID;
    }

    // NOTE: Uninline.
    skill_use_slot_clear();
}

// 0x4AA478
void skillsExit()
{
    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_SKILL, nullptr);
    messageListFree(&gSkillsMessageList);
}

// 0x4AA488
int skillsLoad(File* stream)
{
    return fileReadInt32EnumList<Skill>(stream, gTaggedSkills, NUM_TAGGED_SKILLS);
}

// 0x4AA4A8
int skillsSave(File* stream)
{
    return fileWriteInt32EnumList<Skill>(stream, gTaggedSkills, NUM_TAGGED_SKILLS);
}

// 0x4AA4C8
void protoCritterDataResetSkills(CritterProtoData* data)
{
    for (Skill skill = SKILL_FIRST; skill < SKILL_COUNT; skill++) {
        data->skills[skill] = 0;
    }
}

// 0x4AA4E4
void skillsSetTagged(Skill* skills, int count, Object* subject)
{
    Skill* row = skillsTaggedRow(subject);
    for (int index = 0; index < count; index++) {
        row[index] = skills[index];
    }
}

// Copy the host's tagged skills into every extra player actor's row — the fifth
// member of the seeding set (protoPlayerActorSheetsSeed, perkPlayerActorSeedRanks,
// pcPlayerActorSeedStats, traitsPlayerActorSeed). Tagged skills are chosen at
// character creation and co-op v1 is one authored character, so an extra must
// carry the host's or it is quietly ~20 points short on every skill the host
// tagged.
void skillsPlayerActorSeed()
{
    for (int slot = 1; slot < kMaxPlayerActors; slot++) {
        skillsPlayerActorSeedSlot(slot);
    }
}

// ONE slot, for the dynamic spawn-at-login path (ACCOUNT_IDENTITY_DESIGN.md §3).
// ⚠ Never call the bulk seeder above with players live (trap 1) — an extra would
// silently drop ~20 points on every skill it had tagged.
// ⚠ Takes an ACTOR SLOT (1..kMaxPlayerActors-1); the array is indexed slot-1.
void skillsPlayerActorSeedSlot(int slot)
{
    if (slot < 1 || slot >= kMaxPlayerActors) {
        return;
    }

    memset(gPlayerSkillUsage[slot - 1], 0, sizeof(gPlayerSkillUsage[slot - 1]));

    for (int index = 0; index < NUM_TAGGED_SKILLS; index++) {
        gPlayerActorTaggedSkills[slot - 1][index] = gTaggedSkills[index];
    }
}

// One actor's tagged skills (PLAYER_SHEET_DESIGN.md §5). Slot 0 is
// gTaggedSkills — the bare global skillsSave already writes.
static Skill* skillsTaggedRowForSlot(int slot)
{
    if (slot == 0) {
        return gTaggedSkills;
    }

    if (slot < 1 || slot >= kMaxPlayerActors) {
        return nullptr;
    }

    return gPlayerActorTaggedSkills[slot - 1];
}

int skillsPlayerActorTaggedRowWrite(File* stream, int slot)
{
    Skill* row = skillsTaggedRowForSlot(slot);
    if (row == nullptr) {
        return -1;
    }

    return fileWriteInt32List(stream, reinterpret_cast<int*>(row), NUM_TAGGED_SKILLS);
}

int skillsPlayerActorTaggedRowRead(File* stream, int slot)
{
    Skill* row = skillsTaggedRowForSlot(slot);
    if (row == nullptr) {
        return -1;
    }

    return fileReadInt32List(stream, reinterpret_cast<int*>(row), NUM_TAGGED_SKILLS);
}

// 0x4AA508
void skillsGetTagged(Skill* skills, int count, Object* subject)
{
    Skill* row = skillsTaggedRow(subject);
    for (int index = 0; index < count; index++) {
        skills[index] = row[index];
    }
}

// Ledger H-48 (extracted from the character editor's Tag! perk dialog):
// commit the picked skill as the Tag! perk's 4th tag. `taggedSkills` is the
// caller's working set of NUM_TAGGED_SKILLS entries (the editor's session
// copy); the pick lands in the reserved 4th slot and the whole set is
// committed.
void skillsTagPerkApply(Skill* taggedSkills, Skill skill)
{
    taggedSkills[3] = skill;
    skillsSetTagged(taggedSkills, NUM_TAGGED_SKILLS);
}

// 0x4AA52C
bool skillIsTagged(Skill skill, Object* subject)
{
    Skill* row = skillsTaggedRow(subject);
    return skill == row[0]
        || skill == row[1]
        || skill == row[2]
        || skill == row[3];
}

// 0x4AA558
int skillGetValue(Object* critter, Skill skill)
{
    if (!skillIsValid(skill)) {
        return -5;
    }

    const ProtoId protoId = critter;
    if (protoId.objectType() != OBJ_TYPE_CRITTER) {
        return 0;
    }

    Proto* proto;
    if (protoGetProto(protoId, &proto) == -1) {
        debugPrint("\nError: Failed to get a proto in skillGetValue for critter %d with a pid %d!", critter->id, protoId.pid());
        return -5;
    }

    int baseValue = proto->critter.data.skills[skill];
    int rawSkillPoints = baseValue;
    if (baseValue < 0) {
        baseValue = 0;
    }

    SkillDescription* skillDescription = &(gSkillDescriptions[skill]);

    double value = skillDescription->defaultValue + baseValue * skillDescription->baseValueMult;
    for (Stat stat = STAT_FIRST; stat < PRIMARY_STAT_COUNT; stat++) {
        value += critterGetStat(critter, stat) * skillStatMultipliers[skill][stat];
    }

    // EVERY player actor gets the PC skill treatment, not just the host: without
    // this an extra reads the raw proto value and is quietly ~14 points short on
    // a tagged skill, so every skill check it makes is wrong. playerActorIs IS
    // `critter == gDude` when no extras are registered, so this is unchanged for
    // single-player, the client and the golden probe.
    //
    // Perks, traits and tagged skills all resolve per-actor here.
    if (playerActorIs(critter)) {
        if (skillIsTagged(skill, critter)) {
            if (!tagSkillsDoublePointBonusDisabled) {
                value += baseValue * skillDescription->baseValueMult;
            }

            if (tagPerkAppliesInitialBonus || !perkGetRank(critter, PERK_TAG) || skill != skillsTaggedRow(critter)[3]) {
                value += tagSkillBonus;
            }
        }

        value += traitGetSkillModifier(skill, critter);
        value += perkGetSkillModifier(critter, skill);
        value += skillGetGameDifficultyModifier(skill);
    }

    if (rawSkillPoints < 0) {
        if (rawSkillPoints < SKILLS_MIN_RAW_POINTS) {
            rawSkillPoints = SKILLS_MIN_RAW_POINTS;
        }

        rawSkillPoints *= skillDescription->baseValueMult;
        if (skillIsTagged(skill, critter)) {
            rawSkillPoints *= 2;
        }

        value += rawSkillPoints;
    }

    int integerValue = static_cast<int>(value);
    if (rawSkillPoints < 0 && integerValue < 0) {
        if (integerValue < SKILLS_MIN_VALUE) {
            integerValue = SKILLS_MIN_VALUE;
        }
    }

    // sfall leaves negative skill values uncapped.
    if (rawSkillPoints >= 0 || integerValue >= 0) {
        integerValue = std::min(integerValue, skillGetMaximum(critter));
    }

    return integerValue;
}

void skillSetMaximum(int maximum)
{
    // Match sfall: out-of-range values restore the vanilla ceiling.
    skillMaximum = maximum >= 0 && maximum <= 300 ? maximum : 300;
}

void skillSetCritterMaximum(Object* critter, int maximum)
{
    assert(critter != nullptr);
    critterSkillMaximums[scriptsSetUniqueObjectId(critter)] = maximum;
}

void skillSetCritterPickpocketModifier(Object* critter, int maximum, int modifier)
{
    assert(critter != nullptr);
    critterPickpocketModifiers[scriptsSetUniqueObjectId(critter)] = { maximum, modifier };
}

void skillSetBasePickpocketModifier(int maximum, int modifier)
{
    basePickpocketModifier = { maximum, modifier };
}

void skillSetPickpocketMaximum(int maximum)
{
    skillSetBasePickpocketModifier(std::clamp(maximum, 0, 999), 0);
}

void skillsUpdateCritterId(int oldId, int newId)
{
    if (oldId == newId) {
        return;
    }

    auto skill = critterSkillMaximums.extract(oldId);
    if (!skill.empty()) {
        critterSkillMaximums.insert_or_assign(newId, skill.mapped());
    }

    auto pickpocket = critterPickpocketModifiers.extract(oldId);
    if (!pickpocket.empty()) {
        critterPickpocketModifiers.insert_or_assign(newId, pickpocket.mapped());
    }
}

// 0x4AA654
int skillGetDefaultValue(Skill skill)
{
    return skillIsValid(skill) ? gSkillDescriptions[skill].defaultValue : -5;
}

// 0x4AA6BC
int skillAdd(Object* obj, Skill skill)
{
    if (obj != gDude) {
        return -5;
    }

    if (!skillIsValid(skill)) {
        return -5;
    }

    int unspentSp = pcGetStat(PC_STAT_UNSPENT_SKILL_POINTS);
    if (unspentSp <= 0) {
        return -4;
    }

    int skillValue = skillGetValue(obj, skill);
    if (skillValue >= skillGetMaximum(obj)) {
        return -3;
    }

    Proto* proto;
    if (protoGetProto(obj, &proto) == -1) {
        return -5;
    }

    // NOTE: Uninline.
    int costValue = skillValue;
    if (skillCostsBasedOnPoints) {
        costValue = proto->critter.data.skills[skill];
    }

    int requiredSp = skillGetCost(skill, costValue);

    if (unspentSp < requiredSp) {
        return -4;
    }

    int rc = pcSetStat(PC_STAT_UNSPENT_SKILL_POINTS, unspentSp - requiredSp);
    if (rc == 0) {
        proto->critter.data.skills[skill] += 1;
    }

    return rc;
}

// 0x4AA7F8
int skillAddForce(Object* obj, Skill skill)
{
    if (obj != gDude) {
        return -5;
    }

    if (!skillIsValid(skill)) {
        return -5;
    }

    if (skillGetValue(obj, skill) >= skillGetMaximum(obj)) {
        return -3;
    }

    Proto* proto;
    if (protoGetProto(obj, &proto) == -1) {
        return -5;
    }

    proto->critter.data.skills[skill] += 1;

    // Skill row is per-actor sheet state written directly here (not via a hooked
    // stat setter) — stream it so a book/quest bump shows on the actor's client.
    playerSheetMarkDirty(obj);

    return 0;
}

// Returns the cost of raising skill value in skill points.
//
// 0x4AA87C
int skillsGetCost(int skillValue)
{
    if (skillValue >= 201) {
        return 6;
    } else if (skillValue >= 176) {
        return 5;
    } else if (skillValue >= 151) {
        return 4;
    } else if (skillValue >= 126) {
        return 3;
    } else if (skillValue >= 101) {
        return 2;
    } else {
        return 1;
    }
}

static int skillGetCost(Skill skill, int skillValue)
{
    if (!skillIsValid(skill)) {
        return skillsGetCost(skillValue);
    }

    int costIndex = skillValue;
    if (costIndex < 0) {
        costIndex = 0;
    } else if (costIndex >= SKILLS_MAX_COST_LEVEL) {
        costIndex = SKILLS_MAX_COST_LEVEL - 1;
    }

    return skillCosts[skill][costIndex];
}

// Decrements specified skill value by one, returning appropriate amount as
// unspent skill points.
//
// 0x4AA8C4
int skillSub(Object* critter, Skill skill)
{
    if (critter != gDude) {
        return -5;
    }

    if (!skillIsValid(skill)) {
        return -5;
    }

    int unspentSp = pcGetStat(PC_STAT_UNSPENT_SKILL_POINTS);

    Proto* proto;
    if (protoGetProto(critter, &proto) == -1) {
        return -5;
    }

    if (proto->critter.data.skills[skill] <= 0) {
        return -2;
    }

    // NOTE: Uninline.
    int costValue;
    if (skillCostsBasedOnPoints) {
        costValue = proto->critter.data.skills[skill] - 1;
    } else {
        proto->critter.data.skills[skill] -= 1;
        costValue = skillGetValue(critter, skill);
        proto->critter.data.skills[skill] += 1;
    }

    int requiredSp = skillGetCost(skill, costValue);

    int newUnspentSp = unspentSp + requiredSp;
    int rc = pcSetStat(PC_STAT_UNSPENT_SKILL_POINTS, newUnspentSp);
    if (rc != 0) {
        return rc;
    }

    proto->critter.data.skills[skill] -= 1;

    if (skillIsTagged(skill, critter)) {
        int oldSkillCost = skillsGetCost(costValue);
        int newSkillCost = skillsGetCost(skillGetValue(critter, skill));
        if (oldSkillCost != newSkillCost) {
            rc = pcSetStat(PC_STAT_UNSPENT_SKILL_POINTS, newUnspentSp - 1);
            if (rc != 0) {
                return rc;
            }
        }
    }

    if (proto->critter.data.skills[skill] < 0) {
        proto->critter.data.skills[skill] = 0;
    }

    return 0;
}

// Decrements specified skill value by one.
//
// 0x4AAA34
int skillSubForce(Object* obj, Skill skill)
{
    Proto* proto;

    if (obj != gDude) {
        return -5;
    }

    if (!skillIsValid(skill)) {
        return -5;
    }

    if (protoGetProto(obj, &proto) == -1) {
        return -5;
    }

    if (proto->critter.data.skills[skill] <= 0) {
        return -2;
    }

    proto->critter.data.skills[skill] -= 1;

    return 0;
}

// 0x4AAAA4
Roll skillRoll(Object* critter, Skill skill, int modifier, int* howMuch)
{
    if (!skillIsValid(skill)) {
        return Roll::Failure;
    }

    if (playerActorIs(critter) && skill != SKILL_STEAL) {
        // The acting player is a candidate for their own roll (see party_member.h): an
        // extra used to be replaced by whichever companion was best, even when the extra
        // was the best in the group.
        Object* partyMember = partyMemberGetBestInSkill(skill, critter);
        if (partyMember != nullptr) {
            if (partyMemberGetBestSkill(partyMember) == skill) {
                critter = partyMember;
            }
        }
    }

    int skillValue = skillGetValue(critter, skill);

    // The sneaking-thief bonus belongs to the thief — and now that stealing is a
    // real server-side session (inventory_ui.cc stealSessionOpen), an EXTRA sneaking
    // up on a mark actually collects it.
    if (playerActorIs(critter) && skill == SKILL_STEAL) {
        if (dudeHasState(DUDE_STATE_SNEAKING, critter)) {
            if (dudeIsSneaking(critter)) {
                skillValue += 30;
            }
        }
    }

    int criticalChance = critterGetStat(critter, STAT_CRITICAL_CHANCE);
    return randomRoll(skillValue + modifier, criticalChance, howMuch);
}

// 0x4AAB9C
char* skillGetName(Skill skill)
{
    return skillIsValid(skill) ? gSkillDescriptions[skill].name : nullptr;
}

// 0x4AABC0
char* skillGetDescription(Skill skill)
{
    return skillIsValid(skill) ? gSkillDescriptions[skill].description : nullptr;
}

// 0x4AABE4
char* skillGetAttributes(Skill skill)
{
    return skillIsValid(skill) ? gSkillDescriptions[skill].attributes : nullptr;
}

// 0x4AAC08
SkillDexFrmId skillGetFrmId(Skill skill)
{
    return skillIsValid(skill) ? gSkillDescriptions[skill].frmId : SkillDexFrameId::Invalid;
}

// 0x4AAC2C
static void _show_skill_use_messages(Object* obj, Skill skill, Object* target, int successCount, int skillBonus)
{
    // Any player actor earns skill-use XP; `obj` was already the subject, the
    // function just threw it away and asked gDude. playerActorIs IS
    // `obj == gDude` with an empty registry.
    if (!playerActorIs(obj)) {
        return;
    }

    if (successCount <= 0) {
        return;
    }

    SkillDescription* skillDescription = &(gSkillDescriptions[skill]);

    int baseExperience = skillDescription->experience;
    if (baseExperience == 0) {
        return;
    }

    if (skillDescription->gainXpFromSkillPenalty && skillBonus < 0) {
        baseExperience += abs(skillBonus);
    }

    int xpToAdd = successCount * baseExperience;

    // Everyone this award pays, once each (stat.h, party experience). Not shared,
    // that is `obj` alone and this is the single award it always was.
    PartyXpShare shares[kMaxPlayerActors];
    int shareCount = pcPartyXpAward(xpToAdd, obj, "skill", shares);

    for (int index = 0; index < shareCount; index++) {
        Object* recipient = shares[index].actor;

        // The award is the actor's and so is the line — addressed, so an extra player
        // honing a skill hears about it on their own screen instead of paying the host's.
        if (recipient == obj) {
            MessageListItem messageListItem;
            messageListItem.num = 505; // You earn %d XP for honing your skills
            if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                char text[60];
                snprintf(text, sizeof(text), messageListItem.text, shares[index].gained);
                presenter()->consoleMessageStyled(obj->netId, kMsgChannelReward, text);
            }
        } else {
            // A teammate's share. The vanilla line would tell them they honed a
            // skill they never touched, so theirs names who did.
            char text[128];
            snprintf(text, sizeof(text), "You earn %d XP from %s honing a skill.",
                shares[index].gained, critterGetName(obj));
            presenter()->consoleMessageStyled(recipient->netId, kMsgChannelReward, text);
        }
    }
}

// skill_use
// 0x4AAD08
int skillUse(Object* obj, Object* target, Skill skill, int skillBonus)
{
    int hookResult = scriptHooks_UseSkill(obj, target, skill, skillBonus);
    if (hookResult != -1) {
        return hookResult;
    }

    MessageListItem messageListItem;
    char text[60];

    bool giveExp = true;
    int currentHp = critterGetStat(target, STAT_CURRENT_HIT_POINTS);
    int maximumHp = critterGetStat(target, STAT_MAXIMUM_HIT_POINTS);

    int hpToHeal = 0;
    int maximumHpToHeal = 0;
    int minimumHpToHeal = 0;

    if (playerActorIs(obj)) {
        if (skill == SKILL_FIRST_AID || skill == SKILL_DOCTOR) {
            int healerRank = perkGetRank(obj, PERK_HEALER);
            minimumHpToHeal = perkGetHealerMinBonus() * healerRank;
            maximumHpToHeal = perkGetHealerMaxBonus() * healerRank;
        }
    }

    int skillOrCritSuccessBonus = critterGetStat(obj, STAT_CRITICAL_CHANCE) + skillBonus;

    int damageHealingAttempts = 1;
    int successCount = 0;
    bool skillUseSlotAdded = 0;

    switch (skill) {
    case SKILL_FIRST_AID:
        if (skillGetFreeUsageSlot(SKILL_FIRST_AID, obj) == -1) {
            // 590: You've taxed your ability with that skill. Wait a while.
            // 591: You're too tired.
            // 592: The strain might kill you.
            messageListItem.num = 590 + randomBetween(0, 2);
            if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }

            return -1;
        }

        if (critterIsDead(target)) {
            // Dedicated co-op: a passed medical skill check can revive a dead PLAYER,
            // matching the healing-item revive seam. This belongs here rather than in
            // the wire handler: skillUse is the authoritative roll and therefore keeps
            // the ordinary skill value, critical chance, daily-use slot, XP and time
            // rules. NPC corpses and single-player retain vanilla's refusal below.
            if (serverDedicatedActive() && playerActorIs(target)) {
                Roll roll = critterGetBodyType(target) == BODY_TYPE_ROBOTIC
                    ? Roll::Failure
                    : skillRoll(obj, skill, skillOrCritSuccessBonus, &hpToHeal);
                if ((roll == Roll::Success || roll == Roll::CriticalSuccess)
                    && critterRevive(target, obj)) {
                    skillUpdateLastUse(SKILL_FIRST_AID, obj);
                    successCount = 1;
                    char line[128];
                    snprintf(line, sizeof(line), "%s revived %s with First Aid.",
                        critterGetName(obj), critterGetName(target));
                    presenter()->consoleMessageStyled(target->netId, kMsgChannelSystem, line);
                } else {
                    messageListItem.num = 503; // You fail to do any healing.
                    if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                        presenter()->consoleMessage(messageListItem.text);
                    }
                }
                if (playerActorIs(obj)) {
                    gameTimeAddSeconds(1800);
                }
                break;
            }
            // 512: You can't heal the dead.
            // 513: Let the dead rest in peace.
            // 514: It's dead, get over it.
            messageListItem.num = 512 + randomBetween(0, 2);
            if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                debugPrint("%s", messageListItem.text);
            }

            break;
        }

        if (currentHp < maximumHp) {
            presenter()->screenFadeOut(obj->netId);

            Roll roll;
            if (critterGetBodyType(target) == BODY_TYPE_ROBOTIC) {
                roll = Roll::Failure;
            } else {
                roll = skillRoll(obj, skill, skillOrCritSuccessBonus, &hpToHeal);
            }

            if (roll == Roll::Success || roll == Roll::CriticalSuccess) {
                hpToHeal = randomBetween(minimumHpToHeal + 1, maximumHpToHeal + 5);
                critterAdjustHitPoints(target, hpToHeal);

                if (obj == gDude) {
                    // You heal %d hit points.
                    messageListItem.num = 500;
                    if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                        return -1;
                    }

                    if (maximumHp - currentHp < hpToHeal) {
                        hpToHeal = maximumHp - currentHp;
                    }

                    snprintf(text, sizeof(text), messageListItem.text, hpToHeal);
                    presenter()->consoleMessage(text);
                }

                target->data.critter.combat.maneuver &= ~CRITTER_MANUEVER_FLEEING;

                skillUpdateLastUse(SKILL_FIRST_AID, obj);

                successCount = 1;

                if (target == gDude) {
                    presenter()->hudHitPoints(true);
                }
            } else {
                // You fail to do any healing.
                messageListItem.num = 503;
                if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                    return -1;
                }

                snprintf(text, sizeof(text), messageListItem.text, hpToHeal);
                presenter()->consoleMessage(text);
            }

            scriptsExecMapUpdateProc();
            presenter()->screenFadeIn(obj->netId);
        } else {
            if (obj == gDude) {
                // 501: You look healty already
                // 502: %s looks healthy already
                messageListItem.num = (target == gDude ? 501 : 502);
                if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                    return -1;
                }

                if (target == gDude) {
                    stringCopy(text, messageListItem.text);
                } else {
                    snprintf(text, sizeof(text), messageListItem.text, objectGetName(target));
                }

                presenter()->consoleMessage(text);
                giveExp = false;
            }
        }

        if (playerActorIs(obj)) {
            gameTimeAddSeconds(1800);
        }

        break;
    case SKILL_DOCTOR:
        if (skillGetFreeUsageSlot(SKILL_DOCTOR, obj) == -1) {
            // 590: You've taxed your ability with that skill. Wait a while.
            // 591: You're too tired.
            // 592: The strain might kill you.
            messageListItem.num = 590 + randomBetween(0, 2);
            if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }

            return -1;
        }

        if (critterIsDead(target)) {
            // Same co-op policy as First Aid, but use Doctor's own vanilla roll shape
            // and one-hour time cost. A successful check revives at exactly 1 HP; it
            // does not also perform the normal Doctor heal/limb-repair pass.
            if (serverDedicatedActive() && playerActorIs(target)) {
                Roll roll = Roll::Failure;
                if (critterGetBodyType(target) != BODY_TYPE_ROBOTIC) {
                    int skillValue = skillGetValue(obj, skill);
                    roll = randomRoll(skillValue, skillOrCritSuccessBonus, &hpToHeal);
                }
                if ((roll == Roll::Success || roll == Roll::CriticalSuccess)
                    && critterRevive(target, obj)) {
                    skillUpdateLastUse(SKILL_DOCTOR, obj);
                    successCount = 1;
                    char line[128];
                    snprintf(line, sizeof(line), "%s revived %s with Doctor.",
                        critterGetName(obj), critterGetName(target));
                    presenter()->consoleMessageStyled(target->netId, kMsgChannelSystem, line);
                } else {
                    messageListItem.num = 503; // You fail to do any healing.
                    if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                        presenter()->consoleMessage(messageListItem.text);
                    }
                }
                if (playerActorIs(obj)) {
                    gameTimeAddSeconds(3600);
                }
                break;
            }
            // 512: You can't heal the dead.
            // 513: Let the dead rest in peace.
            // 514: It's dead, get over it.
            messageListItem.num = 512 + randomBetween(0, 2);
            if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
            break;
        }

        if (currentHp < maximumHp || critterIsCrippled(target)) {
            presenter()->screenFadeOut(obj->netId);

            if (critterGetBodyType(target) != BODY_TYPE_ROBOTIC && critterIsCrippled(target)) {
                Dam flags[HEALABLE_DAMAGE_FLAGS_LENGTH];
                memcpy(flags, gHealableDamageFlags, sizeof(gHealableDamageFlags));

                for (int index = 0; index < HEALABLE_DAMAGE_FLAGS_LENGTH; index++) {
                    if ((target->data.critter.combat.results & flags[index]) != 0) {
                        damageHealingAttempts++;

                        Roll roll = skillRoll(obj, skill, skillOrCritSuccessBonus, &hpToHeal);

                        // 530: damaged eye
                        // 531: crippled left arm
                        // 532: crippled right arm
                        // 533: crippled right leg
                        // 534: crippled left leg
                        messageListItem.num = 530 + index;
                        if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                            return -1;
                        }

                        MessageListItem prefix;

                        if (roll == Roll::Success || roll == Roll::CriticalSuccess) {
                            target->data.critter.combat.results &= ~flags[index];
                            target->data.critter.combat.maneuver &= ~CRITTER_MANUEVER_FLEEING;

                            // 520: You heal your %s.
                            // 521: You heal the %s.
                            prefix.num = (target == gDude ? 520 : 521);

                            skillUpdateLastUse(SKILL_DOCTOR, obj);

                            successCount = 1;
                            skillUseSlotAdded = 1;
                        } else {
                            // 525: You fail to heal your %s.
                            // 526: You fail to heal the %s.
                            prefix.num = (target == gDude ? 525 : 526);
                        }

                        if (!messageListGetItem(&gSkillsMessageList, &prefix)) {
                            return -1;
                        }

                        snprintf(text, sizeof(text), prefix.text, messageListItem.text);
                        presenter()->consoleMessage(text);
                        _show_skill_use_messages(obj, skill, target, successCount, skillBonus);

                        giveExp = false;
                    }
                }
            }

            Roll roll;
            if (critterGetBodyType(target) == BODY_TYPE_ROBOTIC) {
                roll = Roll::Failure;
            } else {
                int skillValue = skillGetValue(obj, skill);
                roll = randomRoll(skillValue, skillOrCritSuccessBonus, &hpToHeal);
            }

            if (roll == Roll::Success || roll == Roll::CriticalSuccess) {
                hpToHeal = randomBetween(minimumHpToHeal + 4, maximumHpToHeal + 10);
                critterAdjustHitPoints(target, hpToHeal);

                if (obj == gDude) {
                    // You heal %d hit points.
                    messageListItem.num = 500;
                    if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                        return -1;
                    }

                    if (maximumHp - currentHp < hpToHeal) {
                        hpToHeal = maximumHp - currentHp;
                    }
                    snprintf(text, sizeof(text), messageListItem.text, hpToHeal);
                    presenter()->consoleMessage(text);
                }

                if (!skillUseSlotAdded) {
                    skillUpdateLastUse(SKILL_DOCTOR, obj);
                }

                target->data.critter.combat.maneuver &= ~CRITTER_MANUEVER_FLEEING;

                if (target == gDude) {
                    presenter()->hudHitPoints(true);
                }

                successCount = 1;
                _show_skill_use_messages(obj, skill, target, successCount, skillBonus);
                scriptsExecMapUpdateProc();
                presenter()->screenFadeIn(obj->netId);

                giveExp = false;
            } else {
                // You fail to do any healing.
                messageListItem.num = 503;
                if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                    return -1;
                }

                snprintf(text, sizeof(text), messageListItem.text, hpToHeal);
                presenter()->consoleMessage(text);

                scriptsExecMapUpdateProc();
                presenter()->screenFadeIn(obj->netId);
            }
        } else {
            if (obj == gDude) {
                // 501: You look healty already
                // 502: %s looks healthy already
                messageListItem.num = (target == gDude ? 501 : 502);
                if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                    return -1;
                }

                if (target == gDude) {
                    stringCopy(text, messageListItem.text);
                } else {
                    snprintf(text, sizeof(text), messageListItem.text, objectGetName(target));
                }

                presenter()->consoleMessage(text);

                giveExp = false;
            }
        }

        if (playerActorIs(obj)) {
            gameTimeAddSeconds(3600 * damageHealingAttempts);
        }

        break;
    case SKILL_SNEAK:
    case SKILL_LOCKPICK:
        break;
    case SKILL_STEAL:
        scriptsRequestStealing(obj, target);
        break;
    case SKILL_TRAPS:
        messageListItem.num = 551; // You fail to find any traps.
        if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
            presenter()->consoleMessage(messageListItem.text);
        }

        return -1;
    case SKILL_SCIENCE:
        messageListItem.num = 552; // You fail to learn anything.
        if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
            presenter()->consoleMessage(messageListItem.text);
        }

        return -1;
    case SKILL_REPAIR:
        if (critterGetBodyType(target) != BODY_TYPE_ROBOTIC) {
            // You cannot repair that.
            messageListItem.num = 553;
            if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
            return -1;
        }

        if (skillGetFreeUsageSlot(SKILL_REPAIR, obj) == -1) {
            // 590: You've taxed your ability with that skill. Wait a while.
            // 591: You're too tired.
            // 592: The strain might kill you.
            messageListItem.num = 590 + randomBetween(0, 2);
            if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
            return -1;
        }

        if (critterIsDead(target)) {
            // The robotic unit is beyond repair.
            messageListItem.num = 601;
            if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                presenter()->consoleMessage(messageListItem.text);
            }
            break;
        }

        if (currentHp < maximumHp || critterIsCrippled(target)) {
            Dam flags[REPAIRABLE_DAMAGE_FLAGS_LENGTH];
            memcpy(flags, gRepairableDamageFlags, sizeof(gRepairableDamageFlags));

            presenter()->screenFadeOut(obj->netId);

            for (int index = 0; index < REPAIRABLE_DAMAGE_FLAGS_LENGTH; index++) {
                if ((target->data.critter.combat.results & flags[index]) != 0) {
                    damageHealingAttempts++;

                    Roll roll = skillRoll(obj, skill, skillOrCritSuccessBonus, &hpToHeal);

                    // 530: damaged eye
                    // 531: crippled left arm
                    // 532: crippled right arm
                    // 533: crippled right leg
                    // 534: crippled left leg
                    messageListItem.num = 530 + index;
                    if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                        return -1;
                    }

                    MessageListItem prefix;

                    if (roll == Roll::Success || roll == Roll::CriticalSuccess) {
                        target->data.critter.combat.results &= ~flags[index];
                        target->data.critter.combat.maneuver &= ~CRITTER_MANUEVER_FLEEING;

                        // 520: You heal your %s.
                        // 521: You heal the %s.
                        prefix.num = (target == gDude ? 520 : 521);
                        skillUpdateLastUse(SKILL_REPAIR, obj);

                        successCount = 1;
                        skillUseSlotAdded = 1;
                    } else {
                        // 525: You fail to heal your %s.
                        // 526: You fail to heal the %s.
                        prefix.num = (target == gDude ? 525 : 526);
                    }

                    if (!messageListGetItem(&gSkillsMessageList, &prefix)) {
                        return -1;
                    }

                    snprintf(text, sizeof(text), prefix.text, messageListItem.text);
                    presenter()->consoleMessage(text);

                    _show_skill_use_messages(obj, skill, target, successCount, skillBonus);
                    giveExp = false;
                }
            }

            int skillValue = skillGetValue(obj, skill);
            Roll roll = randomRoll(skillValue, skillOrCritSuccessBonus, &hpToHeal);

            if (roll == Roll::Success || roll == Roll::CriticalSuccess) {
                hpToHeal = randomBetween(minimumHpToHeal + 4, maximumHpToHeal + 10);
                critterAdjustHitPoints(target, hpToHeal);

                if (obj == gDude) {
                    // You heal %d hit points.
                    messageListItem.num = 500;
                    if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                        return -1;
                    }

                    if (maximumHp - currentHp < hpToHeal) {
                        hpToHeal = maximumHp - currentHp;
                    }
                    snprintf(text, sizeof(text), messageListItem.text, hpToHeal);
                    presenter()->consoleMessage(text);
                }

                if (!skillUseSlotAdded) {
                    skillUpdateLastUse(SKILL_REPAIR, obj);
                }

                target->data.critter.combat.maneuver &= ~CRITTER_MANUEVER_FLEEING;

                if (target == gDude) {
                    presenter()->hudHitPoints(true);
                }

                successCount = 1;
                _show_skill_use_messages(obj, skill, target, successCount, skillBonus);
                scriptsExecMapUpdateProc();
                presenter()->screenFadeIn(obj->netId);

                giveExp = false;
            } else {
                // You fail to do any healing.
                messageListItem.num = 503;
                if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                    return -1;
                }

                snprintf(text, sizeof(text), messageListItem.text, hpToHeal);
                presenter()->consoleMessage(text);

                scriptsExecMapUpdateProc();
                presenter()->screenFadeIn(obj->netId);
            }
        } else {
            if (obj == gDude) {
                // 501: You look healty already
                // 502: %s looks healthy already
                messageListItem.num = (target == gDude ? 501 : 502);
                if (!messageListGetItem(&gSkillsMessageList, &messageListItem)) {
                    return -1;
                }

                snprintf(text, sizeof(text), messageListItem.text, objectGetName(target));
                presenter()->consoleMessage(text);

                giveExp = false;
            }
        }

        if (playerActorIs(obj)) {
            gameTimeAddSeconds(1800 * damageHealingAttempts);
        }

        break;
    default:
        messageListItem.num = 510; // skill_use: invalid skill used.
        if (messageListGetItem(&gSkillsMessageList, &messageListItem)) {
            debugPrint("%s", messageListItem.text);
        }

        return -1;
    }

    if (giveExp) {
        _show_skill_use_messages(obj, skill, target, successCount, skillBonus);
    }

    if (skill == SKILL_FIRST_AID || skill == SKILL_DOCTOR) {
        scriptsExecMapUpdateProc();
    }

    return 0;
}

// 0x4ABBE4
SkillStealResult skillsPerformStealing(Object* thief, Object* target, Object* item, int quantity, bool isPlanting, int* xpOverride)
{
    assert(thief != nullptr);
    assert(target != nullptr);
    assert(item != nullptr);
    assert(quantity >= 0);
    assert(xpOverride != nullptr);

    *xpOverride = -1;

    int hookXpOverride = -1;
    int hookResult = scriptHooks_Steal(thief, target, item, isPlanting, quantity, &hookXpOverride);
    if (hookXpOverride >= 0) {
        *xpOverride = hookXpOverride;
    }

    if (hookResult == static_cast<int>(SkillStealResult::Fail)) {
        return SkillStealResult::Fail;
    }

    if (hookResult == static_cast<int>(SkillStealResult::Success) || hookResult == static_cast<int>(SkillStealResult::Caught)) {
        return static_cast<SkillStealResult>(hookResult);
    }

    int howMuch;

    int stealModifier = -_gStealCount + 1;

    if (thief != gDude || !perkHasRank(thief, PERK_PICKPOCKET)) {
        // -4% per item size
        stealModifier -= 4 * itemGetSize(item);

        if (FrmId(target).objectType() == OBJ_TYPE_CRITTER) {
            // check facing: -25% if face to face
            if (_is_hit_from_front(thief, target)) {
                stealModifier -= 25;
            }
        }
    }

    if ((target->data.critter.combat.results & (DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN)) != 0) {
        stealModifier += 20;
    }

    int stealChance = skillApplyPickpocketModifier(thief, stealModifier + skillGetValue(thief, SKILL_STEAL));

    Roll stealRoll;
    if (thief == gDude && objectIsPartyMember(target)) {
        stealRoll = Roll::CriticalSuccess;
    } else {
        int criticalChance = critterGetStat(thief, STAT_CRITICAL_CHANCE);
        stealRoll = randomRoll(stealChance, criticalChance, &howMuch);
    }

    Roll catchRoll;
    if (stealRoll == Roll::CriticalSuccess) {
        catchRoll = Roll::CriticalFailure;
    } else if (stealRoll == Roll::CriticalFailure) {
        catchRoll = Roll::Success;
    } else {
        int catchChance;
        if (ProtoId(target).objectType() == OBJ_TYPE_CRITTER) {
            catchChance = skillGetValue(target, SKILL_STEAL) - stealModifier;
        } else {
            catchChance = 30 - stealModifier;
        }

        catchRoll = randomRoll(catchChance, 0, &howMuch);
    }

    // CE: skip "You steal/plant the..." messages when using steal to trade with companions
    bool skipMessages = objectIsPartyMember(target);
    MessageListItem messageListItem;
    char text[60];

    if (catchRoll != Roll::Success && catchRoll != Roll::CriticalSuccess) {
        // 571: You steal the %s.
        // 573: You plant the %s.
        messageListItem.num = isPlanting ? 573 : 571;
        if (!skipMessages && messageListGetItem(&gSkillsMessageList, &messageListItem)) {
            snprintf(text, sizeof(text), messageListItem.text, objectGetName(item));
            presenter()->consoleMessageFor(playerActorIs(thief) ? thief->netId : 0, text); // addressed: it says "you"
        }

        return SkillStealResult::Success;
    } else {
        // 570: You're caught stealing the %s.
        // 572: You're caught planting the %s.
        messageListItem.num = isPlanting ? 572 : 570;
        if (!skipMessages && messageListGetItem(&gSkillsMessageList, &messageListItem)) {
            snprintf(text, sizeof(text), messageListItem.text, objectGetName(item));
            presenter()->consoleMessageFor(playerActorIs(thief) ? thief->netId : 0, text); // addressed: it says "you"
        }

        return SkillStealResult::Caught;
    }
}

// 0x4ABDEC
int skillGetGameDifficultyModifier(Skill skill)
{
    switch (skill) {
    case SKILL_FIRST_AID:
    case SKILL_DOCTOR:
    case SKILL_SNEAK:
    case SKILL_LOCKPICK:
    case SKILL_STEAL:
    case SKILL_TRAPS:
    case SKILL_SCIENCE:
    case SKILL_REPAIR:
    case SKILL_SPEECH:
    case SKILL_BARTER:
    case SKILL_GAMBLING:
    case SKILL_OUTDOORSMAN: {
        GameDifficulty gameDifficulty = settingsGameDifficultyInForce();

        if (gameDifficulty == GAME_DIFFICULTY_HARD) {
            return -10;
        } else if (gameDifficulty == GAME_DIFFICULTY_EASY) {
            return 20;
        }
    }
    default:
        return 0;
    }
}

// 0x4ABE44
static int skillGetFreeUsageSlot(Skill skill, Object* subject)
{
    int* times = skillUsageTimes(skill, subject);
    for (int slot = 0; slot < SKILLS_MAX_USES_PER_DAY; slot++) {
        if (times[slot] == 0) {
            return slot;
        }
    }

    unsigned int time = gameTimeGetTime();
    int hoursSinceLastUsage = (time - times[0]) / GAME_TIME_TICKS_PER_HOUR;
    if (hoursSinceLastUsage <= 24) {
        return -1;
    }

    return SKILLS_MAX_USES_PER_DAY - 1;
}

// 0x4ABEB8
int skillUpdateLastUse(Skill skill, Object* subject)
{
    if (!skillIsValid(skill)) {
        return -1;
    }
    int* times = skillUsageTimes(skill, subject);
    int slot = skillGetFreeUsageSlot(skill, subject);
    if (slot == -1) {
        return -1;
    }

    if (times[slot] != 0) {
        for (int i = 0; i < slot; i++) {
            times[i] = times[i + 1];
        }
    }

    times[slot] = gameTimeGetTime();

    return 0;
}

int skillGetUsesToday(Skill skill, Object* subject)
{
    if (!skillIsValid(skill)) {
        return 0;
    }

    int* times = skillUsageTimes(skill, subject);
    int uses = 0;
    for (int slot = 0; slot < SKILLS_MAX_USES_PER_DAY; slot++) {
        if (times[slot] != 0) {
            uses++;
        }
    }
    return uses;
}

// NOTE: Inlined.
//
// 0x4ABF24
int skill_use_slot_clear()
{
    memset(_timesSkillUsed, 0, sizeof(_timesSkillUsed));
    memset(gPlayerSkillUsage, 0, sizeof(gPlayerSkillUsage));
    return 0;
}

// An extra player's usage is saved in its own tail section of the save appendix
// (player_sheet.cc, 'PASU'), never in the sheet block: that block is also what a client
// is sent, and no client reads this table. The host's stays in the vanilla
// skillsUsageSave section.
int skillsUsageRowWrite(File* stream, int slot)
{
    if (slot < 0 || slot >= kMaxPlayerActors) return -1;
    return fileWriteInt32List(stream, (int*)skillUsageRow(slot), SKILL_COUNT * SKILLS_MAX_USES_PER_DAY);
}

int skillsUsageRowRead(File* stream, int slot)
{
    if (slot < 0 || slot >= kMaxPlayerActors) return -1;
    return fileReadInt32List(stream, (int*)skillUsageRow(slot), SKILL_COUNT * SKILLS_MAX_USES_PER_DAY);
}

// 0x4ABF3C
int skillsUsageSave(File* stream)
{
    return fileWriteInt32List(stream, (int*)_timesSkillUsed, SKILL_COUNT * SKILLS_MAX_USES_PER_DAY);
}

// 0x4ABF5C
int skillsUsageLoad(File* stream)
{
    return fileReadInt32List(stream, (int*)_timesSkillUsed, SKILL_COUNT * SKILLS_MAX_USES_PER_DAY);
}

// 0x4ABF7C
char* skillsGetGenericResponse(Object* critter, bool isDude)
{
    int baseMessageId;
    int count;

    if (isDude) {
        baseMessageId = 1100;
        count = 4;
    } else {
        baseMessageId = 1000;
        count = 5;
    }

    int messageId = randomBetween(0, count);

    MessageListItem messageListItem;
    char* msg = getmsg(&gSkillsMessageList, &messageListItem, baseMessageId + messageId);
    return msg;
}

} // namespace fallout
