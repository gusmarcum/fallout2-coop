#ifndef RANDOM_H
#define RANDOM_H

#include "db.h"

namespace fallout {

enum class Roll : int {
    CriticalFailure,
    Failure,
    Success,
    CriticalSuccess,
};

constexpr inline bool rollIsValid(int roll)
{
    return roll >= static_cast<int>(Roll::CriticalFailure) && roll <= static_cast<int>(Roll::CriticalSuccess);
}

constexpr inline int rollIsFailure(Roll roll)
{
    return roll == Roll::Failure || roll == Roll::CriticalFailure;
}

constexpr inline int rollIsSuccess(Roll roll)
{
    return roll == Roll::Success || roll == Roll::CriticalSuccess;
}

void randomInit();
void randomReset();
void randomExit();
int randomSave(File* stream);
int randomLoad(File* stream);
Roll randomRoll(int difficulty, int criticalSuccessModifier, int* howMuchPtr);
int randomBetween(int min, int max);
void randomSeedPrerandom(int seed);
unsigned int randomStateFingerprint();

// Full generator state, captured/rewound as one unit. Used by the presentation
// record section (pres_record.cc): the server runs the animate branch it normally
// skips so the leaves can record it, and that branch consumes cosmetic RNG (gib
// pick, fire-dance fling). Snapshot before, restore after, so the AUTHORITATIVE
// stream position is unchanged â€” randomStateFingerprint() is byte-identical across
// a snapshot+restore, which is the purity oracle the goldens pin.
struct RandomState {
    int idum;
    int iy;
    int iv[32];
};
void randomSnapshot(RandomState* out);
void randomRestore(const RandomState* in);

} // namespace fallout

#endif /* RANDOM_H */
