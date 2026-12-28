#pragma once
#include <string>
#include <vector>

#include "client/core/session.h"

namespace general {

enum class Tone { Plain, Good, Info, Science, Money, Bad, Quiet, Title };

struct Line {
  std::string text;
  Tone tone = Tone::Plain;
  bool bold = false;
  bool centred = false;
};

struct Battle {
  int attacker = 0, defender = 0;
  std::size_t first = 0, last = 0;  // its events: [first, last)
};

// "Your achievements this year" for one player.
std::vector<Line> yearReport(const Session& session, int viewer);
// All battles of the year and destroyed countries; the player's own in bold.
std::vector<Line> battleList(const Session& session, int viewer);
// The battles a player took part in, with everything he may know about them.
std::vector<Battle> ownBattles(const Session& session, int viewer);
// The battles to describe at the end of a game: the player's own in a network game, otherwise
// the winner's, or those of all humans if none of them has won.
std::vector<Battle> lastBattles(const Session& session);
std::string battleSummary(const Session& session, const Battle& battle);
std::vector<Line> battleReport(const Session& session, const Battle& battle);

struct BattleCurves {
  std::vector<double> attackers, defenders, attackerMorale, defenderMorale;
};
BattleCurves battleCurves(const Session& session, const Battle& battle);

}  // namespace general
