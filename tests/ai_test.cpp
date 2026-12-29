// The script host: what scripts can do, and what they cannot.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>

#include "ai/script_host.h"
#include "engine/game.h"
#include "engine/save.h"

using namespace general;

namespace {

GameState computerGame(const std::string& script, int countries = 3, std::uint32_t seed = 1) {
  GameSetup setup;
  setup.width = 50;
  setup.seed = seed;
  for (int i = 0; i < countries; ++i) setup.players.push_back({"C" + std::to_string(i + 1), Controller::Computer, script});
  return newGame(setup);
}

ScriptResult runScript(GameState& s, const std::string& source, const ScriptLimits& limits = {}) {
  ScriptLibrary library;
  library.add("test", source);
  s.country(1).script = "test";
  return playTurn(s, 1, library, limits);
}

ScriptResult runScript(const std::string& source, const ScriptLimits& limits = {}) {
  auto s = computerGame("test");
  return runScript(s, source, limits);
}

}  // namespace

TEST(Sandbox, NothingDangerousIsReachable) {
  for (const char* name :
       {"io", "os", "debug", "package", "coroutine", "utf8", "load", "loadfile", "dofile", "loadstring", "collectgarbage", "getmetatable",
        "setmetatable", "rawset", "rawget", "pcall", "xpcall", "string.dump", "string.gsub", "string.find", "string.match", "string.gmatch",
        "math.randomseed", "table.move"}) {
    const auto r = runScript("function play() if " + std::string(name) + " ~= nil then error('reachable') end end");
    EXPECT_TRUE(r.ok()) << name << ": " << r.error;
  }
  EXPECT_FALSE(runScript("function play() return ('x'):dump() end").ok());
  EXPECT_FALSE(runScript("\x1bLua").ok());  // precompiled code
  EXPECT_FALSE(runScript("require('../../etc/passwd') function play() end").ok());
}

TEST(Sandbox, StopsRunawayScripts) {
  using namespace std::chrono;
  const auto start = steady_clock::now();
  for (const char* body : {
           "while true do end",
           "local t = {} while true do t[#t + 1] = {} end",
           "local s = 'x' while true do s = s .. s end",
           "local function f() return f() end f()",
           "local function f() f() end f()",
           "string.rep('x', 1e9)",
           "while true do string.rep('', math.maxinteger) end",
           "local t = {} for i = 1, 200000 do t[i] = 1 end table.sort(t)",
           "local t = {} for i = 1, 200000 do t[i] = 1 end while true do table.insert(t, 1, 1) table.remove(t, 1) end",
           "table.sort({3, 2, 1}, function() while true do end end)",
           "for i = 1, math.maxinteger do print(i) end",
       }) {
    const auto r = runScript("function play() " + std::string(body) + " end", {.instructions = 5'000'000, .seconds = 2});
    EXPECT_FALSE(r.ok()) << body;
    EXPECT_LE(r.log.size(), 200u);
  }
  EXPECT_LT(duration<double>(steady_clock::now() - start).count(), 40);
  EXPECT_FALSE(runScript("while true do end").ok());  // outside play()
}

