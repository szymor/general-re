#pragma once
#include <string>
#include <vector>

#include "engine/state.h"

namespace general::testing {

// One year of a game played by the original program, recorded by tools/original/harness.c.
struct OriginalYear {
  int year = 0;
  GameState start;           // before the computer players decide
  GameState afterOrders;     // after their decisions
  GameState afterGenerals;   // after all battles
  GameState afterEconomy;
};

struct OriginalTrace {
  int width = 0, countries = 0;
  bool advanced = false;
  std::vector<OriginalYear> years;
};

OriginalTrace readTrace(const std::string& path);

// Files recorded with "trace", from TEST_DATA and the folder named by GENERAL_TRACES.
std::vector<std::string> traceFiles(const std::string& testData);

struct CompareOptions {
  bool deathAges = true;  // depends on the exact sequence of random numbers
  bool seed = true;
  bool memory = false;
};

// Differences between two states, as readable lines. Countries that are out are ignored.
std::vector<std::string> differences(const GameState& expected, const GameState& actual, const CompareOptions& options = {});

}  // namespace general::testing
