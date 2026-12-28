#pragma once
#include <string>
#include <vector>

#include "engine/events.h"
#include "engine/state.h"

namespace general {

inline constexpr int kMinWidth = 50, kMaxWidth = 100;

// The usual names, in the order of countries. A name that starts with # is translated.
inline constexpr const char* kCountryNames[kMaxCountries] = {
    "russia", "germany", "france", "usa", "india", "australia", "england", "china", "pakistan", "iraq",
    "brazil", "argentina", "vietnam", "poland", "italy", "spain", "japan", "canada", "mexico", "turkey"};

struct PlayerSetup {
  std::string name;  // of the country
  Controller controller = Controller::Computer;
  std::string script = "advanced";  // for computer players
  std::string ruler{};              // for human players
};

struct GameSetup {
  int width = 100;
  bool round = false;  // see Map::round
  std::vector<PlayerSetup> players;  // 2..20, in the order of countries
  Difficulty difficulty = Difficulty::Normal;
  Rules rules;
  std::uint32_t seed = 1;
};

// Throws std::invalid_argument if the setup is out of range.
GameState newGame(const GameSetup& setup);

// Strength by which countries judge their neighbours.
double strength(const Country& c);
// How much stronger `other` is than `country`.
double relativeStrength(const GameState& state, int other, int country);
// Number of neighbours; about half for a country that holds a corner of the map.
int openBorders(const GameState& state, int country);

// A year: humans give orders and finishTurn(); then beginComputerTurns(), the computer
// players' orders, and processYear().
void beginComputerTurns(GameState& state);
Events processYear(GameState& state);

// One score rule for all uses. 0 unless `country` has won and the game is not Training.
int score(const GameState& state, int country);
// What the score would be if the country won now.
int scoreIfWon(const GameState& state, int country);
int winner(const GameState& state);

}  // namespace general
