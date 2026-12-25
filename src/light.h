#ifndef LIGHT_H
#define LIGHT_H

#include "enums.h"

namespace fallout {

#define LIGHT_INTENSITY_MIN (65536 / 4)
#define LIGHT_INTENSITY_MAX 65536

typedef void AdjustLightIntensityProc(MapElevation elevation, int tile, int intensity);

int lightInit();
void lightReset();
void lightExit();
// The level of the floor being shown, or of the floor given. Vanilla keeps one level for
// the map, since its one player is only ever on one floor. With several players each on a
// floor of their own, each floor needs its own (GitHub issue 37).
int lightGetAmbientIntensity();
int lightGetAmbientIntensity(MapElevation elevation);
// Sets every floor.
void lightSetAmbientIntensity(int intensity, bool shouldUpdateScreen);
// Sets one floor.
void lightSetAmbientIntensityForFloor(MapElevation elevation, int intensity, bool shouldUpdateScreen);
// What was set, without the Night Vision of whoever is asking.
int lightGetFloorLevel(MapElevation elevation);
int lightGetTileIntensity(MapElevation elevation, int tile);
int lightGetTrueTileIntensity(MapElevation elevation, int tile);
void lightSetTileIntensity(MapElevation elevation, int tile, int intensity);
void lightIncreaseTileIntensity(MapElevation elevation, int tile, int intensity);
void lightDecreaseTileIntensity(MapElevation elevation, int tile, int intensity);
void lightResetTileIntensity();
void lightDecreaseAmbient(int val);
void lightIncreaseAmbient(int val);

} // namespace fallout

#endif /* LIGHT_H */
