#include "engine/economy.h"

#include <algorithm>

namespace general {

int wages(int people, double exponent) {
  return people <= 0 ? 0 : trunc(std::pow(static_cast<Real>(people), static_cast<Real>(exponent)));
}

int sowable(const Country& c) {
  const int land = std::min(c.area, c.peasants) - c.sown;
  return std::max(0, std::min(land, trunc(static_cast<Real>(c.grain) / c.sciences[Agrarian].value)));
}

Real populationLimit(const Country& c) { return static_cast<Real>(c.area) * c.sciences[Urban].value; }

void harvest(Country& c) {
  c.sown = std::min(c.sown, c.area);
  c.grain += 2 * trunc(static_cast<Real>(c.sown) * c.sciences[Agrarian].value);
  c.sown = 0;
}

void growPopulation(Country& c) {
  const int people = c.population();
  const int growth = roundEven(static_cast<Real>(people) * c.sciences[Demographic].value / 100 + 1);
  const Real limit = populationLimit(c);
  if (people + growth <= limit)
    c.peasants += growth;
  else if (people < limit)
    c.peasants = roundEven(limit) - c.scientists - c.soldiers;
}

void advanceSciences(GameState& state, int country, Events& events) {
  auto& c = state.country(country);
  const Real unit = state.scienceUnit;
  for (int k = 0; k < kSciences; ++k) {
    auto& s = c.sciences[static_cast<std::size_t>(k)];
    s.progress = trunc(static_cast<Real>(s.progress) + static_cast<Real>(s.scientists) * c.sciences[Scientific].value);
    if (s.progress < s.needed) continue;
    ++s.level;
    s.progress -= s.needed;
    s.needed = roundEven(static_cast<Real>(s.level) * (unit / 1.2L) + s.needed + unit);
    s.value = static_cast<float>(static_cast<Real>(s.level) * (static_cast<Real>(s.step) / 5) + s.value + s.step);
    events.push_back({EventType::ScienceAdvanced, country, 0, 0, 0, {k, s.level}});
  }
}

namespace {

// Pays one group. Returns true if it had to be dismissed from its posts.
bool payGroup(Country& c, int country, int group, int& people, int& idle, Events& events) {
  const int due = wages(people, group == 0 ? kScientistWageExponent : kSoldierWageExponent);
  if (due <= 0) return false;
  if (c.money < due) {
    const int surplus = c.grain - trunc(static_cast<Real>(sowable(c)) * c.sciences[Agrarian].value + 1);
    if (surplus > 0) {
      const int worth = trunc(static_cast<Real>(surplus) * c.sciences[Financial].value);
      events.push_back({EventType::GrainSold, country, 0, 0, 0, {group, worth}});
      c.money += worth;
      c.grain -= surplus;
    }
  }
  if (c.money >= due) {
    c.money -= due;
    events.push_back({EventType::WagesPaid, country, 0, 0, 0, {group, due}});
    return false;
  }
  const int paid = c.money;
  const int died = std::min(people, trunc(static_cast<Real>(people) * (1 - static_cast<Real>(paid) / due)) + 1);
  c.money = 0;
  people -= died;
  idle = people;
  events.push_back({EventType::WagesShort, country, 0, 0, 0, {group, due, paid, died, people}});
  return true;
}

}  // namespace

void payWages(Country& c, int country, Events& events) {
  if (payGroup(c, country, 0, c.scientists, c.idleScientists, events))
    for (auto& s : c.sciences) s.scientists = 0;
  if (payGroup(c, country, 1, c.soldiers, c.unassignedSoldiers, events))
    for (auto& r : c.relations) r.troops = {};
}

void runEconomy(GameState& state, Events& events) {
  for (int i = 1; i <= state.countryCount; ++i) {
    auto& c = state.country(i);
    if (!c.alive) continue;
    const int grain = c.grain, people = c.population();
    harvest(c);
    const int worth = roundEven(static_cast<Real>(c.grain - grain) * c.sciences[Financial].value);
    events.push_back({EventType::GrainHarvested, i, 0, 0, 0, {c.grain - grain, worth}});
    growPopulation(c);
    const bool full = c.population() + 1 > populationLimit(c);
    events.push_back({EventType::PopulationGrew, i, 0, 0, 0, {c.population() - people, full}});
    advanceSciences(state, i, events);
    payWages(c, i, events);
  }
}

}  // namespace general
