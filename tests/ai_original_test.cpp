// Lets the Lua players decide in the states of recorded games and compares every decision
// with the one the original program made, random numbers included.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <iostream>

#include "ai/script_host.h"
#include "engine/game.h"
#include "engine/tables.h"
#include "original_trace.h"

using namespace general;
using namespace general::testing;

namespace {

// The three values by which generals are chosen; see ai/scripts/shared/classic.lua, section 9.
std::array<double, 3> values(const General& g) {
  double usable = 0;
  for (int i = 1; i <= kBattleOrders; ++i) {
    const auto& need = kOrderRequirements[static_cast<std::size_t>(i)];
    if (g.skill < need.skill) continue;
    usable += (g.morale >= need.generalMorale) + (g.morale >= need.soldiersMorale);
  }
  return {usable + g.speed / 20.0 + g.age / 30.0 + g.morale / 10.0, usable + g.speed / 5.0 + g.age / 40.0 + g.morale / 10.0,
          g.age / 5.0 - g.speed / 5.0 - usable};
}

// The same for the emptiest neighbour, one way of choosing a victim.
double emptiness(const GameState& s, int country, int neighbour) {
  const auto& r = s.relation(country, neighbour);
  const auto& n = s.country(neighbour);
  return (r.anger + 2.0) * n.area / n.population() / (r.attitude / 200.0 + 1);
}

// Two equally good generals or victims: the original compares an 80-bit number with one
// rounded to 64 bits, so its choice is accidental. True if that alone explains the first
// country that decided differently.
bool isTie(const GameState& expected, const GameState& actual) {
  for (int c = 1; c <= expected.countryCount; ++c) {
    const auto &p = expected.country(c), &q = actual.country(c);
    if (p.money != q.money || p.soldiers != q.soldiers || p.scientists != q.scientists) return false;
    int armyExpected = 0, armyActual = 0;
    for (int j = 1; j <= expected.countryCount; ++j) {
      const auto &x = expected.relation(c, j), &y = actual.relation(c, j);
      if (total(x.troops) != 0 && total(y.troops) == 0) armyExpected = j;
      if (total(y.troops) != 0 && total(x.troops) == 0) armyActual = j;
    }
    if (armyExpected != 0 && armyActual != 0)
      return std::abs(emptiness(expected, c, armyExpected) - emptiness(expected, c, armyActual)) < 1e-9;
    for (int j = 1; j <= expected.countryCount; ++j) {
      const int a = expected.relation(c, j).general, b = actual.relation(c, j).general;
      if (a == b) continue;
      if (a == 0 || b == 0) return false;
      // Each from the game in which he has a post; the other may have dismissed him.
      const auto x = values(expected.general(a)), y = values(actual.general(b));
      for (std::size_t i = 0; i < x.size(); ++i)
        if (std::abs(x[i] - y[i]) < 1e-9) return true;
      return false;
    }
  }
  return false;
}

}  // namespace

TEST(OriginalAi, SameDecisions) {
  const auto files = traceFiles(TEST_DATA);
  if (files.empty()) GTEST_SKIP() << "no recorded games";
  const ScriptLibrary library;
  int turns = 0, different = 0, ties = 0, years = 0;
  for (const auto& file : files)
    for (const auto& y : readTrace(file).years) {
      ++years;
      GameState s = y.start;
      beginComputerTurns(s);
      // The random numbers of one country depend on those used by the countries before it,
      // so a single deviation would spread. The comparison stops at the first in a year.
      const auto results = playComputerTurns(s, library);
      for (const auto& r : results) {
        ++turns;
        EXPECT_TRUE(r.ok()) << file << " year " << y.year << " country " << r.country << ": " << r.error;
      }
      CompareOptions o;
      o.memory = true;
      const auto d = differences(y.afterOrders, s, o);
      if (d.empty()) continue;
      if (isTie(y.afterOrders, s)) {
        ++ties;
        continue;
      }
      if (++different <= 4) {
        std::string text;
        for (std::size_t i = 0; i < d.size() && i < 10; ++i) text += "  " + d[i] + "\n";
        ADD_FAILURE() << file << " year " << y.year << ", " << d.size() << " differences\n" << text;
      }
    }
  EXPECT_EQ(different, 0) << "of " << years << " years, " << turns << " turns";
  std::cout << years << " years, " << turns << " turns, " << ties << " ties between equal generals\n";
}
