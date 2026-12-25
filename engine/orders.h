#pragma once
#include "engine/state.h"

namespace general {

inline constexpr int kRecruitCost = 100;
inline constexpr int kMaxScientists = 40000;
inline constexpr int kMaxSoldiers = 40000;

struct HiringLimits {
  int minAge = 15, maxAge = 60, minSkill = 1, maxSkill = 30, minGrade = 2, maxGrade = 5, minSpeed = 1, maxSpeed = 100;
};
HiringLimits hiringLimits(const Rules& rules);
int maxGenerals(const GameState& state, int country);

enum class OrderType {
  Sow,                // cells
  SellGrain,          // amount
  BuyGrain,           // amount
  RecruitScientists,  // number
  RecruitSoldiers,    // number
  DismissScientists,  // number, from the idle ones
  DismissSoldiers,    // number, from the unassigned ones
  SetScientists,      // science, number
  SetTroops,          // country (own: home defence), knights, archers, cavalry
  HireGeneral,        // age, skill, grade, speed
  DismissGeneral,     // slot
  SetGeneral,         // slot, duty, target (0 for rest and study)
};
inline constexpr int kOrderTypes = 12;

// The only way for players, human or computer, to change a game. Small and flat, so that
// it can be sent over a network.
struct Order {
  OrderType type;
  std::array<int, 4> args{};
};

enum class OrderResult {
  Ok,
  Invalid,           // malformed, or about something that is not the player's
  NotPlaying,
  NotEnoughMoney,
  NotEnoughGrain,
  NotEnoughLand,
  NotEnoughPeople,
  TooMany,           // a limit would be exceeded
  NotNeighbour,
};

// Carries out an order, or changes nothing if the result is not Ok.
OrderResult apply(GameState& state, int country, const Order& order);

// Most grain that can be bought without spending more than the country has.
int affordableGrain(const Country& c);

// Names a general; an empty name restores the usual one. False if it is too long.
bool nameGeneral(GameState& state, int country, int slot, const std::string& name);

// An order, or if `general` is not 0, a name for that general: all a player can do.
struct Command {
  Order order{};
  int general = 0;
  std::string name{};
};
OrderResult execute(GameState& state, int country, const Command& command);

// Ends a human player's turn: soldiers without a post join home defence, and every army is
// divided evenly into the three types.
void finishTurn(GameState& state, int country);

}  // namespace general
