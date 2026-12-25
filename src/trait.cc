#include "trait.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"
#include "art_defs.h"
#include "config.h"
#include "debug.h"
#include "game.h"
#include "message.h"
#include "object.h"
#include "platform_compat.h"
#include "sfall_config.h"
#include "skill.h"
#include "server_players.h" // playerActorSlotOf — per-actor trait rows
#include "stat.h"
#include "trait_defs.h"

#include <string>

namespace fallout {

// Provides metadata about traits.
typedef struct TraitDescription {
    // The name of trait.
    char* name;

    // The description of trait.
    //
    // The description is only used in character editor to inform player about
    // effects of this trait.
    char* description;

    // Identifier of art in [intrface.lst].
    SkillDexFrameId frmId;
} TraitDescription;

// 0x66BE38 trait_message_file
static MessageList gTraitsMessageList;

// List of selected traits.
//
// 0x66BE40 pc_trait
static Trait gSelectedTraits[TRAITS_MAX_SELECTED_COUNT];

// Traits for EXTRA player actors, slots 1..kMaxPlayerActors-1 (index = slot - 1).
// Slot 0 is gSelectedTraits above — the same aliasing as the sheet's proto row
// and the PC-stat row, for the same degeneracy reason (PLAYER_SHEET_DESIGN.md
// §2): with an empty registry no subject resolves here.
static Trait gPlayerActorTraits[kMaxPlayerActors - 1][TRAITS_MAX_SELECTED_COUNT];

// The trait row for `subject`. THE resolver — nothing else may index either
// array. nullptr means "no subject in hand" and resolves to gDude, which is
// today's behavior verbatim and why the unconverted traitIsSelected callers
// keep working.
static Trait* traitRow(Object* subject)
{
    int slot = playerActorSlotOf(subject != nullptr ? subject : gDude);
    return slot > 0 ? gPlayerActorTraits[slot - 1] : gSelectedTraits;
}

// 0x51DB84 trait_data
static TraitDescription traitDescriptions[TRAIT_COUNT] = {
    { nullptr, nullptr, SkillDexFrameId::FastMetabolism },
    { nullptr, nullptr, SkillDexFrameId::Bruiser },
    { nullptr, nullptr, SkillDexFrameId::SmallFrame },
    { nullptr, nullptr, SkillDexFrameId::OneHander },
    { nullptr, nullptr, SkillDexFrameId::Finesse },
    { nullptr, nullptr, SkillDexFrameId::Kamikaze },
    { nullptr, nullptr, SkillDexFrameId::HeavyHanded },
    { nullptr, nullptr, SkillDexFrameId::FastShot },
    { nullptr, nullptr, SkillDexFrameId::BloodyMess },
    { nullptr, nullptr, SkillDexFrameId::Jinxed },
    { nullptr, nullptr, SkillDexFrameId::GoodNatured },
    { nullptr, nullptr, SkillDexFrameId::DrugAddict },
    { nullptr, nullptr, SkillDexFrameId::DrugResistant },
    { nullptr, nullptr, SkillDexFrameId::Empathy },
    { nullptr, nullptr, SkillDexFrameId::Skilled },
    { nullptr, nullptr, SkillDexFrameId::Gifted },
};

static const SkillDexFrameId defaultTraitFrmIds[TRAIT_COUNT] = {
    SkillDexFrameId::FastMetabolism,
    SkillDexFrameId::Bruiser,
    SkillDexFrameId::SmallFrame,
    SkillDexFrameId::OneHander,
    SkillDexFrameId::Finesse,
    SkillDexFrameId::Kamikaze,
    SkillDexFrameId::HeavyHanded,
    SkillDexFrameId::FastShot,
    SkillDexFrameId::BloodyMess,
    SkillDexFrameId::Jinxed,
    SkillDexFrameId::GoodNatured,
    SkillDexFrameId::DrugAddict,
    SkillDexFrameId::DrugResistant,
    SkillDexFrameId::Empathy,
    SkillDexFrameId::Skilled,
    SkillDexFrameId::Gifted,
};

static bool traitOverridesEnabled = false;
static int traitStatBonuses[TRAIT_COUNT][STAT_COUNT];
static int traitSkillBonuses[TRAIT_COUNT][SKILL_COUNT];
static bool traitHardcodeDisabled[TRAIT_COUNT];
static std::string traitOverrideNames[TRAIT_COUNT];
static std::string traitOverrideDescriptions[TRAIT_COUNT];

static void traitsResetSfallConfig();
static void traitsLoadSfallConfig();
static void traitsLoadSfallPairBonuses(Config* config, const char* sectionKey, const char* key, int* bonuses, int count);

// 0x4B39F0 trait_init
int traitsInit()
{
    traitsResetSfallConfig();

    if (!messageListInit(&gTraitsMessageList)) {
        return -1;
    }

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "trait.msg");

