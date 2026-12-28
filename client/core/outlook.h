#pragma once
#include <vector>

#include "client/core/report.h"

namespace general {

// What a player should know before the end of the year.
struct Outlook {
  enum class Wages {
    Safe,       // the money covers them, whatever happens in battle
    FromGrain,  // only if the game sells grain; more land needs more seed, less land yields less
    Short,      // not even then
  } wages = Wages::Safe;
  int grainSold = 0;  // by the game, to pay the wages
  int sellForSafety = 0;  // tons not needed as seed that would make the wages safe; 0 if there are not enough
  int missing = 0;  // money, if short
  // Each of these alone would prevent the shortage; 0 if it cannot.
  bool sowingHelps = false;
  int sellingHelps = 0, soldiersLessHelps = 0, scientistsLessHelps = 0;
  bool shortNextYear = false;  // if everything possible is sown again and nothing else changes
  int unsown = 0;  // cells that could be sown now
  int withoutSeed = 0, withoutPeasants = 0;  // cells that cannot be sown for lack of them
  int idleScientists = 0;
  bool crowded = false;  // the limit slows the growth of the population
};
Outlook outlook(const GameState& state, int country);
// The wages first, then the most urgent of the rest.
std::vector<Line> outlookLines(const GameState& state, int country);

}  // namespace general
