#ifndef PIPBOY_H
#define PIPBOY_H

#include "db.h"
#include "message.h"

namespace fallout {

enum class PipboyOpenIntent : int {
    Invalid = -1,
    Unspecified = 0,
    Rest = 1,
};

enum PipboyRestDuration : int {
    PIPBOY_REST_DURATION_TEN_MINUTES,
    PIPBOY_REST_DURATION_THIRTY_MINUTES,
    PIPBOY_REST_DURATION_ONE_HOUR,
    PIPBOY_REST_DURATION_TWO_HOURS,
    PIPBOY_REST_DURATION_THREE_HOURS,
    PIPBOY_REST_DURATION_FOUR_HOURS,
    PIPBOY_REST_DURATION_FIVE_HOURS,
    PIPBOY_REST_DURATION_SIX_HOURS,
    PIPBOY_REST_DURATION_UNTIL_MORNING,
    PIPBOY_REST_DURATION_UNTIL_NOON,
    PIPBOY_REST_DURATION_UNTIL_EVENING,
    PIPBOY_REST_DURATION_UNTIL_MIDNIGHT,
    PIPBOY_REST_DURATION_UNTIL_HEALED,
    PIPBOY_REST_DURATION_UNTIL_PARTY_HEALED,
    PIPBOY_REST_DURATION_COUNT,
    PIPBOY_REST_DURATION_COUNT_WITHOUT_PARTY = PIPBOY_REST_DURATION_COUNT - 1,
    PIPBOY_REST_DURATION_DEFAULT = PIPBOY_REST_DURATION_TEN_MINUTES
};

int pipboyOpen(PipboyOpenIntent intent);
void pipboyInit();
bool pipboyIsAvailable();
bool pipboyIsVaultSuitAvailable();
void pipboySetAvailable(int value);
void pipboyReset();
void pipboySetRestHealTime(int minutes);
int pipboySave(File* stream);
int pipboyLoad(File* stream);
int pipboyGetWindow();
bool pipboyIsResting();
bool pipboyRestOptionMsgsSetBase(int baseMessageId);
bool pipboyRestOptionSet(PipboyRestDuration restOption, int value);
// The hour an "until" option rests to.
int pipboyRestOptionWakeHour(int restOption);

extern MessageList gPipboyMessageList;
int pipboyMessageListInit();
void pipboyMessageListFree();

// â”€â”€â”€ SERVER-AUTHORED HOLODISKS (co-op) â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€
//
// A vanilla holodisk is three numbers in data/holodisk.txt â€” a gvar, a name msgId and
// a BODY msgId â€” and its body is the CONSECUTIVE pipboy.msg entries from that id until
// one reads "**END-DISK**". So a disk is really just a name and an array of lines,
// which is what makes a server-authored one cheap: the server ships the strings and
// the viewer appends them to the list. No holodisk.txt row, no pipboy.msg entries, no
// gvar, and no savegame change â€” the server RE-ANNOUNCES its disks on every baseline,
// so they are server config rather than sim state and nothing has to persist them.
//
// They render after the vanilla disks and are ALWAYS visible (a vanilla disk is gated
// on its gvar; a server disk has none to gate on). Selection indices continue past
// gHolodisksCount, so `_holodisk >= gHolodisksCount` means "server disk number
// _holodisk - gHolodisksCount".
//
// Replace-whole-set semantics: clear, then add each. That keeps the wire event
// idempotent, so a rebaseline re-announcement cannot duplicate entries.
void pipboyServerHolodiskClear();
void pipboyServerHolodiskAdd(const char* name, const char* const* lines, int lineCount);
int pipboyServerHolodiskCount();

} // namespace fallout

#endif /* PIPBOY_H */
