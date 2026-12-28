#include <gtest/gtest.h>

#include <cstdio>

#include "engine/game.h"
#include "engine/orders.h"
#include "engine/save.h"

using namespace general;

namespace {

GameState someGame() {
  GameSetup setup;
  setup.width = 50;
  setup.seed = 7;
  setup.round = true;
  setup.players = {{"Łódź", Controller::Human, ""}, {"Россия", Controller::Computer, "standard"}, {"C", Controller::Computer, "advanced"}};
  auto s = newGame(setup);
  for (int year = 0; year < 3; ++year) {
    for (int c = 1; c <= 3; ++c) {
      apply(s, c, {OrderType::Sow, {200}});
      apply(s, c, {OrderType::SellGrain, {s.country(c).grain / 2}});
      apply(s, c, {OrderType::RecruitSoldiers, {5}});
      finishTurn(s, c);
    }
    beginComputerTurns(s);
    processYear(s);
  }
  s.country(2).memory["saving"] = 1;
  s.saves = 4;
  return s;
}

}  // namespace

TEST(Save, RestoresEverything) {
  const auto s = someGame();
  const auto data = saveGame(s);
  auto loaded = loadGame(data);
  EXPECT_EQ(saveGame(loaded), data);
  EXPECT_EQ(loaded.country(1).name, "Łódź");
  EXPECT_EQ(loaded.country(2).memory.at("saving"), 1);
  EXPECT_EQ(loaded.saves, 4);
  EXPECT_TRUE(loaded.map.round);
  EXPECT_EQ(loaded.history, s.history);
  // Both continue identically.
  auto original = s;
  for (auto* g : {&original, &loaded}) {
    beginComputerTurns(*g);
    processYear(*g);
  }
  EXPECT_EQ(saveGame(loaded), saveGame(original));
}

TEST(Save, RejectsDamagedFiles) {
  const auto data = saveGame(someGame());
  EXPECT_THROW(loadGame(""), SaveError);
  EXPECT_THROW(loadGame("GNRL"), SaveError);
  EXPECT_THROW(loadGame(std::string(5000, 'x')), SaveError);
  for (std::size_t n = 0; n < data.size(); n += 97) EXPECT_THROW(loadGame(data.substr(0, n)), SaveError) << n;
  EXPECT_THROW(loadGame(data + "x"), SaveError);
  for (std::size_t i = 0; i < data.size(); i += 53) {
    auto bad = data;
    bad[i] = static_cast<char>(bad[i] ^ 0x10);
    EXPECT_THROW(loadGame(bad), SaveError) << i;
  }
}

// Someone may also forge a file with a correct checksum. It must be refused or give a game
// that can be played without harm.
TEST(Save, SurvivesForgedFiles) {
  const auto data = saveGame(someGame());
  const auto checksum = [](const std::string& d, std::size_t n) {
    std::uint32_t crc = 0xffffffffu;
    for (std::size_t i = 0; i < n; ++i) {
      crc ^= static_cast<unsigned char>(d[i]);
      for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
  };
  int refused = 0, accepted = 0;
  Rng rng(1);
  for (int n = 0; n < 3000; ++n) {
    auto bad = data;
    // Half of the changes go to the part before the map, which holds most of the numbers.
    const int range = static_cast<int>(bad.size()) - 16;
    for (int k = 0; k <= rng.below(3); ++k) bad[static_cast<std::size_t>(12 + rng.below(range))] = static_cast<char>(rng.below(256));
    const auto crc = checksum(bad, bad.size() - 4);
    for (std::size_t k = 0; k < 4; ++k) bad[bad.size() - 4 + k] = static_cast<char>(crc >> (8 * k));
    try {
      auto s = loadGame(bad);
      beginComputerTurns(s);
      processYear(s);
      ++accepted;
    } catch (const SaveError&) {
      ++refused;
    }
  }
  EXPECT_GT(refused, 100);
  EXPECT_GT(accepted, 20);  // otherwise the checksum above is wrong
}

TEST(Save, Files) {
  const auto path = ::testing::TempDir() + "general_save_test.gnrl";
  const auto s = someGame();
  saveGameFile(s, path);
  EXPECT_EQ(saveGame(loadGameFile(path)), saveGame(s));
  std::remove(path.c_str());
  EXPECT_THROW(loadGameFile(path), SaveError);
}