    if (!messageListLoad(&gTraitsMessageList, path)) {
        return -1;
    }

    for (Trait trait = TRAIT_FIRST; trait < TRAIT_COUNT; trait++) {
        MessageListItem messageListItem;

        messageListItem.num = 100 + trait;
        if (messageListGetItem(&gTraitsMessageList, &messageListItem)) {
            traitDescriptions[trait].name = messageListItem.text;
        }

        messageListItem.num = 200 + trait;
        if (messageListGetItem(&gTraitsMessageList, &messageListItem)) {
            traitDescriptions[trait].description = messageListItem.text;
        }
    }

    traitsLoadSfallConfig();

    // NOTE: Uninline.
    traitsReset();

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_TRAIT, &gTraitsMessageList);

    return 0;
}

// 0x4B3ADC trait_reset
void traitsReset()
{
    for (int index = 0; index < TRAITS_MAX_SELECTED_COUNT; index++) {
        gSelectedTraits[index] = TRAIT_INVALID;
    }

    // Extras reset with the host — file statics, not malloc'd per run, so a new
    // game would otherwise inherit the previous one's traits (same trap as
    // perkResetRanks and pcStatsReset).
    for (int slot = 0; slot < kMaxPlayerActors - 1; slot++) {
        for (int index = 0; index < TRAITS_MAX_SELECTED_COUNT; index++) {
            gPlayerActorTraits[slot][index] = TRAIT_INVALID;
        }
    }
}

// 0x4B3AF8 trait_exit
void traitsExit()
{
    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_TRAIT, nullptr);
    messageListFree(&gTraitsMessageList);
    traitsResetSfallConfig();
}

// Loads trait system state from save game.
//
// 0x4B3B08 trait_load
int traitsLoad(File* stream)
{
    return fileReadInt32EnumList<Trait>(stream, gSelectedTraits, TRAITS_MAX_SELECTED_COUNT);
}

// Saves trait system state to save game.
//
// 0x4B3B28 trait_save
int traitsSave(File* stream)
{
    return fileWriteInt32EnumList<Trait>(stream, gSelectedTraits, TRAITS_MAX_SELECTED_COUNT);
}

// Sets selected traits.
//
// 0x4B3B48 trait_set
void traitsSetSelected(Trait trait1, Trait trait2, Object* subject)
{
    Trait* row = traitRow(subject);
    row[0] = trait1;
    row[1] = trait2;
}

// Copy the host's traits into every extra player actor's row — the fourth member
// of the seeding set (protoPlayerActorSheetsSeed, perkPlayerActorSeedRanks,
// pcPlayerActorSeedStats). Traits are chosen at character creation and co-op v1
// is one authored character, so an extra must carry the host's.
void traitsPlayerActorSeed()
{
    for (int slot = 1; slot < kMaxPlayerActors; slot++) {
        traitsPlayerActorSeedSlot(slot);
    }
}

// ONE slot, for the dynamic spawn-at-login path (ACCOUNT_IDENTITY_DESIGN.md §3).
// ⚠ Never call the bulk seeder above with players live (trap 1).
// ⚠ Takes an ACTOR SLOT (1..kMaxPlayerActors-1); the array is indexed slot-1.
void traitsPlayerActorSeedSlot(int slot)
{
    if (slot < 1 || slot >= kMaxPlayerActors) {
        return;
    }

    for (int index = 0; index < TRAITS_MAX_SELECTED_COUNT; index++) {
        gPlayerActorTraits[slot - 1][index] = gSelectedTraits[index];
    }
}

// One actor's selected traits (PLAYER_SHEET_DESIGN.md §5). Slot 0 is
// gSelectedTraits — the bare global traitsSave already writes.
static Trait* traitsPlayerActorRow(int slot)
{
    if (slot == 0) {
        return gSelectedTraits;
    }

    if (slot < 1 || slot >= kMaxPlayerActors) {
        return nullptr;
    }

    return gPlayerActorTraits[slot - 1];
}

