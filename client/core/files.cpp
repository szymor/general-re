#include "client/core/files.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

namespace general {

std::string readFile(const std::string& path) {
  std::ifstream in(utf8Path(path), std::ios::binary);
  return in ? std::string(std::istreambuf_iterator<char>(in), {}) : std::string();
}

bool writeFile(const std::string& path, const std::string& contents) {
  std::ofstream out(utf8Path(path), std::ios::binary | std::ios::trunc);
  out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
  out.close();
  return static_cast<bool>(out);
}

std::vector<std::string> musicFiles(const std::vector<std::string>& folders) {
  std::vector<std::string> files;
  for (const auto& folder : folders) {
    std::error_code error;
    for (std::filesystem::directory_iterator at(utf8Path(folder), error), end; !error && at != end; at.increment(error)) {
      const auto name = at->path().u8string();
      std::string path(name.begin(), name.end()), ending = path.substr(path.size() - std::min<std::size_t>(path.size(), 4));
      std::ranges::transform(ending, ending.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      std::error_code ignored;
      if (ending == ".ogg" && at->is_regular_file(ignored)) files.push_back(std::move(path));
    }
    if (!files.empty()) break;
  }
  std::ranges::sort(files);
  return files;
}

}  // namespace general
