#ifndef COOP_MENU_H
#define COOP_MENU_H

#include "draw.h"

namespace fallout {

// The co-op menu: the game's main menu with Host Game and Join Game in place of
// New Game and Load Game. It is what fallout2-ce shows when it is started by
// itself in a folder that has f2_server in it. The server and the game that joins
// run as programs of their own, with the settings start-server.cmd and join.cmd
// give them.

// Called first thing in main. `--single` asks for the old single-player menu.
void coopMenuDecide(int argc, char** argv);

// This program is the co-op menu. It never has a world of its own, so it leaves
// the working copies of the maps in this folder alone: they may be a running
// server's.
bool coopMenuActive();

void coopMenuInit();
void coopMenuExit();

void coopMenuHost();
void coopMenuJoin();
void coopMenuOptions();

bool coopMenuServerRunning();

// With a server running, asks whether to save and stop it first. False = stay.
bool coopMenuMayExit();

// The window's close button. False = close now, there is nothing to ask.
bool coopMenuTakesClose();

// "Fallout 2 co-op 2.1.0"
const char* coopMenuVersion();
const char* coopMenuAuthor();
const char* coopMenuHostLabel();
const char* coopMenuJoinLabel();

// Our own picture for the main menu: in plain Fallout 2 and the Restoration
// Project. The other mods keep theirs.
const char* coopMenuPictureName();

// Scales a picture to the given rectangle, smoothly and in the game's colors.
void coopMenuDrawPicture(ConstBuffer2D picture, Buffer2D dest, int x, int y, int width, int height);

} // namespace fallout

#endif // COOP_MENU_H
