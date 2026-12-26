# 145: Sonora's council talks to player 1, although player 2 called it

**Seen:** Fallout Sonora, Villa. Player 2 asks Old Man Hidalgo for the council and is led to a seat. The
talk that opens there went to player 1, and player 2 was told that somebody else is talking.

**Cause:** the scene is a chain of short script timers, and the server remembers whose scene it is
(`serverSceneTimerBegin`). The step that lets the clock run to 18:00 runs every timer that comes due in those
hours inside its own. Each of them reset the note when it ended, so the next step of the chain had
no player and fell back to player 1.

**Fix:** `server_script_rules.cc` keeps the notes on a stack: a timer inside another puts the outer one's
player back when it ends.

**Checked:** two bots, the same save: player 1 was asked before, player 2 leads the whole council with
the fix, and both walk afterwards.
