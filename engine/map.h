#pragma once
#include <array>

#include "engine/state.h"

namespace general {

// Divides a width x width map between the countries (docs/mechanics.md, section 2).
Map generateMap(int width, int countries, Rng& rng, bool round = false);

inline constexpr int kNoCell = -1;
// Neighbouring cells in the original's order: left, up, down, right; kNoCell beyond an edge.
// A round map has no edges. Each side of the square is folded in its middle and its halves are
// joined, which closes the square to a sphere: its centre is one pole and the corners meet at the other.
std::array<int, 4> neighbourCells(const Map& map, int cell);

// Where the point x, y of the square (0 to 1) lies on the globe of radius 1, and back. All cells
// have the same area there.
struct Direction { double x = 0, y = 0, z = 0; };
Direction toGlobe(double x, double y);
std::array<double, 2> fromGlobe(const Direction& d);

// Moves up to `count` cells from one country to another, layer by layer from their border.
// Within a layer the cells with the fewest neighbours of their own country go first.
// Returns the number moved; fewer if the rest cannot be reached.
int transferLand(Map& map, int from, int to, int count);

bool areNeighbours(const Map& map, int a, int b);
bool holdsCorner(const Map& map, int country);  // never on a round map

// Rebuilds the lists of cells from Map::owner, for loaded or edited maps.
void rebuildCells(Map& map, int countries);

}  // namespace general