int traitsPlayerActorRowWrite(File* stream, int slot)
{
    Trait* row = traitsPlayerActorRow(slot);
    if (row == nullptr) {
        return -1;
    }

    // Trait's underlying type is int, so the row is an int array in every way
    // that matters to the file format. The save layout is unchanged.
    return fileWriteInt32List(stream, reinterpret_cast<int*>(row), TRAITS_MAX_SELECTED_COUNT);
}

int traitsPlayerActorRowRead(File* stream, int slot)
{
    Trait* row = traitsPlayerActorRow(slot);
    if (row == nullptr) {
        return -1;
    }

    return fileReadInt32List(stream, reinterpret_cast<int*>(row), TRAITS_MAX_SELECTED_COUNT);
}

// Returns selected traits.
//
// 0x4B3B54 trait_get
void traitsGetSelected(Trait* trait1, Trait* trait2, Object* subject)
{
    Trait* row = traitRow(subject);
    *trait1 = row[0];
    *trait2 = row[1];
}

// Ledger H-47 (extracted from the character editor's Mutate! perk dialog):
// drop the trait the player chose to lose. `traits` is the caller's working
// pair (-1 = empty slot), `traitCount` the caller's session trait count
// (2 minus leading empty slots, as the dialog computes it), `pickedLine`
// the picked line in the (alphabetically sorted) display list and
// `firstListedTrait` the trait shown on its first line — the last two
// together identify which slot the player picked.
void traitsMutateDrop(Trait* traits, int traitCount, int pickedLine, Trait firstListedTrait)
{
    if (pickedLine == 0) {
        if (traitCount == 1) {
            traits[0] = TRAIT_INVALID;
            traits[1] = TRAIT_INVALID;
        } else {
            if (firstListedTrait == traits[0]) {
                traits[0] = traits[1];
                traits[1] = TRAIT_INVALID;
            } else {
                traits[1] = TRAIT_INVALID;
            }
        }
    } else {
        if (firstListedTrait == traits[0]) {
            traits[1] = TRAIT_INVALID;
        } else {
            traits[0] = traits[1];
            traits[1] = TRAIT_INVALID;
        }
    }
}

// Ledger H-47 (extracted from the character editor's Mutate! perk dialog):
// gain the newly picked trait and commit the swap. `traitCount` is the
// session count from before the drop (the dialog does not recompute it).
void traitsMutateGain(Trait* traits, int traitCount, Trait newTrait)
{
    if (traitCount != 0) {
        traits[1] = newTrait;
    } else {
        traits[0] = newTrait;
        traits[1] = TRAIT_INVALID;
    }

    traitsSetSelected(traits[0], traits[1]);
}

// Returns a name of the specified trait, or `NULL` if the specified trait is
// out of range.
//
// 0x4B3B68 trait_name
char* traitGetName(Trait trait)
{
    return traitIsValid(trait) ? traitDescriptions[trait].name : nullptr;
}

// Returns a description of the specified trait, or `NULL` if the specified
// trait is out of range.
//
// 0x4B3B88 trait_description
char* traitGetDescription(Trait trait)
{
    return traitIsValid(trait) ? traitDescriptions[trait].description : nullptr;
}

// Return an FrmId of the specified trait, or FrmId::Empty() if the specified trait is
// out of range.
//
// 0x4B3BA8 trait_pic
SkillDexFrmId traitGetFrmId(Trait trait)
{
    return traitIsValid(trait) ? traitDescriptions[trait].frmId : SkillDexFrameId::Invalid;
}

// Returns `true` if the specified trait is selected.
//
// 0x4B3BC8 trait_level
bool traitIsSelected(Trait trait, Object* subject)
{
    Trait* row = traitRow(subject);
    return row[0] == trait || row[1] == trait;
}

// Subject-first spelling of traitIsSelected, for the two modifier switches
// below: they test ~21 traits between them, and reading the actor before the
// trait keeps "whose trait" impossible to lose in the noise.
static bool traitHas(Object* subject, Trait trait)
{
    // Upstream moved every gameplay check from traitIsSelected to
    // traitIsSelectedAndActive, which additionally honours sfall's
    // traitHardcodeDisabled table. This is the one place our per-seat checks
    // funnel through, so following them here converts all of them at once.
    return traitIsSelectedAndActive(trait, subject);
}

bool traitIsSelectedAndActive(Trait trait, Object* subject)
{
    return traitIsValid(trait) && traitIsSelected(trait, subject) && !traitHardcodeDisabled[trait];
}

