#include "engine/battle.h"

#include <algorithm>
#include <numeric>

#include "engine/map.h"
#include "engine/tables.h"

namespace general {
namespace {

constexpr int kMaxRounds = 20;

void lower(int& value, int by) { value = std::max(0, value - by); }

const StrikeEffect& effect(int order, int enemyOrder, int type) {
  return kStrikeTable[static_cast<std::size_t>(order)][static_cast<std::size_t>(enemyOrder)][static_cast<std::size_t>(type)];
}

struct Strike {
  int killed = 0;
  bool destroyed = false;
  Troops byType{};
};

// `own` strikes the army of `enemy` that faces it.
Strike strike(GameState& state, int own, int enemy, int order, int enemyOrder) {
  auto& mine = state.relation(own, enemy).troops;
  auto& theirSide = state.relation(enemy, own);
  auto& theirs = theirSide.troops;
  auto& me = state.country(own);
  auto& foe = state.country(enemy);
  const Real myStrength = me.sciences[Military].value, theirStrength = foe.sciences[Military].value;

  double damage = 0, resistance = 0;
  int gain = 0, loss = 0;
  for (int t = 0; t < kTroopTypes; ++t) {
    const auto& e = effect(order, enemyOrder, t);
    const auto i = static_cast<std::size_t>(t);
    damage = static_cast<double>(static_cast<Real>(mine[i]) * e.damage * myStrength / 100 / (theirSide.prepared ? 2 : 1) + damage);
    resistance = static_cast<double>(static_cast<Real>(theirs[i]) * theirStrength + resistance);
    gain += mine[i] * e.ownMoraleGain;
    loss += mine[i] * e.enemyMoraleLoss;
  }
  const int before = total(theirs);
  Strike result;
  result.killed = before == 0 ? 0 : std::max(1, roundEven(static_cast<Real>(damage) / (static_cast<Real>(resistance) / before)));
  if (result.killed >= before) {
    result.killed = before;
    result.destroyed = true;
    if (theirSide.general != 0 && theirSide.general != kNitwit) {
      auto& g = state.general(theirSide.general);
      g.target = 0;
      g.duty = Duty::Rest;
      theirSide.general = 0;
    }
    foe.soldiers -= before;
    result.byType = theirs;
    theirs = {};
    return result;
  }
  for (int left = result.killed; left > 0;)
    for (std::size_t t = 0; t < theirs.size(); ++t)
      if (left > 0 && theirs[t] > 0) {
        --theirs[t];
        ++result.byType[t];
        --left;
      }
  foe.soldiers -= result.killed;
  const int attackers = total(mine), survivors = before - result.killed;
  me.battleMorale = std::min(100, roundEven((static_cast<Real>(me.battleMorale) * attackers + gain) / attackers));
  foe.battleMorale = std::max(0, roundEven((static_cast<Real>(foe.battleMorale) * survivors - loss) / survivors));
  return result;
}

// Exchanges the home army of `country` with its army facing `enemy`.
void swapHomeArmy(GameState& state, int country, int enemy) {
  auto& border = state.relation(country, enemy);
  auto& home = state.relation(country, country);
  std::swap(border.troops, home.troops);
  std::swap(border.general, home.general);
  if (border.general != 0) state.general(border.general).target = enemy;
  if (home.general != 0) state.general(home.general).target = country;
}

void destroyCountry(GameState& state, int winner, int loser, Events& events) {
  auto& dead = state.country(loser);
  auto& w = state.country(winner);
  if (state.rules.populationToWinner) w.peasants += dead.peasants;
  ++w.destroyed;
  dead.alive = false;
  for (int c = 1; c <= state.countryCount; ++c)
    if (state.country(c).alive) {
      auto& attitude = state.relation(c, winner).attitude;
      attitude = roundEven(static_cast<Real>(attitude) / 3);
    }
  events.push_back({EventType::CountryDestroyed, winner, loser, 0, 0, {}});
}

int captureLand(GameState& state, int attacker, int defender, int speed, int survivors, Events& events) {
  const int before = state.country(defender).area;
  const int taken = transferLand(state.map, defender, attacker, cellsCaptured(speed, survivors));
  state.country(attacker).landGained += taken;
  const int share = roundEven(static_cast<Real>(before) / (taken + 1));
  lower(state.relation(defender, attacker).attitude, share < 4 ? 100 : share < 6 ? 35 : share < 8 ? 20 : share < 11 ? 7 : 1);
  if (before == taken) destroyCountry(state, attacker, defender, events);
  return taken;
}

void gainExperience(GameState& state, int slot, int rounds, Events& events) {
  if (slot == kNitwit) return;
  auto& g = state.general(slot);
  if (g.owner == 0) return;
  const int before = g.skill;
  g.skill = std::min(100, g.skill + rounds / 2);
  if (g.skill > before) events.push_back({EventType::GeneralImproved, g.owner, 0, slot, 0, {g.skill - before}});
}

struct Clash {
  BattleResult result;
  int defendingGeneral;
};

// One battle between the armies on the border of attacker and defender.
Clash fight(GameState& state, int slot, int attacker, int defender, bool border, Events& events) {
  auto& defence = state.relation(defender, attacker);
  auto& offence = state.relation(attacker, defender);
  auto& general = state.general(slot);
  lower(defence.attitude, 3);

  if (defence.general == 0) {
    state.general(kNitwit) = {defender, attacker, 0, 0, 1, 0, 100, 1, Duty::Rest};
    defence.general = kNitwit;
  }
  const int enemySlot = defence.general;
  auto& enemy = state.general(enemySlot);
  defence.prepared = enemy.duty == Duty::Defend && general.speed < enemy.speed;
  state.country(attacker).battleMorale = general.morale;
  state.country(defender).battleMorale = enemy.morale;
  events.push_back({EventType::BattleStarted, attacker, defender, slot, enemySlot,
                    {border, defence.prepared, offence.troops[0], offence.troops[1], offence.troops[2],
                     defence.troops[0], defence.troops[1], defence.troops[2], state.country(attacker).battleMorale,
                     state.country(defender).battleMorale}});
  const auto report = [&](int own, int other, int order, int previous, const Strike& hit) {
    events.push_back({EventType::BattleRound, own, other, 0, 0,
                      {order, previous, hit.killed, total(state.relation(own, other).troops),
                       total(state.relation(other, own).troops), state.country(own).battleMorale,
                       state.country(other).battleMorale, hit.byType[0], hit.byType[1], hit.byType[2]}});
  };

  auto result = BattleResult::Draw;
  int rounds = 0, defenderOrder = 1;
  while (result == BattleResult::Draw && rounds < kMaxRounds) {
    ++rounds;
    const int order = chooseOrder(state, attacker, defender, slot, defenderOrder);
    auto hit = strike(state, attacker, defender, order, defenderOrder);
    report(attacker, defender, order, defenderOrder, hit);
    if (hit.destroyed) {
      result = BattleResult::AttackerWon;
      break;
    }
    const int reply = chooseOrder(state, defender, attacker, enemySlot, order);
    hit = strike(state, defender, attacker, reply, order);
    report(defender, attacker, reply, order, hit);
    if (hit.destroyed) result = BattleResult::DefenderWon;
    defenderOrder = reply;
  }
  defence.prepared = false;

  const int survivors = total(offence.troops);
  int taken = 0;
  if (result == BattleResult::AttackerWon) {
    if (border) {
      lower(defence.anger, 2);
    } else {
      lower(defence.attitude, 3);
      lower(offence.attitude, 5);
      taken = captureLand(state, attacker, defender, general.speed, survivors, events);
    }
  } else if (result == BattleResult::DefenderWon) {
    lower(offence.attitude, 4);
  }
  gainExperience(state, slot, rounds, events);
  gainExperience(state, enemySlot, rounds, events);
  lower(general.morale, border ? 5 : 10);
  if (enemySlot != kNitwit)
    lower(enemy.morale, 5);
  else
    defence.general = 0;
  events.push_back({EventType::BattleEnded, attacker, defender, slot, enemySlot,
                    {static_cast<int>(result), border, rounds, survivors, total(defence.troops), taken}});
  return {result, enemySlot};
}

void attack(GameState& state, int slot, std::vector<int>& turnOrder, Events& events) {
  const int attacker = state.general(slot).owner, defender = state.general(slot).target;
  const bool swapsForNothing = state.rules.compatibility.emptyAttackSwapsArmies;
  const bool hasTroops = total(state.relation(attacker, defender).troops) > 0;
  if (!hasTroops && !swapsForNothing) return;

  ++state.country(defender).timesAttacked;
  state.relation(defender, attacker).anger += 2;
  for (bool again = true; again;) {
    const bool border = state.relation(defender, attacker).general != 0;
    if (!border) swapHomeArmy(state, defender, attacker);
    if (!hasTroops) return;  // version 4.5h leaves the armies swapped
    const auto clash = fight(state, slot, attacker, defender, border, events);
    // A general whose army was destroyed loses his own turn this year.
    const int beaten = clash.result == BattleResult::AttackerWon ? clash.defendingGeneral
                       : clash.result == BattleResult::DefenderWon ? slot
                                                                   : 0;
    if (beaten != 0) std::replace(turnOrder.begin(), turnOrder.end(), beaten, 0);
    if (!border) swapHomeArmy(state, defender, attacker);
    refreshBorders(state, events);
    again = border && clash.result == BattleResult::AttackerWon;
  }
}

void act(GameState& state, int slot, std::vector<int>& turnOrder, Events& events) {
  auto& g = state.general(slot);
  ++g.age;
  switch (g.duty) {
    case Duty::Study:
      g.skill += g.grade;
      if (g.skill > 100) {
        g.skill = 100;
        if (g.morale < 100) g.duty = Duty::Rest;
      }
      break;
    case Duty::Rest:
      if (g.morale < 96) {
        g.morale += 5;
      } else {
        g.morale = 100;
        if (g.skill < 100 && !state.rules.compatibility.restNeverEnds) g.duty = Duty::Study;
      }
      break;
    case Duty::Defend: lower(g.morale, 3); break;
    case Duty::Attack: attack(state, slot, turnOrder, events); break;
  }
}

}  // namespace

int generalPrice(int mapWidth, int countries, int age, int skill, int grade, int speed) {
  static constexpr std::array<int, 6> gradeFactor{1, 1, 3, 9, 18, 36};
  const Real pace = trunc(std::pow(static_cast<Real>(speed) * 0.3L, static_cast<Real>(1.15))) + 1;
  return roundEven(static_cast<Real>(mapWidth * mapWidth) / countries * (static_cast<Real>(skill) + 1) / 4 *
                   gradeFactor[static_cast<std::size_t>(grade)] / (static_cast<Real>(age) / 15) * pace);
}

int cellsCaptured(int speed, int survivors) {
  float each = static_cast<float>(0.7L + static_cast<Real>(speed) / 166), sum = 0;
  for (int i = 0; i < survivors; ++i) {
    each = static_cast<float>(0.9995L * each);
    sum = static_cast<float>(static_cast<Real>(sum) + each);
  }
  return trunc(sum);
}

int chooseOrder(const GameState& state, int own, int enemy, int slot, int enemyOrder) {
  const auto& g = state.general(slot);
  const auto& troops = state.relation(own, enemy).troops;
  const bool outnumbered = total(troops) < static_cast<Real>(total(state.relation(enemy, own).troops)) / 1.5L;
  int best = 1;
  double bestValue = 0;
  for (int order = 1; order <= kBattleOrders; ++order) {
    const auto& need = kOrderRequirements[static_cast<std::size_t>(order)];
    if (g.skill < need.skill || g.morale < need.generalMorale || state.country(own).battleMorale < need.soldiersMorale) continue;
    double value = 0;
    for (int t = 0; t < kTroopTypes; ++t)
      value = static_cast<double>(static_cast<Real>(troops[static_cast<std::size_t>(t)]) * effect(order, enemyOrder, t).damage + value + 1);
    if (outnumbered && (order == 6 || order == 7)) value *= 1000;
    if (value >= bestValue) {
      bestValue = value;
      best = order;
    }
  }
  return best;
}

void resetGeneral(GameState& state, int slot) {
  auto& g = state.general(slot);
  if (g.owner != 0 && g.target != 0) state.relation(g.owner, g.target).general = 0;
  g = General{};
  int extra = state.rng.below(40);
  if (state.rng.real() < 0.5L)
    extra /= 3;
  else if (state.rng.real() < 0.5L)
    extra /= 2;
  g.deathAge = 60 + extra;
}

void refreshBorders(GameState& state, Events& events) {
  const int n = state.countryCount;
  std::array<std::array<bool, kMaxCountries + 1>, kMaxCountries + 1> touching{};
  const auto& map = state.map;
  const auto mark = [&](int a, int b) {
    if (a != b) touching[static_cast<std::size_t>(a)][static_cast<std::size_t>(b)] = touching[static_cast<std::size_t>(b)][static_cast<std::size_t>(a)] = true;
  };
  for (int cell = 0; cell < map.width * map.width; ++cell)
    for (int next : neighbourCells(map, cell))
      if (next != kNoCell) mark(map.owner[static_cast<std::size_t>(cell)], map.owner[static_cast<std::size_t>(next)]);
  for (int c = 1; c <= n; ++c) {
    state.country(c).area = static_cast<int>(map.cells[static_cast<std::size_t>(c)].size());
    for (int j = 1; j <= n; ++j) state.relation(c, j).neighbour = touching[static_cast<std::size_t>(c)][static_cast<std::size_t>(j)];
  }
  for (int slot = 1; slot <= kMaxGenerals; ++slot) {
    auto& g = state.general(slot);
    if (g.owner == 0 || g.target == 0 || g.target == g.owner || state.relation(g.owner, g.target).neighbour) continue;
    state.relation(g.owner, g.target).general = 0;
    events.push_back({EventType::ArmyRecalled, g.owner, g.target, slot, 0, {}});
    g.target = 0;
    g.duty = Duty::Rest;
  }
  for (int c = 1; c <= n; ++c) {
    auto& country = state.country(c);
    if (!country.alive) continue;
    for (int j = 1; j <= n; ++j) {
      auto& r = state.relation(c, j);
      if (j == c || r.neighbour) continue;
      country.unassignedSoldiers += total(r.troops);
      r.troops = {};
    }
  }
}

void runGenerals(GameState& state, Events& events) {
  std::vector<int> order(kMaxGenerals);
  std::iota(order.begin(), order.end(), 1);
  // Generals of speed 0, which only version 4.5h can create, never act.
  std::erase_if(order, [&](int slot) { return state.general(slot).owner == 0 || state.general(slot).speed == 0; });
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return state.general(a).speed > state.general(b).speed; });

  std::vector<int> dying;
  const auto bury = [&](int slot) {
    events.push_back({EventType::GeneralDied, state.general(slot).owner, 0, slot, 0, {}});
    resetGeneral(state, slot);
  };
  for (std::size_t i = 0; i < order.size(); ++i) {
    const int slot = order[i];
    if (slot == 0 || !state.country(state.general(slot).owner).alive) continue;
    if (state.general(slot).age <= state.general(slot).deathAge)
      act(state, slot, order, events);
    else if (state.rules.dieAfterMove)
      dying.push_back(slot);  // his army keeps him for the rest of the year
    else
      bury(slot);
  }
  std::sort(dying.begin(), dying.end());
  for (int slot : dying) bury(slot);

  for (int c = 1; c <= state.countryCount; ++c) {
    auto& country = state.country(c);
    if (country.alive || country.population() == 0) continue;
    for (int i = 0; i < kGeneralsPerCountry; ++i)
      if (state.general(generalSlot(c, i)).owner != 0) resetGeneral(state, generalSlot(c, i));
    country.money = country.grain = country.sown = 0;
    country.peasants = country.scientists = country.soldiers = country.idleScientists = country.unassignedSoldiers = 0;
    for (auto& s : country.sciences) s.scientists = 0;
    for (auto& r : country.relations) r.troops = {}, r.general = 0;
  }
}

}  // namespace general
