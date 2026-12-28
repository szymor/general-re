#include "client/core/orders.h"

#include <algorithm>
#include <cmath>

#include "client/core/texts.h"
#include "engine/economy.h"
#include "engine/orders.h"

namespace general {

OrderResult Player::give(const Order& order) const {
  const auto result = apply(state, country, order);
  if (result == OrderResult::Ok && sent) sent({order});
  return result;
}

bool Player::name(int general, const std::string& name) const {
  if (!nameGeneral(state, country, general, name)) return false;
  if (sent) sent({{}, general, name});
  return true;
}

void gatherSoldiers(const Player& p) { p.give({OrderType::SetTroops, {p.country, 0, 0, 0}}); }

int soldiersAtHome(const GameState& state, int country) {
  return state.country(country).unassignedSoldiers + total(state.relation(country, country).troops);
}

bool orderGeneral(const Player& p, int slot, Duty duty, int target) {
  const int old = slot >= 1 && slot <= kMaxGenerals ? p.state.general(slot).target : 0;
  if (p.give({OrderType::SetGeneral, {slot, static_cast<int>(duty), target}}) != OrderResult::Ok) return false;
  if (old != 0 && old != p.country && p.state.relation(p.country, old).general == 0) setArmy(p, old, 0);
  return true;
}

bool dismissGeneral(const Player& p, int slot) {
  const int old = slot >= 1 && slot <= kMaxGenerals ? p.state.general(slot).target : 0;
  if (p.give({OrderType::DismissGeneral, {slot}}) != OrderResult::Ok) return false;
  if (old != 0 && old != p.country) setArmy(p, old, 0);
  return true;
}

void restAllGenerals(const Player& p) {
  for (int i = 0; i < kGeneralsPerCountry; ++i) orderGeneral(p, generalSlot(p.country, i), Duty::Rest, 0);
}

bool setArmy(const Player& p, int target, int soldiers) {
  if (soldiers < 0) return false;
  return p.give({OrderType::SetTroops, {target, (soldiers + 2) / 3, (soldiers + 1) / 3, soldiers / 3}}) == OrderResult::Ok;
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
  // That rule does not know about new levels of science and the seed for the next year.
  const auto paid = [&](int n) {
    Country k = c;
    k.money -= n * kRecruitCost;
    k.peasants -= n;
    (soldiers ? k.soldiers : k.scientists) += n;
    return quietYear(state, country, std::move(k)).missing == 0;
  };
  if (best == 0 || paid(best)) return best;
  int low = 0;
  while (best - low > 1) {
    const int middle = low + (best - low) / 2;
    (paid(middle) ? low : best) = middle;
  }
  return low;
}

int workAfterThisYear(const Country& c, int science) {
  const auto& s = c.sciences[static_cast<std::size_t>(science)];
  return trunc(static_cast<Real>(s.progress) + static_cast<Real>(s.scientists) * c.sciences[Scientific].value);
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

QuietYear quietYear(const GameState& state, int country, Country c) {
  QuietYear y;
  Events events;
  harvest(c);
  growPopulation(c);
  // Before the wages: a new agrarian level needs more seed, so less grain can be sold for them.
  advanceSciences(c, state.scienceUnit, country, events);
  const int grain = c.grain;
  payWages(c, country, events);
  for (const auto& e : events)
    if (e.type == EventType::WagesShort) y.missing += e.values[1] - e.values[2];
  y.grainSold = grain - c.grain;
  y.after = std::move(c);
  return y;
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
  advanceSciences(c, state.scienceUnit, country, events);
  payWages(c, country, events);
  for (const auto& e : events)
    if (e.type == EventType::WagesShort) (e.values[0] == 0 ? f.unpaidScientists : f.unpaidSoldiers) = true;
  return f;
}

int difficultyPercent(int width, int countries) {
  return static_cast<int>(std::lround(100.0 * width * countries / (kMaxCountries * 100.0)));
}

std::string money(int amount) {
  auto digits = std::to_string(amount < 0 ? -static_cast<long long>(amount) : amount);
  for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(static_cast<std::size_t>(i), "\u00a0");
  return (amount < 0 ? "–$" : "$") + digits;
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
