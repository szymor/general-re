#include "engine/map.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace general {
namespace {

// Distance in cells.
double distanceBetween(const Map& map, int cell, int x, int y) {
  const int w = map.width;
  if (!map.round) return std::hypot(cell % w - x, cell / w - y);
  const auto a = toGlobe((cell % w + 0.5) / w, (cell / w + 0.5) / w), b = toGlobe((x + 0.5) / w, (y + 0.5) / w);
  const double chord = std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
  return 2 * std::asin(std::min(1.0, chord / 2)) * w / std::sqrt(4 * std::numbers::pi);
}

int countAround(const Map& map, int cell, int owner) {
  int n = 0;
  for (int c : neighbourCells(map, cell)) n += c != kNoCell && map.owner[static_cast<std::size_t>(c)] == owner;
  return n;
}

int area(const Map& map, int country) { return static_cast<int>(map.cells[static_cast<std::size_t>(country)].size()); }

void placeSeeds(Map& map, int countries, Rng& rng) {
  double distance = map.width / countries + 4;
  int margin = std::max(2, map.width / countries / (countries < 6 ? 4 : countries < 10 ? 2 : 1));
  if (map.round) margin = 0;
  std::vector<int> seeds;
  while (true) {
    seeds.clear();
    for (int attempt = 0; attempt < 50 * countries && static_cast<int>(seeds.size()) < countries; ++attempt) {
      const int span = std::max(1, map.width - 2 * margin);
      const int x = margin + rng.below(span), y = margin + rng.below(span);
      const bool free = std::all_of(seeds.begin(), seeds.end(), [&](int s) {
        return distanceBetween(map, s, x, y) >= distance;
      });
      if (free) seeds.push_back(y * map.width + x);
    }
    if (static_cast<int>(seeds.size()) == countries) break;
    distance = std::max(1.5, distance - 1);
    margin = std::max(0, margin - 1);
  }
  for (int c = 1; c <= countries; ++c) {
    const int cell = seeds[static_cast<std::size_t>(c - 1)];
    map.owner[static_cast<std::size_t>(cell)] = static_cast<std::uint8_t>(c);
    map.cells[static_cast<std::size_t>(c)].push_back(static_cast<std::uint16_t>(cell));
  }
}

void growCountries(Map& map, int countries, Rng& rng) {
  std::vector<std::size_t> cursor(static_cast<std::size_t>(countries) + 1, 0);
  for (bool grew = true; grew;) {
    grew = false;
    for (int c = 1; c <= countries; ++c) {
      auto& cells = map.cells[static_cast<std::size_t>(c)];
      auto& at = cursor[static_cast<std::size_t>(c)];
      for (; at < cells.size(); ++at) {
        const auto next = neighbourCells(map, cells[at]);
        const int start = rng.below(4);
        int found = kNoCell;
        for (int i = 0; i < 4 && found == kNoCell; ++i) {
          const int cell = next[static_cast<std::size_t>((start + i) % 4)];
          if (cell != kNoCell && map.owner[static_cast<std::size_t>(cell)] == 0) found = cell;
        }
        if (found == kNoCell) continue;
        map.owner[static_cast<std::size_t>(found)] = static_cast<std::uint8_t>(c);
        cells.push_back(static_cast<std::uint16_t>(found));
        grew = true;
        break;
      }
    }
  }
}

// Moves surplus land along a chain of neighbours to the nearest country that lacks it.
void balance(Map& map, const std::vector<int>& target) {
  const int countries = static_cast<int>(target.size()) - 1;
  for (int pass = 0; pass < 80 * countries; ++pass) {
    int source = 0;
    for (int c = 1; c <= countries; ++c) {
      const auto surplus = [&](int k) { return area(map, k) - target[static_cast<std::size_t>(k)]; };
      if (surplus(c) > 0 && (source == 0 || surplus(c) > surplus(source))) source = c;
    }
    if (source == 0) return;
    std::vector<int> previous(target.size(), 0), queue{source};
    previous[static_cast<std::size_t>(source)] = source;
    int sink = 0;
    for (std::size_t i = 0; i < queue.size() && sink == 0; ++i)
      for (int c = 1; c <= countries && sink == 0; ++c)
        if (previous[static_cast<std::size_t>(c)] == 0 && areNeighbours(map, queue[i], c)) {
          previous[static_cast<std::size_t>(c)] = queue[i];
          queue.push_back(c);
          if (area(map, c) < target[static_cast<std::size_t>(c)]) sink = c;
        }
    if (sink == 0) return;
    const int amount = std::min(area(map, source) - target[static_cast<std::size_t>(source)],
                                target[static_cast<std::size_t>(sink)] - area(map, sink));
    for (int to = sink; to != source; to = previous[static_cast<std::size_t>(to)])
      if (transferLand(map, previous[static_cast<std::size_t>(to)], to, amount) == 0) break;
  }
}

// Neighbours exchange land and return the same amount, which makes borders more regular.
void smooth(Map& map, int countries, const std::vector<int>& target, int percent) {
  for (int a = 1; a <= countries; ++a)
    for (int b = 1; b <= countries; ++b) {
      if (a == b || !areNeighbours(map, a, b)) continue;
      const int moved = transferLand(map, a, b, area(map, a) * percent / 100);
      if (transferLand(map, b, a, moved) != moved) balance(map, target);
    }
}

}  // namespace