static void traitsLoadSfallConfig()
{
    char* perksFile = nullptr;
    configGetString(&gSfallConfig, SFALL_CONFIG_MISC_KEY, SFALL_CONFIG_PERKS_FILE_KEY, &perksFile);
    if (perksFile == nullptr || perksFile[0] == '\0') {
        return;
    }

    ScopedConfig config { perksFile, false };
    if (!config) {
        debugPrint("Traits config %s not found.\n", perksFile);
        return;
    }

    int enabled = 0;
    configGetInt(config.get(), "Traits", "Enable", &enabled, 1);
    traitOverridesEnabled = enabled != 0;
    if (!traitOverridesEnabled) {
        return;
    }

    char sectionKey[8];
    for (Trait trait = TRAIT_FIRST; trait < TRAIT_COUNT; trait++) {
        snprintf(sectionKey, sizeof(sectionKey), "t%d", trait);

        char* string = nullptr;
        if (configGetString(config.get(), sectionKey, "Name", &string) && string != nullptr) {
            traitOverrideNames[trait] = string;
            traitDescriptions[trait].name = traitOverrideNames[trait].data();
        }

        if (configGetString(config.get(), sectionKey, "Desc", &string) && string != nullptr) {
            traitOverrideDescriptions[trait] = string;
            traitDescriptions[trait].description = traitOverrideDescriptions[trait].data();
        }

        SkillDexFrameId image = SkillDexFrameId::Strength;
        if (configGetEnum<SkillDexFrameId>(config.get(), sectionKey, "Image", &image)) {
            traitDescriptions[trait].frmId = image;
        }

        traitsLoadSfallPairBonuses(config.get(), sectionKey, "StatMod", traitStatBonuses[trait], STAT_COUNT);
        traitsLoadSfallPairBonuses(config.get(), sectionKey, "SkillMod", traitSkillBonuses[trait], SKILL_COUNT);

        int noHardcode = 0;
        if (configGetInt(config.get(), sectionKey, "NoHardcode", &noHardcode, 0) && noHardcode != 0) {
            traitHardcodeDisabled[trait] = true;
        }
    }
}

static void traitsResetSfallConfig()
{
    traitOverridesEnabled = false;

    for (Trait trait = TRAIT_FIRST; trait < TRAIT_COUNT; trait++) {
        traitHardcodeDisabled[trait] = false;
        traitDescriptions[trait].name = nullptr;
        traitDescriptions[trait].description = nullptr;
        traitDescriptions[trait].frmId = defaultTraitFrmIds[trait];
        traitOverrideNames[trait].clear();
        traitOverrideDescriptions[trait].clear();

        for (Stat stat = STAT_FIRST; stat < STAT_COUNT; stat++) {
            traitStatBonuses[trait][stat] = 0;
        }

        for (Skill skill = SKILL_FIRST; skill < SKILL_COUNT; skill++) {
            traitSkillBonuses[trait][skill] = 0;
        }
    }
}

