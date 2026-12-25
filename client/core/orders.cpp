#include "client/core/orders.h"

#include <algorithm>
#include <cmath>

#include "client/core/texts.h"
#include "engine/economy.h"
#include "engine/orders.h"

namespace general {

void gatherSoldiers(GameState& state, int country) { apply(state, country, {OrderType::SetTroops, {country, 0, 0, 0}}); }

int soldiersAtHome(const GameState& state, int country) {
  return state.country(country).unassignedSoldiers + total(state.relation(country, country).troops);
}

bool orderGeneral(GameState& state, int country, int slot, Duty duty, int target) {
  const int old = slot >= 1 && slot <= kMaxGenerals ? state.general(slot).target : 0;
  if (apply(state, country, {OrderType::SetGeneral, {slot, static_cast<int>(duty), target}}) != OrderResult::Ok) return false;
  if (old != 0 && old != country && state.relation(country, old).general == 0) setArmy(state, country, old, 0);
  return true;
}

bool dismissGeneral(GameState& state, int country, int slot) {
  const int old = slot >= 1 && slot <= kMaxGenerals ? state.general(slot).target : 0;
  if (apply(state, country, {OrderType::DismissGeneral, {slot}}) != OrderResult::Ok) return false;
  if (old != 0 && old != country) setArmy(state, country, old, 0);
  return true;
}

void restAllGenerals(GameState& state, int country) {
  for (int i = 0; i < kGeneralsPerCountry; ++i) orderGeneral(state, country, generalSlot(country, i), Duty::Rest, 0);
}

bool setArmy(GameState& state, int country, int target, int soldiers) {
  if (soldiers < 0) return false;
  return apply(state, country, {OrderType::SetTroops, {target, (soldiers + 2) / 3, (soldiers + 1) / 3, soldiers / 3}}) == OrderResult::Ok;
}

int payableRecruits(const GameState& state, int country, bool soldiers) {
  const auto& c = state.country(country);
  const double harvest = static_cast<double>(c.sown) * c.sciences[Agrarian].value * c.sciences[Financial].value;
  const int most = std::min(c.peasants, c.money / kRecruitCost);
  int best = 0;
  for (int n = 1; n <= most; ++n) {
    const double due = static_cast<double>(scientistWages(c.scientists + (soldiers ? 0 : n))) + soldierWages(c.soldiers + (soldiers ? n : 0));
    if (due > c.money - static_cast<double>(n) * kRecruitCost + harvest) break;
    best = n;
  }
  return best;
}

int scientistsForDiscovery(const Country& c, int science) {
  const auto& s = c.sciences[static_cast<std::size_t>(science)];
  int n = std::max(0, static_cast<int>((s.needed - s.progress) / static_cast<double>(c.sciences[Scientific].value)));
  while (trunc(static_cast<Real>(s.progress) + static_cast<Real>(n) * c.sciences[Scientific].value) < s.needed) ++n;
  return n;
}

int yearsToDiscovery(const Country& c, int science) {
  const auto& s = c.sciences[static_cast<std::size_t>(science)];
  int progress = s.progress;
  for (int years = 1; years < 99; ++years) {
    progress = trunc(static_cast<Real>(progress) + static_cast<Real>(s.scientists) * c.sciences[Scientific].value);
    if (progress >= s.needed) return years;
  }
  return 99;
}

Forecast forecast(const GameState& state, int country) {
  Country c = state.country(country);
  Forecast f;
  f.scientistWages = scientistWages(c.scientists);
  f.soldierWages = soldierWages(c.soldiers);
  const int grain = c.grain, people = c.population();
  harvest(c);
  f.grain = c.grain - grain;
  growPopulation(c);
  f.people = c.population() - people;
  f.balance = roundEven(static_cast<Real>(f.grain / 2) * c.sciences[Financial].value) - f.scientistWages - f.soldierWages;
  Events events;
  payWages(c, country, events);
  for (const auto& e : events)
    if (e.type == EventType::WagesShort) (e.values[0] == 0 ? f.unpaidScientists : f.unpaidSoldiers) = true;
  return f;
}

int difficultyPercent(int width, int countries) {
  return static_cast<int>(std::lround(100.0 * width * countries / (kMaxCountries * 100.0)));
}

std::string countryName(const GameState& state, int country) {
  const auto& name = state.country(country).name;
  if (name.empty() || name[0] != '#') return name;
  return tr("country." + name.substr(1));
}

std::string generalName(const GameState& state, int slot) {
  if (slot == kNitwit) return tr("general.nitwit");
  if (slot < 1 || slot > kMaxGenerals) return "?";
  if (!state.general(slot).name.empty()) return state.general(slot).name;
  return tr("general." + std::to_string((slot - 1) / kMaxCountries + 1)) + std::to_string((slot - 1) % kMaxCountries + 1);
}

}  // namespace general
