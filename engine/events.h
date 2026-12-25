#pragma once
#include <vector>

namespace general {

// What happened during a year. Events carry numbers only; clients turn them into text.
// `country` is the main actor and `other` the opponent, 0 when there is none.
enum class EventType {
  GeneralDied,       // general
  ArmyRecalled,      // country's general left a border that no longer exists: general, other
  BattleStarted,     // values: border, prepared, attacking troops x3, defending troops x3, morale of attacker, of
                     // defender; general, enemyGeneral
  BattleRound,       // country gives an order: values: order, enemy's last order, killed, own soldiers, enemy soldiers,
                     // own morale, enemy morale, killed by type x3
  BattleEnded,       // values: result (BattleResult), border, rounds, attackers left, defenders left, land taken
  CountryDestroyed,  // country destroyed other
  ScienceAdvanced,   // values: science, new level
  WagesShort,        // values: 0 scientists / 1 soldiers, wages due, paid, died, left their posts
  GameEnded,         // values: Outcome; country is the winner or 0
  GrainHarvested,    // values: grain, worth
  PopulationGrew,    // values: people, 1 if the limit is reached
  GrainSold,         // to pay wages. values: 0 scientists / 1 soldiers, worth
  WagesPaid,         // values: 0 scientists / 1 soldiers, amount
  GeneralImproved,   // general gained skill in battle. values: skill
};

enum class BattleResult { AttackerWon, DefenderWon, Draw };

struct Event {
  EventType type;
  int country = 0;
  int other = 0;
  int general = 0;
  int enemyGeneral = 0;
  std::vector<int> values;

  // Whether a player may be told about this event. That a battle took place, and between
  // whom, is no secret, but nothing else about it: see isPublicBattle().
  bool visibleTo(int viewer) const {
    return type == EventType::CountryDestroyed || type == EventType::GameEnded || viewer == country ||
           (viewer == other && type != EventType::ArmyRecalled);
  }
  // Everyone may know `country` and `other` of these events.
  bool isPublicBattle() const { return type == EventType::BattleStarted; }
};

using Events = std::vector<Event>;

}  // namespace general
