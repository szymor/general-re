#include "engine/game.h"

#include <algorithm>
#include <stdexcept>

#include "engine/battle.h"
#include "engine/economy.h"
#include "engine/map.h"

namespace general {
namespace {

void updateAttitudes(GameState& state, int country) {
  for (int j = 1; j <= state.countryCount; ++j) {
    auto& anger = state.relation(country, j).anger;
    if (anger > 0) --anger;
  }
  for (int j = 1; j <= state.countryCount; ++j) {
    if (!state.country(j).alive) continue;
    auto& r = state.relation(country, j);
    const auto improve = [&] { r.attitude = std::min(100, r.attitude + 5); };
    const auto worsen = [&] { r.attitude = std::max(0, r.attitude - 2); };
    const int anger = std::min(r.anger, 5);  // 5^3 already exceeds the scale
    r.attitude = std::max(0, r.attitude - anger * anger * anger);
    if (!r.neighbour) {
      improve();
      continue;
    }
    const double relative = relativeStrength(state, j, country);
    if (r.anger == 0 && state.relation(j, country).anger == 0) {
      if (relative < 0.7L) improve();
      if (relative < 1.01L) improve();
    }
    if (relative > 1.2L) worsen();
    if (relative > 1.6L) worsen();
    if (relative > 1.8L) worsen();
  }
}

void recordHistory(GameState& state) {
  auto& year = state.history.emplace_back();
  for (int i = 1; i <= state.countryCount; ++i) {
    const auto& c = state.country(i);
    YearRecord r;
    if (c.alive) {
      const int harvest = 2 * trunc(static_cast<Real>(c.sown) * c.sciences[Agrarian].value);
      r = {c.area, c.soldiers, c.scientists, c.money, c.grain, c.peasants, harvest, {}};
      for (std::size_t k = 0; k < kSciences; ++k) r.levels[k] = c.sciences[k].level;
    }
    year.push_back(r);
  }
}

void recordBattles(GameState& state, const Events& events) {
  state.battles.clear();
  for (const auto& e : events) {
    const auto v = [&](std::size_t i) { return e.values[i]; };
    if (e.type == EventType::BattleStarted) {
      auto& b = state.battles.emplace_back();
      b.attacker = e.country;
      b.defender = e.other;
      b.border = v(0) != 0;
      b.prepared = v(1) != 0;
      b.attackers = v(2) + v(3) + v(4);
      b.defenders = v(5) + v(6) + v(7);
      b.attackerMorale = v(8);
      b.defenderMorale = v(9);
    } else if (e.type == EventType::BattleEnded && !state.battles.empty()) {
      auto& b = state.battles.back();
      b.result = v(0);
      b.rounds = v(2);
      b.attackersLeft = v(3);
      b.defendersLeft = v(4);
      b.land = v(5);
    }
  }
}

Outcome findOutcome(const GameState& state) {
  if (state.alive() <= 1) return Outcome::Won;
  if (state.startedWithHumans) {
    bool human = false;
    for (int c = 1; c <= state.countryCount; ++c)
      human |= state.country(c).alive && state.country(c).controller == Controller::Human;
    if (!human) return Outcome::NoHumansLeft;
  }
  return state.year >= kLastYear ? Outcome::Draw : Outcome::Running;
}

}  // namespace

GameState newGame(const GameSetup& setup) {
  const int n = static_cast<int>(setup.players.size());
  if (n < 2 || n > kMaxCountries) throw std::invalid_argument("a game needs 2 to 20 countries");
  if (setup.width < kMinWidth || setup.width > kMaxWidth) throw std::invalid_argument("the map must be 50 to 100 cells wide");
  if (setup.difficulty == Difficulty::Expert && setup.width != kMaxWidth)
    throw std::invalid_argument("Expert games use a map 100 cells wide");

  GameState state;
  state.rules = setup.rules;
  state.difficulty = setup.difficulty;
  state.countryCount = n;
  state.rng = Rng(setup.seed);
  state.map = generateMap(setup.width, n, state.rng, setup.round);

  const Real land = static_cast<Real>(setup.width * setup.width) / n;
  int discovery = trunc(land / 5);
  if (discovery > 100) discovery = trunc(static_cast<Real>(discovery) / 3 + 100);
  state.scienceUnit = static_cast<float>(static_cast<Real>(discovery) / 5);

  static constexpr std::array<float, kSciences> value{1, 3, 1, 10, 100, 1}, step{0.07f, 0.2f, 0.05f, 0.5f, 10, 0.1f};
  int personality = state.rng.below(3) + 1;
  for (int i = 1; i <= n; ++i) {
    const auto& player = setup.players[static_cast<std::size_t>(i - 1)];
    auto& c = state.country(i);
    c.name = player.name;
    c.ruler = player.ruler;
    c.controller = player.controller;
    if (player.controller == Controller::Computer) c.script = player.script;
    state.startedWithHumans |= player.controller == Controller::Human;
    c.personality = personality;
    personality = personality % 3 + 1;
    c.alive = true;
    c.peasants = roundEven(land / 1.1L);
    c.grain = 2 * c.peasants;
    for (std::size_t k = 0; k < kSciences; ++k) c.sciences[k] = {0, value[k], step[k], 0, discovery, 0};
  }
  for (int slot = 1; slot <= kMaxGenerals; ++slot) resetGeneral(state, slot);
  Events none;
  refreshBorders(state, none);
  return state;
}

double strength(const Country& c) {
  if (c.area == 0) return 0;
  const double density = std::min(2.0, static_cast<double>(static_cast<Real>(c.population()) / c.area));
  return static_cast<double>(static_cast<Real>(c.area) * density / 2 + c.area);
}

double relativeStrength(const GameState& state, int other, int country) {
  const double own = strength(state.country(country));
  return own == 0 ? 0 : static_cast<double>(static_cast<Real>(strength(state.country(other))) / own);
}

int openBorders(const GameState& state, int country) {
  const int n = state.country(country).neighbours();
  return holdsCorner(state.map, country) ? n / 2 + 1 : n;
}

void beginComputerTurns(GameState& state) {
  for (int c = 1; c <= state.countryCount; ++c) updateAttitudes(state, c);
}

Events processYear(GameState& state) {
  Events events;
  if (state.outcome != Outcome::Running) return events;
  recordHistory(state);
  for (int c = 1; c <= state.countryCount; ++c) state.country(c).landGained = 0;
  runGenerals(state, events);
  recordBattles(state, events);
  runEconomy(state, events);
  ++state.year;
  state.outcome = findOutcome(state);
  if (state.outcome != Outcome::Running)
    events.push_back({EventType::GameEnded, winner(state), 0, 0, 0, {static_cast<int>(state.outcome)}});
  return events;
}

int winner(const GameState& state) {
  if (state.outcome != Outcome::Won) return 0;
  for (int c = 1; c <= state.countryCount; ++c)
    if (state.country(c).alive) return c;
  return 0;
}

int score(const GameState& state, int country) {
  if (state.difficulty == Difficulty::Training || country == 0 || winner(state) != country) return 0;
  return scoreIfWon(state, country);
}

int scoreIfWon(const GameState& state, int country) {
  const auto& c = state.country(country);
  const Real size = state.countryCount + c.destroyed;
  int levels = 0;
  for (const auto& s : c.sciences) levels += s.level;
  const int saves = state.difficulty == Difficulty::Expert ? state.saves : 0;
  return roundEven((size * size * (150 - state.year) + levels) / (saves + 1));
}

}  // namespace general
