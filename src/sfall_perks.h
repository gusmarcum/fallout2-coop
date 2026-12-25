#ifndef SFALL_PERKS_H
#define SFALL_PERKS_H

#include <array>
#include <cstdint>
#include <vector>

#include "db.h"
#include "obj_types.h"

namespace fallout {

struct SfallFakePerk {
    int32_t rank = 0;
    int32_t image = 0;
    std::array<char, 64> name {};
    std::array<char, 512> description {};
    std::array<unsigned char, 506> reserved {};
    int32_t ownerId = 0;
    int16_t id = -1;
};

void sfallPerksReset();
void sfallPerksSetFakePerk(const char* name, int rank, int image, const char* description);
int sfallPerksGetFakePerkRank(const char* name);
const std::vector<SfallFakePerk>& sfallPerksGetFakePerks();
void sfallPerksSetSelectablePerk(const char* name, int active, int image, const char* description);
const std::vector<SfallFakePerk>& sfallPerksGetSelectablePerks();
// Selections remain provisional until the character screen is accepted.
void sfallPerksBeginSelection();
bool sfallPerksSelectPerk(const SfallFakePerk& perk);
void sfallPerksEndSelection(bool accepted);
bool sfallPerksSave(File* stream);
bool sfallPerksLoad(File* stream);

// Co-op: a scripted perk belongs to the player whose script turn gave it. The host's (and
// the single player's) keep sfall's owner 0; every other player's carry an owner number of
// their own, which no critter id can be.
int sfallPerksOwnerOf(Object* critter);

// One player's scripted perks on their character sheet row (player_sheet.cc): the join
// blob, the sheet deltas and the save appendix. Reading or clearing replaces what that
// player had.
bool sfallPerksPlayerRowEmpty(int slot);
int sfallPerksPlayerRowWrite(File* stream, int slot);
int sfallPerksPlayerRowRead(File* stream, int slot);
void sfallPerksPlayerRowClear(int slot);

} // namespace fallout

#endif /* SFALL_PERKS_H */
