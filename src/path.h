#ifndef FALLOUT_PATH_H_
#define FALLOUT_PATH_H_

#include "map_defs.h"
#include "obj_types.h"

namespace fallout {

// A* pathfinder + straight-line path builders, extracted from animation.cc
// (REWRITE_PLAN 2.1). Pure hex-grid geometry + object-blocking queries —
// SDL-free, lives in f2_core.

// Maximum number of rotations returned by the pathfinder. Non-null output
// buffers passed to _make_path/pathfinderFindPath must hold this many entries.
//
// Not a clean bound: the reconstruction walks BACKWARDS from the destination, so
// hitting this cap yields the route's TAIL, a "path" that starts at a tile the actor
// is not standing on. Refusing a truncated path outright was tried and stopped NPCs
// walking who walk in vanilla (six server goldens diverged), so it is left alone.
constexpr int kPathfinderMaxPathLength = 800;

typedef struct StraightPathNode {
    int tile;
    MapElevation elevation;
    int x;
    int y;
} StraightPathNode;

typedef Object* PathBuilderCallback(Object* object, int tile, MapElevation elevation);

bool canUseDoor(Object* critter, Object* door);
int _make_path(Object* object, int from, int to, unsigned char* a4, int a5);
// A PLAYER-REQUESTED walk: the same pathfinder with a much wider search budget, because a
// player who clicked a reachable tile must not be told "no route" just because the search
// gave up. NOT for AI/script movement — widening that changes what the simulation decides.
int _make_path_wide(Object* object, int from, int to, unsigned char* a4, int a5);
int pathfinderFindPath(Object* object, int from, int to, unsigned char* rotations, int a5, PathBuilderCallback* callback, bool avoidExitGrids = false);
// The route to exactly `tile`, never through an exit grid (melee approach).
int animationFindExactPathAvoidingExitGrids(Object* object, int tile, unsigned char* rotations);
// Same, with an explicit node budget (see path.cc for the two values and why they differ).
int pathfinderFindPathBudget(Object* object, int from, int to, unsigned char* rotations, int a5, PathBuilderCallback* callback, int maxNodes, bool avoidExitGrids = false);
int _make_straight_path(Object* object, int from, int to, StraightPathNode* straightPathNodeList, Object** obstaclePtr, int a6);
int _make_straight_path_func(Object* object, int from, int to, StraightPathNode* straightPathNodeList, Object** obstaclePtr, int a6, PathBuilderCallback* callback);

} // namespace fallout

#endif /* FALLOUT_PATH_H_ */