TEST(Sandbox, FailureUndoesTheTurn) {
  auto s = computerGame("test");
  const auto before = [&] {
    auto copy = s;
    copy.country(1).script = "test";
    return saveGame(copy);
  }();
  for (const char* body : {"game.sow(10) math.random() memory.x = 1 error('oops')", "game.sow(10) memory.x = 'text'", "game.sow(10) memory = nil",
                           "game.sow(10) memory.x = 0/0", "game.sow(10) for i = 1, 300 do memory['k' .. i] = i end",
                           "game.sow(10) error()", "game.sow(10) error({})", "game.sow('many')", "game.sow(1.5)", "game.troops(1e30)"}) {
    const auto r = runScript(s, "function play() " + std::string(body) + " end");
    EXPECT_FALSE(r.ok()) << body;
    EXPECT_FALSE(r.error.empty());
    EXPECT_EQ(saveGame(s), before) << body;
  }
  EXPECT_FALSE(runScript(s, "x = = 1").ok());
  EXPECT_FALSE(runScript(s, "x = 1").ok());  // no play()
  EXPECT_FALSE(runScript(s, "function play() end", {.memory = 1000}).ok());
  EXPECT_FALSE(runScript(s, "function play() end", {.memory = 12'000}).ok());
}

TEST(Sandbox, UnknownScriptPasses) {
  auto s = computerGame("missing");
  const auto results = playComputerTurns(s, ScriptLibrary());
  ASSERT_EQ(results.size(), 3u);
  EXPECT_FALSE(results[0].ok());
}

TEST(Api, OrdersWorkAndReportProblems) {
  auto s = computerGame("test");
  const auto r = runScript(s, R"(
function play()
  local me = game.own()
  assert(me.id == 1 and me.sowable > 0 and me.sciences.financial.value == 10)
  local ok, why = game.sow(me.sowable + 1)
  assert(ok == nil and why == "not enough land", why)
  assert(game.sow(me.sowable) and game.own().sown == me.sowable)
  assert(game.sell_grain(game.own().grain))
  local money = game.own().money
  assert(game.recruit_soldiers(6) and game.own().money == money - 600)
  local n = game.neighbours()[1]
  assert(n.population > 0 and n.money == nil and n.soldiers == nil)
  assert(game.set_troops(n.id, 2, 2, 2))
  assert(select(3, game.troops(n.id)) == 2)
  assert(game.recruit_scientists(3) and game.set_scientists("urban", 3))
  assert(select(2, game.set_scientists("magic", 3)) == "invalid order")
  assert(select(2, game.set_general(2, "rest")) == "invalid order")
  print("year", game.year)
  memory.visits = (memory.visits or 0) + 1
end)");
  ASSERT_TRUE(r.ok()) << r.error;
  EXPECT_EQ(r.log, std::vector<std::string>{"year\t1"});
  EXPECT_EQ(s.country(1).memory.at("visits"), 1);
  EXPECT_EQ(s.country(1).soldiers, 6);
  EXPECT_EQ(s.country(1).sciences[Urban].scientists, 3);
}

TEST(Api, ScriptsDoNotShareAnything) {
  ScriptLibrary library;
  library.add("test", "function play() assert(leak == nil and game.leak == nil) leak = 1 game.leak = 1 math.leak = 1 end");
  auto s = computerGame("test");
  for (int year = 0; year < 2; ++year)
    for (const auto& r : playComputerTurns(s, library)) EXPECT_TRUE(r.ok()) << r.error;
}

// Complete games with the corrected rules: no script fails, and everything stays consistent.
// Choosing a script without play(), such as "shared/classic", would leave countries idle.
TEST(Api, BattleReportsTellOnlyWhatAHumanSees) {
  auto s = computerGame("test");
  s.battles = {{1, 2, false, true, 0, 30, 20, 25, 0, 90, 80, 4, 17}, {2, 3, true, false, 1, 50, 60, 0, 40, 100, 100, 9, 0}};
  EXPECT_EQ(loadGame(saveGame(s)).battles.size(), 2u);
  const auto r = runScript(s, R"(function play()
    local b = game.battles()
    assert(#b == 2 and b[1].attacker == 1 and b[1].defender == 2)
    assert(b[1].result == "attacker won" and b[1].defenders == 20 and b[1].land == 17 and b[1].prepared == 1)
    assert(b[2].attacker == 2 and b[2].defender == 3 and b[2].result == nil and b[2].defenders == nil and b[2].border == nil)
  end)");
  EXPECT_TRUE(r.ok()) << r.error;
}

TEST(Games, EveryPlayerOnOfferPlays) {
  const ScriptLibrary library;
  EXPECT_EQ(library.players(), (std::vector<std::string>{"advanced", "standard", "strategist"}));
  EXPECT_NE(library.find("shared/classic"), nullptr);
  EXPECT_FALSE(library.offers("shared/classic"));
  for (const auto& name : library.players()) {
    auto s = computerGame(name);
    const auto result = playTurn(s, 1, library);
    EXPECT_TRUE(result.ok()) << name << ": " << result.error;
    EXPECT_GT(s.country(1).sown, 0) << name;
  }
}

// Only the scripts directly in the folder are offered; they can use those in its subfolders.
TEST(Games, SubfoldersHoldWhatPlayersShare) {
  const auto folder = std::filesystem::temp_directory_path() / "general-test-scripts";
  std::filesystem::remove_all(folder);
  std::filesystem::create_directories(folder / "parts" / "deep");
  std::ofstream(folder / "mine.lua") << "local farm = require('parts/deep/farm') function play() farm() end";
  std::ofstream(folder / "parts" / "deep" / "farm.lua") << "return function() game.sow(5) end";
  std::ofstream(folder / "parts" / "notes.txt") << "not a script";
  ScriptLibrary library;
  library.addFolder(folder.string());
  std::filesystem::remove_all(folder);
  EXPECT_EQ(library.players(), (std::vector<std::string>{"advanced", "mine", "standard", "strategist"}));
  EXPECT_FALSE(library.offers("parts/deep/farm"));
  auto s = computerGame("mine");
  const auto result = playTurn(s, 1, library);
  EXPECT_TRUE(result.ok()) << result.error;
  EXPECT_EQ(s.country(1).sown, 5);
}

TEST(Games, SuppliedScriptsPlayToTheEnd) {
  const ScriptLibrary library;
  for (const char* script : {"standard", "advanced", "strategist", "examples/example"})
    for (std::uint32_t seed = 1; seed <= 3; ++seed) {
      auto s = computerGame(script, 2 + 4 * static_cast<int>(seed), seed);
      while (s.outcome == Outcome::Running) {
        beginComputerTurns(s);
        for (const auto& r : playComputerTurns(s, library)) ASSERT_TRUE(r.ok()) << script << " year " << s.year << ": " << r.error;
        processYear(s);
        if (s.year % 20 == 0) {
          ASSERT_EQ(saveGame(loadGame(saveGame(s))), saveGame(s));
        }
      }
    }
}

// One Strategist among five Advanced: an even share would be 2 or 3 of these 16 games.
TEST(Games, StrategistIsHardToBeat) {
  const ScriptLibrary library;
  int won = 0;
  for (std::uint32_t seed = 1; seed <= 16; ++seed) {
    auto s = computerGame("advanced", 6, seed);
    const int seat = 1 + static_cast<int>(seed % 6);
    s.country(seat).script = "strategist";
    while (s.outcome == Outcome::Running && s.country(seat).alive) {
      beginComputerTurns(s);
      for (const auto& r : playComputerTurns(s, library)) ASSERT_TRUE(r.ok()) << r.error;
      processYear(s);
    }
    won += winner(s) == seat;
  }
  EXPECT_GE(won, 6);
}
