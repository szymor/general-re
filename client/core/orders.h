#pragma once
#include <functional>
#include <string>

#include "engine/orders.h"

namespace general {

// What the buttons of the game window do and show, without the window.

// Someone who gives orders. In a network game, everything done here is also `sent`.
struct Player {
  GameState& state;
  int country;
  std::function<void(const Command&)> sent{};

  OrderResult give(const Order& order) const;
  bool name(int general, const std::string& name) const;
};

// During a human's turn, soldiers at home wait without a post, where they can be moved or
// dismissed. finishTurn() sends them back to home defence.
void gatherSoldiers(const Player& player);
int soldiersAtHome(const GameState& state, int country);

// Gives a general an order. Soldiers of a border he leaves go home.
bool orderGeneral(const Player& player, int slot, Duty duty, int target);
bool dismissGeneral(const Player& player, int slot);
void restAllGenerals(const Player& player);
// Sets the size of the army at a border, divided evenly into the three types.
bool setArmy(const Player& player, int target, int soldiers);

// Most people who can be recruited so that their wages can be paid from the money left and
// half of the coming harvest (the > button). Fewer if the wages could still not be paid.
int payableRecruits(const GameState& state, int country, bool soldiers);

int workAfterThisYear(const Country& c, int science);      // saved work and what the scientists assigned now will add
int scientistsForDiscovery(const Country& c, int science);  // to make it this year
int yearsToDiscovery(const Country& c, int science);        // 99 if longer or never

// The end of the year for a country as it stands, if no land is lost or won.
struct QuietYear {
  Country after;
  int missing = 0;    // money for wages
  int grainSold = 0;  // to pay them
};
QuietYear quietYear(const GameState& state, int country, Country c);

struct Forecast {
  int grain = 0;      // to be harvested
  int people = 0;     // growth
  int scientistWages = 0, soldierWages = 0;
  int balance = 0;    // value of half the harvest, less wages
  bool unpaidScientists = false, unpaidSoldiers = false;  // the money will not suffice
};
// What to expect at the end of the year if no land is lost or won.
Forecast forecast(const GameState& state, int country);

// Rough difficulty in percent; the largest map with 20 countries is 100.
int difficultyPercent(int width, int countries);

std::string money(int amount);  // $1 234
std::string countryName(const GameState& state, int country);
std::string generalName(const GameState& state, int slot);

}  // namespace general
