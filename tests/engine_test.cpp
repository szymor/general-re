// One test per rule of docs/mechanics.md that the comparison with the original does not
// cover, above all the deliberate corrections in docs/bugs.md.
#include <gtest/gtest.h>

#include <algorithm>
#include <climits>
#include <set>

#include "engine/battle.h"
#include "engine/economy.h"
#include "engine/game.h"
#include "engine/map.h"
#include "engine/orders.h"
#include "engine/save.h"

using namespace general;

namespace {

GameState game(int countries = 3, std::uint32_t seed = 1, int width = 50) {
  GameSetup setup;
  setup.width = width;
  setup.seed = seed;
  for (int i = 0; i < countries; ++i) setup.players.push_back({"C" + std::to_string(i + 1), Controller::Human, ""});
  return newGame(setup);
}

int aNeighbour(const GameState& s, int country) {
  for (int j = 1; j <= s.countryCount; ++j)
    if (s.relation(country, j).neighbour) return j;
  return 0;
}

// Gives a country a general in slot `index`.
int addGeneral(GameState& s, int country, int index, General g) {
  const int slot = generalSlot(country, index);
  g.owner = country;
  g.deathAge = 90;
  s.general(slot) = g;
  return slot;
}

void addSoldiers(GameState& s, int country, int post, int n) {
  s.country(country).soldiers += n;
  s.relation(country, post).troops = {(n + 2) / 3, (n + 1) / 3, n / 3};
}

// Everything that must hold in any game.
void checkConsistency(const GameState& s) {
  int land = 0;
  for (int c = 1; c <= s.countryCount; ++c) {
    const auto& k = s.country(c);
    land += k.area;
    if (!k.alive) continue;
    int posted = k.unassignedSoldiers, busy = k.idleScientists;
    for (const auto& r : k.relations) posted += total(r.troops);
    for (const auto& science : k.sciences) busy += science.scientists;
    ASSERT_EQ(posted, k.soldiers);
    ASSERT_EQ(busy, k.scientists);
    ASSERT_GE(std::min({k.money, k.grain, k.sown, k.peasants, k.scientists, k.soldiers}), 0);
  }
  ASSERT_EQ(land, s.map.width * s.map.width);
  for (int slot = 1; slot <= kMaxGenerals; ++slot) {
    const auto& g = s.general(slot);
    if (g.owner != 0 && g.target != 0) {
      ASSERT_EQ(s.relation(g.owner, g.target).general, slot);
    }
  }
}

}  // namespace

TEST(NewGame, FairStart) {
  for (int n : {2, 6, 13, 20}) {
    const auto s = game(n, static_cast<std::uint32_t>(n), 60);
    int smallest = 60 * 60, largest = 0;
    for (int c = 1; c <= n; ++c) {
      smallest = std::min(smallest, s.country(c).area);
      largest = std::max(largest, s.country(c).area);
      EXPECT_GE(s.country(c).neighbours(), 1);
      EXPECT_EQ(s.country(c).peasants, s.country(1).peasants);
      EXPECT_EQ(s.country(c).grain, 2 * s.country(c).peasants);
      EXPECT_EQ(s.country(c).money, 0);
    }
    EXPECT_LE(largest - smallest, 1) << n;
    checkConsistency(s);
  }
}

TEST(NewGame, SameSeedSameGame) {
  EXPECT_EQ(saveGame(game(6, 5)), saveGame(game(6, 5)));
  EXPECT_NE(saveGame(game(6, 5)), saveGame(game(6, 6)));
}

TEST(NewGame, RefusesImpossibleSetups) {
  GameSetup setup;
  setup.players.resize(1);
  EXPECT_THROW(newGame(setup), std::invalid_argument);
  setup.players.resize(21);
  EXPECT_THROW(newGame(setup), std::invalid_argument);
  setup.players.resize(4);
  setup.width = 49;
  EXPECT_THROW(newGame(setup), std::invalid_argument);
  setup.width = 50;
  setup.difficulty = Difficulty::Expert;
  EXPECT_THROW(newGame(setup), std::invalid_argument);
}

