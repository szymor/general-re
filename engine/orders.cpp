#include "engine/orders.h"

#include <algorithm>

#include "engine/battle.h"
#include "engine/economy.h"

namespace general {
namespace {

OrderResult recruit(Country& c, int n, int& people, int& idle, int limit) {
  if (n < 0) return OrderResult::Invalid;
  if (n > c.peasants) return OrderResult::NotEnoughPeople;
  if (n > limit - people) return OrderResult::TooMany;
  if (n > c.money / kRecruitCost) return OrderResult::NotEnoughMoney;
  c.money -= n * kRecruitCost;
  c.peasants -= n;
  people += n;
  idle += n;
  return OrderResult::Ok;
}

OrderResult dismiss(Country& c, int n, int& people, int& idle) {
  if (n < 0) return OrderResult::Invalid;
  if (n > idle) return OrderResult::NotEnoughPeople;
  idle -= n;
  people -= n;
  c.peasants += n;
  return OrderResult::Ok;
}

OrderResult setTroops(GameState& state, int country, int target, const Troops& troops) {
  if (target < 1 || target > state.countryCount) return OrderResult::Invalid;
  if (target != country && !state.relation(country, target).neighbour) return OrderResult::NotNeighbour;
  auto& c = state.country(country);
  auto& post = state.relation(country, target).troops;
  long long wanted = 0;
  for (int t : troops) {
    if (t < 0) return OrderResult::Invalid;
    wanted += t;
  }
  const long long available = static_cast<long long>(c.unassignedSoldiers) + total(post);
  if (wanted > available) return OrderResult::NotEnoughPeople;
  c.unassignedSoldiers = static_cast<int>(available - wanted);
  post = troops;
  return OrderResult::Ok;
}

OrderResult hire(GameState& state, int country, int age, int skill, int grade, int speed) {
  const auto l = hiringLimits(state.rules);
  if (age < l.minAge || age > l.maxAge || skill < l.minSkill || skill > l.maxSkill || grade < l.minGrade ||
      grade > l.maxGrade || speed < l.minSpeed || speed > l.maxSpeed)
    return OrderResult::Invalid;
  if (state.generalCount(country) >= maxGenerals(state, country)) return OrderResult::TooMany;
  auto& c = state.country(country);
  const int price = generalPrice(state.map.width, state.countryCount, age, skill, grade, speed);
  if (price > c.money) return OrderResult::NotEnoughMoney;
  for (int i = 0; i < kGeneralsPerCountry; ++i) {
    auto& g = state.general(generalSlot(country, i));
    if (g.owner != 0) continue;
    const int deathAge = g.deathAge;
    g = General{country, 0, age, deathAge, speed, skill, 100, grade, Duty::Study};
    c.money -= price;
    return OrderResult::Ok;
  }
  return OrderResult::TooMany;
}

bool ownsGeneral(const GameState& state, int country, int slot) {
  return slot >= 1 && slot <= kMaxGenerals && state.general(slot).owner == country;
}

OrderResult setGeneral(GameState& state, int country, int slot, int duty, int target) {
  if (!ownsGeneral(state, country, slot) || duty < 0 || duty > 3) return OrderResult::Invalid;
  const auto d = static_cast<Duty>(duty);
  const bool posted = d == Duty::Defend || d == Duty::Attack;
  if (!posted && target != 0) return OrderResult::Invalid;
  if (posted) {
    if (target < 1 || target > state.countryCount || (d == Duty::Attack && target == country)) return OrderResult::Invalid;
    if (target != country && !state.relation(country, target).neighbour) return OrderResult::NotNeighbour;
  }
  auto& g = state.general(slot);
  if (g.target != 0) state.relation(country, g.target).general = 0;
  if (posted) {
    auto& post = state.relation(country, target).general;
    if (post != 0) {
      state.general(post).target = 0;
      state.general(post).duty = Duty::Rest;
    }
    post = slot;
  }
  g.target = posted ? target : 0;
  g.duty = d;
  return OrderResult::Ok;
}

}  // namespace

HiringLimits hiringLimits(const Rules& rules) {
  HiringLimits l;
  if (rules.compatibility.looseHiring) {
    l.maxSkill = 31;
    l.minSpeed = 0;
  }
  return l;
}

int maxGenerals(const GameState& state, int country) {
  return std::min(kGeneralsPerCountry, state.country(country).neighbours() + 2);
}

int affordableGrain(const Country& c) {
  const Real price = static_cast<Real>(c.sciences[Financial].value) * 2;
  int n = std::max(0, trunc(static_cast<Real>(c.money) / price) + 1);
  while (n > 0 && roundEven(n * price) > c.money) --n;
  return n;
}

OrderResult apply(GameState& state, int country, const Order& order) {
  if (country < 1 || country > state.countryCount) return OrderResult::Invalid;
  if (!state.country(country).alive || state.outcome != Outcome::Running) return OrderResult::NotPlaying;
  auto& c = state.country(country);
  const auto& a = order.args;
  const int n = a[0];
  switch (order.type) {
    case OrderType::Sow:
      if (n < 0) return OrderResult::Invalid;
      if (n > std::min(c.area, c.peasants) - c.sown) return OrderResult::NotEnoughLand;
      if (n > sowable(c)) return OrderResult::NotEnoughGrain;
      c.sown += n;
      c.grain -= trunc(static_cast<Real>(n) * c.sciences[Agrarian].value);
      return OrderResult::Ok;
    case OrderType::SellGrain:
      if (n < 0) return OrderResult::Invalid;
      if (n > c.grain) return OrderResult::NotEnoughGrain;
      c.grain -= n;
      c.money += roundEven(static_cast<Real>(n) * c.sciences[Financial].value);
      return OrderResult::Ok;
    case OrderType::BuyGrain:
      if (n < 0) return OrderResult::Invalid;
      if (n > affordableGrain(c)) return OrderResult::NotEnoughMoney;
      c.grain += n;
      c.money -= roundEven(static_cast<Real>(n) * c.sciences[Financial].value * 2);
      return OrderResult::Ok;
    case OrderType::RecruitScientists: return recruit(c, n, c.scientists, c.idleScientists, kMaxScientists);
    case OrderType::RecruitSoldiers: return recruit(c, n, c.soldiers, c.unassignedSoldiers, kMaxSoldiers);
    case OrderType::DismissScientists: return dismiss(c, n, c.scientists, c.idleScientists);
    case OrderType::DismissSoldiers: return dismiss(c, n, c.soldiers, c.unassignedSoldiers);
    case OrderType::SetScientists: {
      if (n < 0 || n >= kSciences || a[1] < 0) return OrderResult::Invalid;
      auto& s = c.sciences[static_cast<std::size_t>(n)];
      if (a[1] > c.idleScientists + s.scientists) return OrderResult::NotEnoughPeople;
      c.idleScientists += s.scientists - a[1];
      s.scientists = a[1];
      return OrderResult::Ok;
    }
    case OrderType::SetTroops: return setTroops(state, country, n, {a[1], a[2], a[3]});
    case OrderType::HireGeneral: return hire(state, country, a[0], a[1], a[2], a[3]);
    case OrderType::DismissGeneral:
      if (!ownsGeneral(state, country, n)) return OrderResult::Invalid;
      resetGeneral(state, n);
      return OrderResult::Ok;
    case OrderType::SetGeneral: return setGeneral(state, country, a[0], a[1], a[2]);
  }
  return OrderResult::Invalid;
}

bool nameGeneral(GameState& state, int country, int slot, const std::string& name) {
  if (!ownsGeneral(state, country, slot) || name.size() > kLongestName) return false;
  state.general(slot).name = name;
  return true;
}

OrderResult execute(GameState& state, int country, const Command& command) {
  if (command.general == 0) return apply(state, country, command.order);
  return nameGeneral(state, country, command.general, command.name) ? OrderResult::Ok : OrderResult::Invalid;
}

void finishTurn(GameState& state, int country) {
  if (country < 1 || country > state.countryCount || !state.country(country).alive) return;
  auto& c = state.country(country);
  state.relation(country, country).troops[0] += c.unassignedSoldiers;
  c.unassignedSoldiers = 0;
  for (auto& r : c.relations) {
    const int n = total(r.troops);
    r.troops = {(n + 2) / 3, (n + 1) / 3, n / 3};
  }
}

}  // namespace general
