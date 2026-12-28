#include "client/core/outlook.h"

#include <algorithm>

#include "client/core/orders.h"
#include "client/core/texts.h"
#include "engine/economy.h"

namespace general {

namespace {

constexpr std::size_t kMostHints = 3;

void sowAll(Country& c) {
  const int n = sowable(c);
  c.sown += n;
  c.grain -= trunc(static_cast<Real>(n) * c.sciences[Agrarian].value);
}

// The smallest number from 1 to `most` that helps, or 0.
template <class Helps> int least(int most, Helps helps) {
  if (most < 1 || !helps(most)) return 0;
  int low = 0, high = most;
  while (high - low > 1) {
    const int middle = low + (high - low) / 2;
    (helps(middle) ? high : low) = middle;
  }
  return high;
}

}  // namespace

Outlook outlook(const GameState& state, int country) {
  const auto& c = state.country(country);
  const Real price = c.sciences[Financial].value;
  Outlook o;
  o.unsown = sowable(c);
  o.idleScientists = c.idleScientists;
  const int open = c.area - c.sown;
  if (o.unsown == 0 && open > 0) {
    if (c.peasants > c.sown) o.withoutSeed = std::min(open, c.peasants - c.sown);
    else o.withoutPeasants = open;
  }
  o.crowded = c.population() + roundEven(static_cast<Real>(c.population()) * c.sciences[Demographic].value / 100 + 1) > populationLimit(c);

  const auto sold = [&](int n) {
    Country k = c;
    k.grain -= n;
    k.money += roundEven(n * price);
    return k;
  };
  const auto paid = [&](const Country& k) { return quietYear(state, country, k).missing == 0; };
  const auto year = quietYear(state, country, c);
  const int due = scientistWages(c.scientists) + soldierWages(c.soldiers);
  if (year.missing > 0) {
    o.wages = Outlook::Wages::Short;
    o.missing = year.missing;
    if (o.unsown > 0) {
      Country k = c;
      sowAll(k);
      o.sowingHelps = paid(k);
    }
    o.sellingHelps = least(c.grain, [&](int n) { return paid(sold(n)); });
    o.soldiersLessHelps = least(soldiersAtHome(state, country), [&](int n) {
      Country k = c;
      k.soldiers -= n;
      k.peasants += n;
      return paid(k);
    });
    o.scientistsLessHelps = least(c.idleScientists, [&](int n) {
      Country k = c;
      k.scientists -= n;
      k.peasants += n;
      return paid(k);
    });
    return o;
  }
  if (c.money < due) {
    o.wages = Outlook::Wages::FromGrain;
    o.grainSold = year.grainSold;
    Country seeded = c;
    sowAll(seeded);
    o.sellForSafety = least(seeded.grain, [&](int n) { return sold(n).money >= due; });
  }
  if (o.unsown == 0) {
    Country next = year.after;
    sowAll(next);
    o.shortNextYear = quietYear(state, country, next).missing > 0;
  }
  return o;
}

std::vector<Line> outlookLines(const GameState& state, int country) {
  const auto o = outlook(state, country);
  const auto grain = [](int n) { return tr("unit.grain", n); };
  const auto area = [](int n) { return tr("unit.area", n); };
  std::vector<Line> lines;
  switch (o.wages) {
    case Outlook::Wages::Safe: lines.push_back({tr("outlook.safe"), Tone::Good, true}); break;
    case Outlook::Wages::FromGrain:
      lines.push_back({tr("outlook.grain", grain(o.grainSold)), Tone::Money, true});
      if (o.sellForSafety > 0) lines.push_back({tr("outlook.sell", grain(o.sellForSafety))});
      break;
    case Outlook::Wages::Short:
      lines.push_back({tr("outlook.missing", money(o.missing)), Tone::Bad, true});
      if (o.sowingHelps) lines.push_back({tr("outlook.help.sow")});
      if (o.sellingHelps > 0) lines.push_back({tr("outlook.help.sell", grain(o.sellingHelps))});
      if (o.soldiersLessHelps > 0) lines.push_back({tr("outlook.help.soldiers", o.soldiersLessHelps)});
      if (o.scientistsLessHelps > 0) lines.push_back({tr("outlook.help.scientists", o.scientistsLessHelps)});
      if (lines.size() == 1) lines.push_back({tr("outlook.help.none")});
      break;
  }
  std::vector<Line> hints;
  // Nothing else matters while the wages are short.
  if (o.wages == Outlook::Wages::Short) return lines;
  if (o.unsown > 0) hints.push_back({tr("outlook.unsown", area(o.unsown)), Tone::Money});
  if (o.shortNextYear) hints.push_back({tr("outlook.next"), Tone::Bad});
  if (o.idleScientists > 0) hints.push_back({tr("outlook.idle", o.idleScientists)});
  if (o.withoutSeed > 0) hints.push_back({tr("outlook.seed", area(o.withoutSeed))});
  if (o.crowded) hints.push_back({tr("outlook.limit")});
  if (o.withoutPeasants > state.country(country).area / 20) hints.push_back({tr("outlook.peasants", area(o.withoutPeasants))});
  if (hints.size() > kMostHints) hints.resize(kMostHints);
  lines.insert(lines.end(), hints.begin(), hints.end());
  return lines;
}

}  // namespace general