TEST(Orders, SowingAndGrain) {
  auto s = game();
  auto& c = s.country(1);
  const int grain = c.grain, land = std::min(c.area, c.peasants);
  EXPECT_EQ(apply(s, 1, {OrderType::Sow, {land + 1}}), OrderResult::NotEnoughLand);
  EXPECT_EQ(apply(s, 1, {OrderType::Sow, {land}}), OrderResult::Ok);
  EXPECT_EQ(c.grain, grain - land);
  EXPECT_EQ(apply(s, 1, {OrderType::Sow, {1}}), OrderResult::NotEnoughLand);
  EXPECT_EQ(apply(s, 1, {OrderType::SellGrain, {c.grain + 1}}), OrderResult::NotEnoughGrain);
  EXPECT_EQ(apply(s, 1, {OrderType::SellGrain, {100}}), OrderResult::Ok);
  EXPECT_EQ(c.money, 1000);
  EXPECT_EQ(affordableGrain(c), 50);
  EXPECT_EQ(apply(s, 1, {OrderType::BuyGrain, {51}}), OrderResult::NotEnoughMoney);
  EXPECT_EQ(apply(s, 1, {OrderType::BuyGrain, {50}}), OrderResult::Ok);
  EXPECT_EQ(c.money, 0);
}

// Correction 12: buying as much as possible never costs more than the country has.
TEST(Orders, MaximumGrainIsAffordable) {
  auto s = game();
  auto& c = s.country(1);
  for (int level = 0; level < 40; ++level)
    for (int money = 0; money < 3000; money += 7) {
      c.sciences[Financial].value = 10 + 0.5f * static_cast<float>(level);
      c.money = money;
      c.grain = 0;
      const int n = affordableGrain(c);
      ASSERT_EQ(apply(s, 1, {OrderType::BuyGrain, {n}}), OrderResult::Ok);
      ASSERT_GE(c.money, 0);
      ASSERT_NE(apply(s, 1, {OrderType::BuyGrain, {1}}), OrderResult::Ok);
    }
}

TEST(Orders, PeopleAndPosts) {
  auto s = game();
  auto& c = s.country(1);
  c.money = 1050;
  EXPECT_EQ(apply(s, 1, {OrderType::RecruitSoldiers, {11}}), OrderResult::NotEnoughMoney);
  EXPECT_EQ(apply(s, 1, {OrderType::RecruitSoldiers, {6}}), OrderResult::Ok);
  EXPECT_EQ(apply(s, 1, {OrderType::RecruitScientists, {4}}), OrderResult::Ok);
  EXPECT_EQ(c.money, 50);
  const int j = aNeighbour(s, 1);
  EXPECT_EQ(apply(s, 1, {OrderType::SetTroops, {j, 3, 3, 1}}), OrderResult::NotEnoughPeople);
  EXPECT_EQ(apply(s, 1, {OrderType::SetTroops, {j, INT_MAX, INT_MAX, INT_MAX}}), OrderResult::NotEnoughPeople);
  EXPECT_EQ(apply(s, 1, {OrderType::SetTroops, {j, 3, 3, 0}}), OrderResult::Ok);
  EXPECT_EQ(apply(s, 1, {OrderType::DismissSoldiers, {1}}), OrderResult::NotEnoughPeople);
  EXPECT_EQ(apply(s, 1, {OrderType::SetTroops, {1, 0, 0, 0}}), OrderResult::Ok);
  EXPECT_EQ(apply(s, 1, {OrderType::SetTroops, {j, 1, 0, 0}}), OrderResult::Ok);
  EXPECT_EQ(apply(s, 1, {OrderType::DismissSoldiers, {5}}), OrderResult::Ok);
  EXPECT_EQ(apply(s, 1, {OrderType::SetScientists, {Urban, 5}}), OrderResult::NotEnoughPeople);
  EXPECT_EQ(apply(s, 1, {OrderType::SetScientists, {Urban, 4}}), OrderResult::Ok);
  EXPECT_EQ(apply(s, 1, {OrderType::DismissScientists, {1}}), OrderResult::NotEnoughPeople);
  checkConsistency(s);
}

