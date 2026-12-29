#include "net/view.h"

#include "engine/map.h"

namespace general::net {

bool World::sees(int viewer, int country) const {
  return state.country(viewer).alive && (viewer == country || (state.country(country).alive && state.relation(viewer, country).neighbour));
}

void World::rememberYear() {
  oldOwners = state.map.owner;
  oldNames.clear();
  for (int slot = 1; slot <= kMaxGenerals; ++slot)
    if (!state.general(slot).name.empty()) oldNames[slot] = state.general(slot).name;
  oldSight = {};
  for (int v = 1; v <= state.countryCount; ++v)
    for (int c = 1; c <= state.countryCount; ++c)
      if (sees(v, c)) oldSight[static_cast<std::size_t>(v)] |= 1u << c;
}

// Copies what is allowed instead of removing what is not, so that anything new in the
// engine stays secret until it is added here.
View makeView(const World& world, int me, bool showPlayers) {
  const auto& s = world.state;
  View view;
  view.viewer = me;
  auto& v = view.state;
  v.rules.dieAfterMove = s.rules.dieAfterMove;
  v.rules.populationToWinner = s.rules.populationToWinner;
  v.year = s.year;
  v.countryCount = s.countryCount;
  v.scienceUnit = s.scienceUnit;
  v.startedWithHumans = true;
  v.outcome = s.outcome;
  v.map.width = s.map.width;
  v.map.round = s.map.round;
  v.map.owner = s.map.owner;
  for (auto& owner : v.map.owner)
    if (!world.sees(me, owner)) owner = 0;
  rebuildCells(v.map, s.countryCount);
  for (int c = 1; c <= s.countryCount; ++c) {
    const auto& from = s.country(c);
    auto& to = v.country(c);
    to.name = from.name;
    if (showPlayers || c == me || !from.alive) {
      to.ruler = from.ruler;
      to.controller = from.controller;
    }
    to.alive = from.alive;
    to.destroyed = from.destroyed;
    if (c == me || !world.sees(me, c)) continue;
    to.area = from.area;
    to.peasants = from.population();
    v.relation(me, c).neighbour = true;
    v.relation(c, me).attitude = s.relation(c, me).attitude;
  }
  const auto& from = s.country(me);
  auto& own = v.country(me);
  own.area = from.area;
  own.landGained = from.landGained;
  own.timesAttacked = from.timesAttacked;
  own.money = from.money;
  own.grain = from.grain;
  own.sown = from.sown;
  own.peasants = from.peasants;
  own.scientists = from.scientists;
  own.soldiers = from.soldiers;
  own.idleScientists = from.idleScientists;
  own.unassignedSoldiers = from.unassignedSoldiers;
  own.sciences = from.sciences;
  for (int j = 1; j <= s.countryCount; ++j) {
    v.relation(me, j).troops = s.relation(me, j).troops;
    v.relation(me, j).general = s.relation(me, j).general;
  }
  for (int i = 0; i < kGeneralsPerCountry; ++i) {
    const int slot = generalSlot(me, i);
    if (s.general(slot).owner != me) continue;
    v.general(slot) = s.general(slot);
    v.general(slot).deathAge = 0;
  }

  const auto name = [&](int slot) {
    if (const auto it = world.oldNames.find(slot); it != world.oldNames.end()) view.oldNames[slot] = it->second;
  };
  for (const auto& e : world.events) {
    if (e.visibleTo(me)) {
      view.events.push_back(e);
      name(e.general);
      name(e.enemyGeneral);
    } else if (e.isPublicBattle()) {
      view.events.push_back({e.type, e.country, e.other, 0, 0, {}});
    }
  }
  view.oldOwners = world.oldOwners;
  for (auto& owner : view.oldOwners)
    if ((world.oldSight[static_cast<std::size_t>(me)] >> owner & 1u) == 0) owner = 0;
  return view;
}

}  // namespace general::net
