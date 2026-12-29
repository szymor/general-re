#include "client/core/report.h"

#include "client/core/orders.h"
#include "client/core/texts.h"

namespace general {
namespace {

// Values of an event; 0 if there are fewer, as in a damaged file.
int value(const Event& e, std::size_t i) { return i < e.values.size() ? e.values[i] : 0; }

const char* const kScienceKeys[] = {"urban", "demographic", "agrarian", "financial", "military", "scientific"};

// The name a general had last year; he may be dead by now, and his place taken.
std::string nameThen(const Session& s, int slot) {
  if (const auto it = s.oldNames.find(slot); it != s.oldNames.end()) return it->second;
  GameState blank;
  return generalName(blank, slot);
}

std::string troops(const std::string& country, int a, int b, int c, int morale) {
  return tr("battle.troops", country, a, b, c, morale);
}

}  // namespace

std::vector<Line> yearReport(const Session& s, int viewer) {
  std::vector<Line> lines;
  for (const auto& e : s.events) {
    if (e.country != viewer) continue;
    const bool scientists = value(e, 0) == 0;
    switch (e.type) {
      case EventType::GeneralDied: lines.push_back({tr("report.died", nameThen(s, e.general)), Tone::Bad}); break;
      case EventType::ArmyRecalled:
        lines.push_back({tr("report.recalled", nameThen(s, e.general), countryName(s.state, e.other)), Tone::Info});
        break;
      case EventType::GrainHarvested: lines.push_back({tr("report.harvest", value(e, 0), value(e, 1)), Tone::Good}); break;
      case EventType::PopulationGrew:
        if (value(e, 0) > 0) lines.push_back({tr("report.people", value(e, 0)), Tone::Info});
        if (value(e, 1) != 0) lines.push_back({tr("report.full"), Tone::Bad});
        break;
      case EventType::ScienceAdvanced:
        if (value(e, 0) >= 0 && value(e, 0) < kSciences)
          lines.push_back({tr("report.science", tr(std::string("science.") + kScienceKeys[value(e, 0)]), value(e, 1)), Tone::Science, true});
        break;
      case EventType::GrainSold: lines.push_back({tr(scientists ? "report.sold.scientists" : "report.sold.soldiers", value(e, 1)), Tone::Money}); break;
      case EventType::WagesPaid: lines.push_back({tr(scientists ? "report.paid.scientists" : "report.paid.soldiers", value(e, 1)), Tone::Money}); break;
      case EventType::WagesShort:
        lines.push_back({tr(scientists ? "report.short.scientists" : "report.short.soldiers", value(e, 1), value(e, 2), value(e, 3)), Tone::Bad, true});
        break;
      case EventType::GeneralImproved: lines.push_back({tr("report.skill", nameThen(s, e.general), value(e, 0)), Tone::Science}); break;
      default: break;
    }
  }
  return lines;
}

std::vector<Line> battleList(const Session& s, int viewer) {
  std::vector<Line> lines;
  for (const auto& e : s.events) {
    if (e.isPublicBattle())
      lines.push_back({countryName(s.state, e.country) + " – " + countryName(s.state, e.other), Tone::Plain,
                       viewer == e.country || viewer == e.other});
    else if (e.type == EventType::CountryDestroyed) {
      const auto& fallen = s.state.country(e.other);
      auto text = tr("report.destroyed", countryName(s.state, e.other));
      if (fallen.controller == Controller::Human) text += " " + tr("report.beheaded", fallen.ruler);
      lines.push_back({text, Tone::Bad});
    }
  }
  return lines;
}

std::vector<Battle> ownBattles(const Session& s, int viewer) {
  std::vector<Battle> battles;
  bool open = false;
  for (std::size_t i = 0; i < s.events.size(); ++i) {
    const auto& e = s.events[i];
    if (e.type == EventType::BattleStarted && e.visibleTo(viewer)) {
      battles.push_back({e.country, e.other, i, i + 1});
      open = true;
    } else if (open && (e.type == EventType::BattleRound || e.type == EventType::BattleEnded)) {
      battles.back().last = i + 1;
      open = e.type != EventType::BattleEnded;
    }
  }
  return battles;
}

std::vector<Battle> lastBattles(const Session& s) {
  if (s.current != 0) return ownBattles(s, s.current);
  const auto human = [&](int c) { return s.state.country(c).controller == Controller::Human; };
  if (const int won = winner(s.state); won != 0 && human(won)) return ownBattles(s, won);
  std::map<std::size_t, Battle> battles;  // in their order; one between two humans only once
  for (int c = 1; c <= s.state.countryCount; ++c)
    if (human(c))
      for (const auto& b : ownBattles(s, c)) battles[b.first] = b;
  std::vector<Battle> result;
  for (const auto& [first, b] : battles) result.push_back(b);
  return result;
}

namespace {

struct Overview {
  const Event* start;
  const Event* end = nullptr;
};

Overview overview(const Session& s, const Battle& b) {
  Overview o{&s.events[b.first]};
  for (std::size_t i = b.first; i < b.last; ++i)
    if (s.events[i].type == EventType::BattleEnded) o.end = &s.events[i];
  return o;
}

}  // namespace

std::string battleSummary(const Session& s, const Battle& b) {
  const auto o = overview(s, b);
  const auto& start = *o.start;
  std::string text = countryName(s.state, b.attacker) + " – " + countryName(s.state, b.defender);
  if (o.end == nullptr) return text;
  const auto& end = *o.end;
  const auto result = static_cast<BattleResult>(value(end, 0));
  const int before = value(start, 2) + value(start, 3) + value(start, 4), against = value(start, 5) + value(start, 6) + value(start, 7);
  text = tr("battle.summary", text, result == BattleResult::AttackerWon ? 1 : 0, result == BattleResult::DefenderWon ? 1 : 0, before, value(end, 3),
            against, value(end, 4), value(end, 2));
  if (value(end, 5) > 0) text += "  " + tr("battle.land.short", value(end, 5));
  return text;
}

std::vector<Line> battleReport(const Session& s, const Battle& b) {
  const auto o = overview(s, b);
  const auto& start = *o.start;
  const auto attacker = countryName(s.state, b.attacker), defender = countryName(s.state, b.defender);
  std::vector<Line> lines;
  const auto blank = [&] { lines.push_back({""}); };
  lines.push_back({tr("battle.attack", attacker, defender), Tone::Title, true, true});
  blank();
  if (value(start, 0) != 0) {
    lines.push_back({tr("battle.border")});
    blank();
  }
  lines.push_back({tr("battle.attacking", nameThen(s, start.general)), Tone::Info});
  if (start.enemyGeneral == kNitwit)
    lines.push_back({tr("battle.nobody", nameThen(s, kNitwit)), Tone::Info});
  else
    lines.push_back({tr("battle.defending", nameThen(s, start.enemyGeneral)), Tone::Info});
  if (value(start, 1) != 0) lines.push_back({tr("battle.prepared"), Tone::Bad});
  blank();
  lines.push_back({troops(attacker, value(start, 2), value(start, 3), value(start, 4), value(start, 8))});
  lines.push_back({troops(defender, value(start, 5), value(start, 6), value(start, 7), value(start, 9))});

  for (std::size_t i = b.first; i < b.last; ++i) {
    const auto& e = s.events[i];
    if (e.type != EventType::BattleRound) continue;
    blank();
    lines.push_back({tr("battle.moves", countryName(s.state, e.country)), Tone::Info, true});
    const auto description = tr("battle." + std::to_string(value(e, 1)) + "." + std::to_string(value(e, 0)));
    // The first line of the original texts is the order itself.
    const auto cut = description.find('\n');
    lines.push_back({description.substr(0, cut), Tone::Good});
    if (cut != std::string::npos) lines.push_back({description.substr(cut + 1), Tone::Science});
    lines.push_back({tr("battle.losses", countryName(s.state, e.other), value(e, 7), value(e, 8), value(e, 9), value(e, 4), value(e, 6)), Tone::Bad});
  }
  if (o.end == nullptr) return lines;
  blank();
  switch (static_cast<BattleResult>(value(*o.end, 0))) {
    case BattleResult::AttackerWon:
      lines.push_back({tr("battle.lost", defender), Tone::Bad, true});
      if (value(*o.end, 0) == 0 && value(*o.end, 5) > 0) lines.push_back({tr("battle.land", attacker, value(*o.end, 5)), Tone::Good, true});
      if (value(start, 0) != 0) lines.push_back({tr("battle.advance", attacker), Tone::Info});
      break;
    case BattleResult::DefenderWon: lines.push_back({tr("battle.lost", attacker), Tone::Bad, true}); break;
    case BattleResult::Draw: lines.push_back({tr("battle.draw", attacker, defender), Tone::Info, true}); break;
  }
  return lines;
}

BattleCurves battleCurves(const Session& s, const Battle& b) {
  BattleCurves c;
  const auto& start = s.events[b.first];
  const auto add = [&](int attackers, int defenders, int morale, int enemyMorale) {
    c.attackers.push_back(attackers);
    c.defenders.push_back(defenders);
    c.attackerMorale.push_back(morale);
    c.defenderMorale.push_back(enemyMorale);
  };
  add(value(start, 2) + value(start, 3) + value(start, 4), value(start, 5) + value(start, 6) + value(start, 7), value(start, 8), value(start, 9));
  for (std::size_t i = b.first; i < b.last; ++i) {
    const auto& e = s.events[i];
    if (e.type != EventType::BattleRound) continue;
    const bool own = e.country == b.attacker;
    add(value(e, own ? 3 : 4), value(e, own ? 4 : 3), value(e, own ? 5 : 6), value(e, own ? 6 : 5));
  }
  return c;
}

}  // namespace general
