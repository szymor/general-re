#pragma once
#include <filesystem>
#include <string>

namespace general {

// All paths are UTF-8 inside the program, also on Windows.
inline std::filesystem::path utf8Path(const std::string& path) {
  return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

// Whole file, or an empty text if it cannot be read.
std::string readFile(const std::string& path);
bool writeFile(const std::string& path, const std::string& contents);

}  // namespace general
