#pragma once
#include <map>
#include <string>
#include <vector>

#include "ai/script_host.h"
#include "client/core/orders.h"
#include "engine/events.h"
#include "engine/game.h"

namespace general {

// A game on one computer: one or more humans take turns, then the year is processed.
// In a network game it only holds what the server has told the player.
class Session {
public:
  enum class Step { NextPlayer, NewYear, GameOver };

  Session() = default;
  explicit Session(GameState state);

  GameState state;
  int current = 0;                        // the human whose turn it is, 0 when the game is over
  Events events;                          // of the last year
  std::vector<std::uint8_t> oldOwners;    // the map before the last year; empty in the first
  std::map<int, std::string> oldNames;    // generals' own names before the last year, by slot
  std::vector<std::string> scriptErrors;  // of the last year

  std::function<void(const Command&)> onCommand;  // set in a network game
  Player player() { return {state, current, onCommand}; }

  bool isOver() const { return state.outcome != Outcome::Running; }
  int humansLeft() const;
  // Humans whose countries fell in the last year.
  std::vector<int> fallenHumans() const;

  // Ends the current player's turn. After the last one, the year is processed.
  Step endTurn(const ScriptLibrary& library);
  // Lets a script play the current turn, without ending it. Empty if it worked.
  std::string letComputerPlay(const ScriptLibrary& library, const std::string& script);

  std::string save() const;
  static Session load(const std::string& data);  // throws SaveError
  void saveFile(const std::string& path) const;
  static Session loadFile(const std::string& path);

private:
  int nextHuman(int after) const;
  void beginTurn();
};

}  // namespace general
