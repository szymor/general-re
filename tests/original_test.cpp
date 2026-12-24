// Compares single phases of a year with the original program, starting from its own states.
#include <gtest/gtest.h>

#include "engine/battle.h"
#include "engine/economy.h"
#include "engine/events.h"
#include "original_trace.h"

using namespace general;
using namespace general::testing;

namespace {

void report(const std::vector<std::string>& d, const std::string& where, int& bad) {
  if (d.empty()) return;
  if (++bad > 5) return;
  std::string text;
  for (std::size_t i = 0; i < d.size() && i < 12; ++i) text += "  " + d[i] + "\n";
  ADD_FAILURE() << where << ", " << d.size() << " differences\n" << text;
}

template <class F>
void forEveryYear(F check) {
  const auto files = traceFiles(TEST_DATA);
  if (files.empty()) GTEST_SKIP() << "no recorded games";
  int bad = 0, years = 0;
  for (const auto& file : files)
    for (const auto& y : readTrace(file).years) {
      ++years;
      report(check(y), file + " year " + std::to_string(y.year), bad);
    }
  EXPECT_EQ(bad, 0) << "of " << years << " years";
}

}  // namespace

TEST(Original, GeneralsAndBattles) {
  forEveryYear([](const OriginalYear& y) {
    GameState s = y.afterOrders;
    for (int c = 1; c <= s.countryCount; ++c) s.country(c).landGained = 0;
    Events events;
    runGenerals(s, events);
    // A dead general's successor gets another random age when a country fell the same year.
    CompareOptions o;
    o.seed = o.deathAges = false;
    return differences(y.afterGenerals, s, o);
  });
}

TEST(Original, Economy) {
  forEveryYear([](const OriginalYear& y) {
    GameState s = y.afterGenerals;
    Events events;
    runEconomy(s, events);
    return differences(y.afterEconomy, s);
  });
}
