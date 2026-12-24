#pragma once
#include "engine/state.h"

namespace general {

// Divides a width x width map between the countries (docs/mechanics.md, section 2).
Map generateMap(int width, int countries, Rng& rng);

// Moves up to `count` cells from one country to another, layer by layer from their border.
// Within a layer the cells with the fewest neighbours of their own country go first.
// Returns the number moved; fewer if the rest cannot be reached.
int transferLand(Map& map, int from, int to, int count);

bool areNeighbours(const Map& map, int a, int b);
bool holdsCorner(const Map& map, int country);

// Rebuilds the lists of cells from Map::owner, for loaded or edited maps.
void rebuildCells(Map& map, int countries);

}  // namespace general
