#ifndef ENDGAME_H
#define ENDGAME_H

namespace fallout {

enum EndgameDeathEndingReason : int {
    // Dude died.
    ENDGAME_DEATH_ENDING_REASON_DEATH = 0,

    // 13 years passed.
    ENDGAME_DEATH_ENDING_REASON_TIMEOUT = 2,
};

// What EVENT_ENDGAME asks a player's client to show.
enum EndgamePart : int {
    ENDGAME_PART_SLIDES = 0x01,
    ENDGAME_PART_CREDITS = 0x02, // with the film before them, where a mod has one
};

extern char _aEnglish_2[];

void endgamePlaySlideshow();
void endgamePlayMovie();

// Whether the credits follow the slides at once (Fallout 2), or wait for a script to ask
// for them (Fallout 1, where the Overseer's scene comes between). In game_movie_state.cc:
// the server asks too.
bool endgameShouldPlayMovieAfterSlideshow();
int endgameDeathEndingInit();
int endgameDeathEndingExit();
void endgameSetupDeathEnding(EndgameDeathEndingReason reason);
char* endgameDeathEndingGetFileName();

} // namespace fallout

#endif /* ENDGAME_H */