static void traitsLoadSfallPairBonuses(Config* config, const char* sectionKey, const char* key, int* bonuses, int count)
{
    char* string = nullptr;
    if (!configGetString(config, sectionKey, key, &string) || string == nullptr || string[0] == '\0') {
        return;
    }

    char buffer[512];
    strncpy(buffer, string, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';

    char* id = strtok(buffer, "|");
    char* mod = strtok(nullptr, "|");
    while (id != nullptr && mod != nullptr) {
        int index = atoi(id);
        if (index >= 0 && index < count) {
            bonuses[index] = atoi(mod);
        }

        id = strtok(nullptr, "|");
        mod = strtok(nullptr, "|");
    }
}

// Returns stat modifier depending on selected traits.
//
// 0x4B3C7C trait_adjust_stat
std::int64_t traitGetStatModifier(Stat stat, Object* subject)
{
    std::int64_t modifier = 0;

    if (subject == nullptr) {
        subject = gDude;
    }

    if (traitOverridesEnabled && statIsValid(stat)) {
        Trait* row = traitRow(subject);
        for (int index = 0; index < TRAITS_MAX_SELECTED_COUNT; index++) {
            Trait trait = row[index];
            if (traitIsValid(trait)) {
                modifier += traitStatBonuses[trait][stat];
            }
        }
    }

    switch (stat) {
    case STAT_STRENGTH:
        if (traitHas(subject, TRAIT_GIFTED)) {
            modifier += 1;
        }
        if (traitHas(subject, TRAIT_BRUISER)) {
            modifier += 2;
        }
        break;
    case STAT_PERCEPTION:
        if (traitHas(subject, TRAIT_GIFTED)) {
            modifier += 1;
        }
        break;
    case STAT_ENDURANCE:
        if (traitHas(subject, TRAIT_GIFTED)) {
            modifier += 1;
        }
        break;
    case STAT_CHARISMA:
        if (traitHas(subject, TRAIT_GIFTED)) {
            modifier += 1;
        }
        break;
    case STAT_INTELLIGENCE:
        if (traitHas(subject, TRAIT_GIFTED)) {
            modifier += 1;
        }
        break;
    case STAT_AGILITY:
        if (traitHas(subject, TRAIT_GIFTED)) {
            modifier += 1;
        }
        if (traitHas(subject, TRAIT_SMALL_FRAME)) {
            modifier += 1;
        }
        break;
    case STAT_LUCK:
        if (traitHas(subject, TRAIT_GIFTED)) {
            modifier += 1;
        }
        break;
    case STAT_MAXIMUM_ACTION_POINTS:
        if (traitHas(subject, TRAIT_BRUISER)) {
            modifier -= 2;
        }
        break;
    case STAT_ARMOR_CLASS:
        if (traitHas(subject, TRAIT_KAMIKAZE)) {
            modifier -= critterGetBaseStat(subject, STAT_ARMOR_CLASS);
        }
        break;
    case STAT_MELEE_DAMAGE:
        if (traitHas(subject, TRAIT_HEAVY_HANDED)) {
            modifier += 4;
        }
        break;
    case STAT_CARRY_WEIGHT:
        if (traitHas(subject, TRAIT_SMALL_FRAME)) {
            modifier -= std::int64_t { 10 } * critterGetBaseStat(subject, STAT_STRENGTH);
        }
        break;
    case STAT_SEQUENCE:
        if (traitHas(subject, TRAIT_KAMIKAZE)) {
            modifier += 5;
        }
        break;
    case STAT_HEALING_RATE:
        if (traitHas(subject, TRAIT_FAST_METABOLISM)) {
            modifier += 2;
        }
        break;
    case STAT_CRITICAL_CHANCE:
        if (traitHas(subject, TRAIT_FINESSE)) {
            modifier += 10;
        }
        break;
    case STAT_BETTER_CRITICALS:
        if (traitHas(subject, TRAIT_HEAVY_HANDED)) {
            modifier -= 30;
        }
        break;
    case STAT_RADIATION_RESISTANCE:
        if (traitHas(subject, TRAIT_FAST_METABOLISM)) {
            modifier -= critterGetBaseStat(subject, STAT_RADIATION_RESISTANCE);
        }
        break;
    case STAT_POISON_RESISTANCE:
        if (traitHas(subject, TRAIT_FAST_METABOLISM)) {
            modifier -= critterGetBaseStat(subject, STAT_POISON_RESISTANCE);
        }
        break;
    default:
        break;
    }

    return modifier;
}

// Returns skill modifier depending on selected traits.
//
// 0x4B40FC trait_adjust_skill
int traitGetSkillModifier(Skill skill, Object* subject)
{
    int modifier = 0;

    if (traitOverridesEnabled && skillIsValid(skill)) {
        Trait* row = traitRow(subject);
        for (int index = 0; index < TRAITS_MAX_SELECTED_COUNT; index++) {
            Trait trait = row[index];
            if (traitIsValid(trait)) {
                modifier += traitSkillBonuses[trait][skill];
            }
        }
    }

    if (traitHas(subject, TRAIT_GIFTED)) {
        modifier -= 10;
    }

    if (traitHas(subject, TRAIT_GOOD_NATURED)) {
        switch (skill) {
        case SKILL_SMALL_GUNS:
        case SKILL_BIG_GUNS:
        case SKILL_ENERGY_WEAPONS:
        case SKILL_UNARMED:
        case SKILL_MELEE_WEAPONS:
        case SKILL_THROWING:
            modifier -= 10;
            break;
        case SKILL_FIRST_AID:
        case SKILL_DOCTOR:
        case SKILL_SPEECH:
        case SKILL_BARTER:
            modifier += 15;
            break;
        default:
            break;
        }
    }

    return modifier;
}

} // namespace fallout
