#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace general {

// All paths are UTF-8 inside the program, also on Windows.
inline std::filesystem::path utf8Path(const std::string& path) {
  return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

// Whole file, or an empty text if it cannot be read.
std::string readFile(const std::string& path);
bool writeFile(const std::string& path, const std::string& contents);

// The OGG files, in the order of their names, of the first of these folders that has any.
std::vector<std::string> musicFiles(const std::vector<std::string>& folders);

}  // namespace general
