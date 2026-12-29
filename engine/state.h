#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "engine/rng.h"

namespace general {

inline constexpr int kMaxCountries = 20;
inline constexpr int kGeneralsPerCountry = 10;
inline constexpr int kMaxGenerals = kMaxCountries * kGeneralsPerCountry;
inline constexpr int kNitwit = kMaxGenerals + 1;  // leads armies that have no general
inline constexpr int kSciences = 6;
inline constexpr int kTroopTypes = 3;
inline constexpr int kBattleOrders = 8;
inline constexpr int kLastYear = 120;
inline constexpr std::size_t kLongestName = 80;  // bytes of UTF-8, for rulers and generals

enum Science { Urban, Demographic, Agrarian, Financial, Military, Scientific };
enum TroopType { Knights, Archers, Cavalry };
enum class Duty : std::uint8_t { Defend, Attack, Rest, Study };
enum class Controller : std::uint8_t { Computer, Human };
enum class Difficulty : std::uint8_t { Training, Normal, Expert };

using Troops = std::array<int, kTroopTypes>;
inline int total(const Troops& t) { return t[0] + t[1] + t[2]; }

struct ScienceState {
  int level = 0;
  float value = 0;
  float step = 0;
  int progress = 0;
  int needed = 0;
  int scientists = 0;
};

// How one country stands towards another. The entry for a country itself is its home defence.
struct Relation {
  bool neighbour = false;
  Troops troops{};
  int general = 0;        // 0: none
  bool prepared = false;  // only during a battle
  int attitude = 100;     // 0 hostile .. 100 friendly
  int anger = 0;
};

struct Country {
  std::string name;
  std::string ruler;  // name of the player
  Controller controller = Controller::Computer;
  std::string script;   // computer player's script name
  int personality = 1;  // 1..3
  std::map<std::string, double> memory;  // kept for the script from year to year
  bool alive = false;
  int area = 0;
  int landGained = 0;  // in the last year
  int destroyed = 0;   // countries it has destroyed
  int timesAttacked = 0;
  int money = 0;
  int grain = 0;
  int sown = 0;
  int peasants = 0;
  int scientists = 0;  // including idle ones
  int soldiers = 0;    // including unassigned ones
  int idleScientists = 0;
  int unassignedSoldiers = 0;
  int battleMorale = 0;
  std::array<ScienceState, kSciences> sciences{};
  std::array<Relation, kMaxCountries + 1> relations{};  // index 1..20

  int population() const { return peasants + scientists + soldiers; }
  int neighbours() const {
    int n = 0;
    for (const auto& r : relations) n += r.neighbour;
    return n;
  }
};

struct General {
  int owner = 0;  // 0: free slot
  int target = 0; // country whose border he guards or attacks, his own for home defence, 0: no post
  int age = 0;
  int deathAge = 0;
  int speed = 1;
  int skill = 0;
  int morale = 100;
  int grade = 1;
  Duty duty = Duty::Rest;
  std::string name{};  // empty: clients choose one
};

// Generals of country c use the slots c, c+20, c+40, ...
inline int generalSlot(int country, int index) { return index * kMaxCountries + country; }

struct Cell {
  int x = 0, y = 0;
};

struct Map {
  int width = 0;
  bool round = false;  // a globe instead of the original's square with edges, see neighbourCells()
  std::vector<std::uint8_t> owner;                 // y * width + x
  std::vector<std::vector<std::uint16_t>> cells;   // per country, oldest land first; index 0 unused

  int at(int x, int y) const { return owner[static_cast<std::size_t>(y * width + x)]; }
};

// Each `true` keeps a behaviour of version 4.5h that the port changes (docs/bugs.md).
struct Compatibility {
  bool emptyAttackSwapsArmies = false;  // bugs 1 and 2
  bool restNeverEnds = false;           // bug 3
  bool looseHiring = false;             // computer players hired outside the limits for humans

  static Compatibility original() { return {true, true, true}; }
};

struct Rules {
  bool dieAfterMove = true;
  bool populationToWinner = false;
  Compatibility compatibility;
};

// What the two sides know about a battle of the last year. Everybody else knows only who fought.
struct BattleReport {
  int attacker = 0, defender = 0;
  bool border = false, prepared = false;
  int result = 0;  // BattleResult
  int attackers = 0, defenders = 0, attackersLeft = 0, defendersLeft = 0;
  int attackerMorale = 0, defenderMorale = 0;  // at the start
  int rounds = 0, land = 0;
};

struct YearRecord {
  int area = 0, soldiers = 0, scientists = 0, money = 0, grain = 0, peasants = 0, harvest = 0;
  std::array<int, kSciences> levels{};
  bool operator==(const YearRecord&) const = default;
};

enum class Outcome : std::uint8_t { Running, Won, NoHumansLeft, Draw };

struct GameState {
  Rules rules;
  Difficulty difficulty = Difficulty::Normal;
  int year = 1;
  int saves = 0;
  int countryCount = 0;
  float scienceUnit = 0;  // K in docs/mechanics.md
  bool startedWithHumans = false;
  Outcome outcome = Outcome::Running;
  Rng rng;
  Map map;
  std::array<Country, kMaxCountries + 1> countries;       // index 1..20
  std::array<General, kMaxGenerals + 2> generals;         // index 1..200, 201 is Nitwit
  std::vector<BattleReport> battles;                      // of the last year, in their order
  std::vector<std::vector<YearRecord>> history;           // [year - 1][country - 1]

  Country& country(int c) { return countries[static_cast<std::size_t>(c)]; }
  const Country& country(int c) const { return countries[static_cast<std::size_t>(c)]; }
  General& general(int g) { return generals[static_cast<std::size_t>(g)]; }
  const General& general(int g) const { return generals[static_cast<std::size_t>(g)]; }
  Relation& relation(int c, int other) { return country(c).relations[static_cast<std::size_t>(other)]; }
  const Relation& relation(int c, int other) const { return country(c).relations[static_cast<std::size_t>(other)]; }
  int alive() const {
    int n = 0;
    for (int c = 1; c <= countryCount; ++c) n += country(c).alive;
    return n;
  }
  int generalCount(int c) const {
    int n = 0;
    for (int i = 0; i < kGeneralsPerCountry; ++i) n += general(generalSlot(c, i)).owner == c;
    return n;
  }
};

}  // namespace general
