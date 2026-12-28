#pragma once
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "engine/state.h"

namespace general {

struct ScriptLimits {
  std::size_t memory = 8 * 1024 * 1024;  // bytes, for one country's turn
  long long instructions = 50'000'000;   // Lua instructions, for one country's turn
  double seconds = 10;                   // a second line of defence, against slow single instructions
};

struct ScriptResult {
  int country = 0;
  std::string error;             // empty if the script worked
  std::vector<std::string> log;  // what it printed
  bool ok() const { return error.empty(); }
};

// The scripts of computer players, by name. Starts with the supplied ones. A script in a
// subfolder has the folder in its name, as in "shared/classic".
class ScriptLibrary {
public:
  ScriptLibrary();
  void add(const std::string& name, const std::string& source) { sources_[name] = source; }
  // Adds every *.lua file of a folder and its subfolders. Meant for the operator of a server or a local
  // player, never for scripts sent by other players.
  void addFolder(const std::string& path);
  const std::string* find(const std::string& name) const;
  // The computer players people can choose: the scripts that are not in a subfolder.
  // Subfolders are for what several players share, and for examples.
  std::vector<std::string> players() const;
  bool offers(const std::string& name) const;

private:
  std::map<std::string, std::string> sources_;
};

// Plays one country's turn. If the script fails, everything it did is undone and the
// country passes. The script starts afresh every year; only its `memory` table is kept.
ScriptResult playTurn(GameState& state, int country, const ScriptLibrary& library, const ScriptLimits& limits = {});

// All computer players in turn. Call beginComputerTurns() first.
std::vector<ScriptResult> playComputerTurns(GameState& state, const ScriptLibrary& library, const ScriptLimits& limits = {});

}  // namespace general