TEST(Orders, Generals) {
  auto s = game();
  auto& c = s.country(1);
  c.money = 100'000'000;
  EXPECT_EQ(apply(s, 1, {OrderType::HireGeneral, {30, 31, 3, 10}}), OrderResult::Invalid);
  EXPECT_EQ(apply(s, 1, {OrderType::HireGeneral, {30, 1, 3, 0}}), OrderResult::Invalid);
  EXPECT_EQ(apply(s, 1, {OrderType::HireGeneral, {14, 1, 3, 1}}), OrderResult::Invalid);
  for (int i = 0; i < maxGenerals(s, 1); ++i) EXPECT_EQ(apply(s, 1, {OrderType::HireGeneral, {30, 1, 3, 10}}), OrderResult::Ok);
  EXPECT_EQ(apply(s, 1, {OrderType::HireGeneral, {30, 1, 3, 10}}), OrderResult::TooMany);
  EXPECT_EQ(s.general(1).duty, Duty::Study);

  const int j = aNeighbour(s, 1), attack = static_cast<int>(Duty::Attack), rest = static_cast<int>(Duty::Rest);
  EXPECT_EQ(apply(s, 1, {OrderType::SetGeneral, {1, attack, j}}), OrderResult::Ok);
  EXPECT_EQ(apply(s, 1, {OrderType::SetGeneral, {21, attack, j}}), OrderResult::Ok);  // replaces the first
  EXPECT_EQ(s.general(1).target, 0);
  EXPECT_EQ(s.relation(1, j).general, 21);
  EXPECT_EQ(apply(s, 1, {OrderType::SetGeneral, {21, attack, 1}}), OrderResult::Invalid);
  EXPECT_EQ(apply(s, 1, {OrderType::SetGeneral, {2, rest, 0}}), OrderResult::Invalid);  // another country's
  EXPECT_EQ(apply(s, 2, {OrderType::DismissGeneral, {21}}), OrderResult::Invalid);
  EXPECT_EQ(apply(s, 1, {OrderType::DismissGeneral, {21}}), OrderResult::Ok);
  EXPECT_EQ(s.relation(1, j).general, 0);
}