std::array<int, 4> neighbourCells(const Map& map, int cell) {
  const int w = map.width, last = w - 1, x = cell % w, y = cell / w;
  const auto beyond = [&](int across) { return map.round ? across : kNoCell; };
  return {x > 0 ? cell - 1 : beyond((last - y) * w), y > 0 ? cell - w : beyond(last - x), y < last ? cell + w : beyond(last * w + last - x),
          x < last ? cell + 1 : beyond((last - y) * w + last)};
}

// The equal-area octahedral projection of P. Clarberg, "Fast Equal-Area Mapping of the (Hemi)Sphere using SIMD", 2008.
Direction toGlobe(double x, double y) {
  const double u = 2 * x - 1, v = 2 * y - 1, d = 1 - std::abs(u) - std::abs(v), r = 1 - std::abs(d);
  const double angle = r <= 0 ? 0 : ((std::abs(v) - std::abs(u)) / r + 1) * std::numbers::pi / 4;
  const double out = r * std::sqrt(2 - r * r);
  return {std::copysign(std::cos(angle) * out, u), std::copysign(std::sin(angle) * out, v), std::copysign(1 - r * r, d)};
}

std::array<double, 2> fromGlobe(const Direction& d) {
  const double r = std::sqrt(std::max(0.0, 1 - std::abs(d.z)));
  double v = d.x == 0 && d.y == 0 ? 0 : std::atan2(std::abs(d.y), std::abs(d.x)) * 2 / std::numbers::pi * r, u = r - v;
  if (d.z < 0) {
    const double inner = u;
    u = 1 - v;
    v = 1 - inner;
  }
  return {(std::copysign(u, d.x) + 1) / 2, (std::copysign(v, d.y) + 1) / 2};
}

bool areNeighbours(const Map& map, int a, int b) {
  if (a == b) return false;
  for (int cell : map.cells[static_cast<std::size_t>(a)])
    if (countAround(map, cell, b) > 0) return true;
  return false;
}

bool holdsCorner(const Map& map, int country) {
  if (map.round) return false;
  const int last = map.width - 1;
  return map.at(0, 0) == country || map.at(last, 0) == country || map.at(0, last) == country ||
         map.at(last, last) == country;
}

void rebuildCells(Map& map, int countries) {
  map.cells.assign(static_cast<std::size_t>(countries) + 1, {});
  for (std::size_t i = 0; i < map.owner.size(); ++i) map.cells[map.owner[i]].push_back(static_cast<std::uint16_t>(i));
}

int transferLand(Map& map, int from, int to, int count) {
  if (count <= 0 || from == to) return 0;
  auto& loser = map.cells[static_cast<std::size_t>(from)];
  auto& winner = map.cells[static_cast<std::size_t>(to)];

  std::vector<int> front;
  for (int cell : winner)
    if (countAround(map, cell, from) > 0) front.push_back(cell);
  const std::size_t oldCells = front.size();
  std::size_t head = 0;
  int left = count;
  std::vector<bool> seen(map.owner.size(), false);

  while (left > 0) {
    std::array<std::vector<int>, 4> layer;  // by the number of neighbours of their own
    for (std::size_t i = head; i < front.size(); ++i)
      for (int cell : neighbourCells(map, front[i]))
        if (cell != kNoCell && map.owner[static_cast<std::size_t>(cell)] == from && !seen[static_cast<std::size_t>(cell)]) {
          seen[static_cast<std::size_t>(cell)] = true;
          layer[static_cast<std::size_t>(countAround(map, cell, from))].push_back(cell);
        }
    const bool exposed = !layer[0].empty() || !layer[1].empty();
    if (!exposed && layer[2].empty() && layer[3].empty()) break;
    for (std::size_t k = 0; k < (exposed ? 2u : 4u); ++k)
      for (int cell : layer[k]) {
        if (left == 0) break;
        map.owner[static_cast<std::size_t>(cell)] = static_cast<std::uint8_t>(to);
        front.push_back(cell);
        --left;
      }
    for (const auto& cells : layer)
      for (int cell : cells) seen[static_cast<std::size_t>(cell)] = false;
    while (head < front.size() && countAround(map, front[head], from) == 0) ++head;
  }

  for (std::size_t i = oldCells; i < front.size(); ++i) winner.push_back(static_cast<std::uint16_t>(front[i]));
  std::erase_if(loser, [&](std::uint16_t cell) { return map.owner[cell] != from; });
  return count - left;
}

Map generateMap(int width, int countries, Rng& rng, bool round) {
  Map map;
  map.width = width;
  map.round = round;
  map.owner.assign(static_cast<std::size_t>(width * width), 0);
  map.cells.assign(static_cast<std::size_t>(countries) + 1, {});

  std::vector<int> target(static_cast<std::size_t>(countries) + 1, width * width / countries);
  target[0] = 0;
  const int first = rng.below(countries);
  for (int i = 0; i < width * width % countries; ++i) ++target[static_cast<std::size_t>((first + i) % countries + 1)];

  placeSeeds(map, countries, rng);
  growCountries(map, countries, rng);
  balance(map, target);
  for (int percent : {5, 75, 55, 15, 5}) smooth(map, countries, target, percent);
  balance(map, target);
  return map;
}

}  // namespace general
