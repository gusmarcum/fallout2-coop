#ifndef COOP_DATA_H
#define COOP_DATA_H

namespace fallout {

// What game this folder is, for a server to tell a joining game: a checksum of
// the lists both sides must agree on, and a name for the box that says they
// don't. Language, sound and screen settings are not part of it.
unsigned int coopDataFingerprint();
const char* coopDataName();

// Whether a host of that name runs the same game as this folder (plain Fallout 2
// or one of the three big mods), whatever its version.
bool coopDataSameGame(const char* hostName);

// Scripts' indicator boxes (the Restoration Project's "crippled" and alcohol
// ones), one bit per box for each player. The server's scripts set them and each
// game draws its own player's.
constexpr int kCoopTagSlots = 8; // kMaxPlayerActors
extern unsigned int gCoopIfaceTags[kCoopTagSlots];

} // namespace fallout

#endif // COOP_DATA_H