// Orders will arrive from the network: whatever they contain, the state stays consistent.
TEST(Orders, NonsenseIsHarmless) {
  auto s = game(5);
  Rng rng(3);
  const std::array<int, 8> odd{INT_MIN, -1, 0, 1, 5, 201, 40001, INT_MAX};
  for (int c = 1; c <= 5; ++c) s.country(c).money = 500'000;
  for (int n = 0; n < 200'000; ++n) {
    Order o{static_cast<OrderType>(rng.below(kOrderTypes + 2)), {}};
    for (auto& a : o.args) a = rng.below(3) == 0 ? odd[static_cast<std::size_t>(rng.below(8))] : rng.below(60);
    const int c = rng.below(8) - 1;
    const auto before = n % 500 == 0 ? saveGame(s) : std::string();
    const auto result = apply(s, c, o);
    if (!before.empty() && result != OrderResult::Ok) {
      ASSERT_EQ(saveGame(s), before);
    }
    if (n % 500 == 0) checkConsistency(s);
    if (n % 20'000 == 0) processYear(s);
  }
}

TEST(FinishTurn, DividesArmiesEvenly) {
  auto s = game();
  s.country(1).soldiers = 11;
  s.country(1).unassignedSoldiers = 4;
  const int j = aNeighbour(s, 1);
  s.relation(1, j).troops = {0, 0, 7};
  finishTurn(s, 1);
  EXPECT_EQ(s.relation(1, 1).troops, (Troops{2, 1, 1}));
  EXPECT_EQ(s.relation(1, j).troops, (Troops{3, 2, 2}));
  EXPECT_EQ(s.country(1).unassignedSoldiers, 0);
}

// Corrections 1 and 2
TEST(Corrections, AttackWithoutSoldiersDoesNothing) {
  for (bool original : {false, true}) {
    auto s = game();
    if (original) s.rules.compatibility = Compatibility::original();
    const int j = aNeighbour(s, 1);
    const int slot = addGeneral(s, 1, 0, {.age = 30, .speed = 50, .skill = 50});
    addSoldiers(s, j, j, 90);
    ASSERT_EQ(apply(s, 1, {OrderType::SetGeneral, {slot, static_cast<int>(Duty::Attack), j}}), OrderResult::Ok);
    Events events;
    runGenerals(s, events);
    EXPECT_EQ(total(s.relation(j, j).troops), original ? 0 : 90);
    EXPECT_EQ(s.relation(j, 1).anger, original ? 2 : 0);
    EXPECT_EQ(s.country(j).timesAttacked, original ? 1 : 0);
  }
}

// Correction 3
TEST(Corrections, RestedGeneralStudies) {
  for (bool original : {false, true}) {
    auto s = game();
    if (original) s.rules.compatibility = Compatibility::original();
    const int tired = addGeneral(s, 1, 0, {.age = 30, .skill = 50, .morale = 97});
    const int perfect = addGeneral(s, 1, 1, {.age = 30, .skill = 100, .morale = 97});
    Events events;
    runGenerals(s, events);
    EXPECT_EQ(s.general(tired).morale, 100);
    EXPECT_EQ(s.general(tired).duty, original ? Duty::Rest : Duty::Study);
    EXPECT_EQ(s.general(perfect).duty, Duty::Rest);
  }
}

// Correction 6
TEST(Corrections, SavingLowersTheScoreOnlyOnExpert) {
  auto s = game(2);
  s.country(2).alive = false;
  s.outcome = Outcome::Won;
  s.year = 50;
  s.country(1).destroyed = 1;
  s.country(1).sciences[Urban].level = 7;
  s.saves = 3;
  s.difficulty = Difficulty::Normal;
  EXPECT_EQ(score(s, 1), 907);  // (2 + 1)^2 * (150 - 50) + 7
  s.difficulty = Difficulty::Expert;
  EXPECT_EQ(score(s, 1), 227);
  s.difficulty = Difficulty::Training;
  EXPECT_EQ(score(s, 1), 0);
  EXPECT_EQ(score(s, 2), 0);
}

TEST(Generals, OldAge) {
  for (bool after : {true, false}) {
    auto s = game();
    s.rules.dieAfterMove = after;
    const int j = aNeighbour(s, 1);
    const int slot = addGeneral(s, 1, 0, {.age = 95, .speed = 50, .skill = 50});
    addSoldiers(s, 1, j, 60);
    apply(s, 1, {OrderType::SetGeneral, {slot, static_cast<int>(Duty::Attack), j}});
    Events events;
    runGenerals(s, events);
    // Either way he no longer attacks; the option decides how long he leads his army.
    EXPECT_EQ(s.country(j).timesAttacked, 0);
    EXPECT_EQ(s.general(slot).owner, 0);
    EXPECT_EQ(s.relation(1, j).general, 0);
  }
}

TEST(Battle, ConquestAndPopulation) {
  for (bool join : {false, true}) {
    auto s = game(2);
    s.rules.populationToWinner = join;
    const int peasants = s.country(1).peasants, others = s.country(2).peasants;
    addGeneral(s, 1, 0, {.age = 30, .speed = 100, .skill = 100});
    addSoldiers(s, 1, 2, 9000);
    apply(s, 1, {OrderType::SetGeneral, {1, static_cast<int>(Duty::Attack), 2}});
    addSoldiers(s, 2, 2, 3);
    const auto events = processYear(s);
    EXPECT_EQ(s.outcome, Outcome::Won);
    EXPECT_EQ(winner(s), 1);
    EXPECT_FALSE(s.country(2).alive);
    EXPECT_EQ(s.country(1).area, 2500);
    EXPECT_EQ(s.country(1).destroyed, 1);
    EXPECT_GE(s.country(1).population(), join ? peasants + others : 0);
    EXPECT_EQ(std::count_if(events.begin(), events.end(), [](const Event& e) { return e.type == EventType::CountryDestroyed; }), 1);
    EXPECT_EQ(events.back().type, EventType::GameEnded);
    EXPECT_EQ(apply(s, 1, {OrderType::Sow, {1}}), OrderResult::NotPlaying);
  }
}

TEST(Events, StayPrivate) {
  const Event battle{EventType::BattleStarted, 1, 2, 0, 0, {}};
  EXPECT_TRUE(battle.visibleTo(1) && battle.visibleTo(2));
  EXPECT_FALSE(battle.visibleTo(3));
  const Event recalled{EventType::ArmyRecalled, 1, 2, 0, 0, {}};
  EXPECT_FALSE(recalled.visibleTo(2));
  const Event destroyed{EventType::CountryDestroyed, 1, 2, 0, 0, {}};
  EXPECT_TRUE(destroyed.visibleTo(3));
}

TEST(Economy, UnpaidPeopleLeaveTheirPosts) {
  auto s = game();
  auto& c = s.country(1);
  addSoldiers(s, 1, 1, 300);
  c.money = 0;
  Events events;
  payWages(c, 1, events);
  EXPECT_LT(c.soldiers, 300);
  EXPECT_EQ(c.unassignedSoldiers, c.soldiers);
  ASSERT_FALSE(events.empty());
  EXPECT_EQ(events.back().type, EventType::WagesShort);
}

TEST(RoundMap, HasNoEdges) {
  for (int width : {50, 51, 100}) {
    Rng rng(3);
    const auto map = generateMap(width, 10, rng, true);
    for (int cell = 0; cell < width * width; ++cell) {
      const auto place = [&](int c) { return toGlobe((c % width + 0.5) / width, (c / width + 0.5) / width); };
      const auto here = place(cell);
      EXPECT_NEAR(here.x * here.x + here.y * here.y + here.z * here.z, 1, 1e-9);
      const auto back = fromGlobe(here);
      EXPECT_NEAR(back[0] * width, cell % width + 0.5, 1e-6);
      EXPECT_NEAR(back[1] * width, cell / width + 0.5, 1e-6);
      for (int next : neighbourCells(map, cell)) {
        ASSERT_GE(next, 0);
        ASSERT_LT(next, width * width);
        const auto theirs = neighbourCells(map, next);
        EXPECT_NE(std::find(theirs.begin(), theirs.end(), cell), theirs.end()) << cell << ' ' << next;
        // They touch on the globe, too.
        const auto there = place(next);
        EXPECT_LT(std::hypot(here.x - there.x, here.y - there.y, here.z - there.z), 7.0 / width);
      }
    }
  }
}

TEST(RoundMap, GivesEveryCountryTheSameLandAndMoreNeighbours) {
  int neighbours[2] = {};
  for (bool round : {false, true})
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
      GameSetup setup;
      setup.width = 60;
      setup.round = round;
      setup.seed = seed;
      for (int i = 0; i < 10; ++i) setup.players.push_back({"country", Controller::Computer, "", ""});
      const auto s = newGame(setup);
      for (int c = 1; c <= 10; ++c) {
        EXPECT_NEAR(s.country(c).area, 360, 1);
        EXPECT_TRUE(!round || !holdsCorner(s.map, c));
        neighbours[round] += s.country(c).neighbours();
        for (int k = 1; k <= 10; ++k)
          EXPECT_EQ(s.relation(c, k).neighbour, areNeighbours(s.map, c, k));
      }
    }
  EXPECT_GT(neighbours[1], neighbours[0] * 11 / 10);
}

TEST(Game, EndsInADraw) {
  auto s = game(2);
  while (s.outcome == Outcome::Running) processYear(s);
  EXPECT_EQ(s.outcome, Outcome::Draw);
  EXPECT_EQ(s.year, kLastYear);
  EXPECT_EQ(s.history.size(), static_cast<std::size_t>(kLastYear - 1));
  EXPECT_EQ(winner(s), 0);
}
