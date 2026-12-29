#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "engine/events.h"
#include "engine/state.h"

namespace general::net {

// A running game with everything that only the server may know.
struct World {
  GameState state;
  Events events;                        // of the last year
  std::vector<std::uint8_t> oldOwners;  // the map before the last year; empty in the first
  std::map<int, std::string> oldNames;  // generals' own names before the last year, by slot
  // Whose land each country could see before the last year, one bit per country.
  std::array<std::uint32_t, kMaxCountries + 1> oldSight{};

  bool sees(int viewer, int country) const;  // its land, population and attitude
  void rememberYear();                       // before the year is processed
};

// What one player may know, in the form of a game whose secrets are left empty: unknown
// land belongs to country 0, and a neighbour's whole population counts as peasants.
struct View {
  int viewer = 0;
  std::uint32_t lastOrder = 0;  // number of the player's last order that is included
  GameState state;
  Events events;
  std::vector<std::uint8_t> oldOwners;
  std::map<int, std::string> oldNames;
};

// Who plays a country is a secret until it is destroyed, unless `showPlayers` is set.
View makeView(const World& world, int viewer, bool showPlayers = false);

// Of everything an order can change, without what the player does not know. Equal on both
// sides as long as the client's own copy is right.
std::uint32_t ownChecksum(const GameState& state, int country);

}  // namespace general::net
