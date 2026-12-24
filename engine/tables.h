#pragma once
#include "engine/state.h"

namespace general {

struct OrderRequirement {
  int skill, generalMorale, soldiersMorale;
};

struct StrikeEffect {
  double damage;
  int ownMoraleGain;
  int enemyMoraleLoss;
};

extern const std::array<OrderRequirement, kBattleOrders + 1> kOrderRequirements;
extern const std::array<std::array<std::array<StrikeEffect, kTroopTypes>, kBattleOrders + 1>, kBattleOrders + 1>
    kStrikeTable;

}  // namespace general
