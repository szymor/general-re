#pragma once
#include <iosfwd>
#include <stdexcept>
#include <string>

#include "engine/state.h"

namespace general {

inline constexpr std::uint32_t kSaveVersion = 2;

struct SaveError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// Saved games are binary, little-endian and the same on all platforms: "GNRL", version,
// size, contents, CRC-32. Loading checks everything and throws SaveError instead of
// returning a damaged game, so files and network data from strangers are safe to load.
std::uint32_t crc32(const char* data, std::size_t size);
std::string saveGame(const GameState& state);
GameState loadGame(const std::string& data);

void saveGameFile(const GameState& state, const std::string& path);
GameState loadGameFile(const std::string& path);

}  // namespace general
