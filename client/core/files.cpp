#include "client/core/files.h"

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

}  // namespace general
