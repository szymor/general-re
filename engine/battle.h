#pragma once
#include "engine/events.h"
#include "engine/state.h"

namespace general {

// Price of hiring a general (docs/mechanics.md, section 6).
int generalPrice(int mapWidth, int countries, int age, int skill, int grade, int speed);

// Cells an army may take after winning at the enemy's home.
int cellsCaptured(int speed, int survivors);

// Best order `own` can give against `enemy`, whose last order was `enemyOrder`.
int chooseOrder(const GameState& state, int own, int enemy, int generalSlot, int enemyOrder);

// Empties a slot. The next general hired into it will live to the age drawn here.
void resetGeneral(GameState& state, int slot);

// Updates areas and neighbours, and recalls armies from borders that no longer exist.
void refreshBorders(GameState& state, Events& events);

// Every general acts, the fastest first. Includes all battles.
void runGenerals(GameState& state, Events& events);

}  // namespace general
