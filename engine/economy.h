#pragma once
#include "engine/events.h"
#include "engine/state.h"

namespace general {

inline constexpr double kScientistWageExponent = 1.6;
inline constexpr double kSoldierWageExponent = 1.8;

int wages(int people, double exponent);
inline int scientistWages(int people) { return wages(people, kScientistWageExponent); }
inline int soldierWages(int people) { return wages(people, kSoldierWageExponent); }

// Cells that can still be sown this year.
int sowable(const Country& c);
// The population stops growing here.
Real populationLimit(const Country& c);

void harvest(Country& c);
void growPopulation(Country& c);
void advanceSciences(GameState& state, int country, Events& events);
void payWages(Country& c, int country, Events& events);

// All four steps, for every living country.
void runEconomy(GameState& state, Events& events);

}  // namespace general
