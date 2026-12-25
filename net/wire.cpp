#include "net/wire.h"

namespace general::net {

bool isCleanText(std::string_view s) {
  for (std::size_t i = 0; i < s.size();) {
    const auto at = [&](std::size_t k) { return static_cast<unsigned char>(s[k]); };
    const unsigned first = at(i);
    const int more = first < 0x80 ? 0 : first >= 0xc2 && first < 0xe0 ? 1 : first >= 0xe0 && first < 0xf0 ? 2 : first >= 0xf0 && first < 0xf5 ? 3 : -1;
    if (more < 0 || i + static_cast<std::size_t>(more) >= s.size()) return false;
    std::uint32_t c = more == 0 ? first : first & (0x3fu >> more);
    for (int k = 1; k <= more; ++k) {
      const unsigned next = at(i + static_cast<std::size_t>(k));
      if ((next & 0xc0) != 0x80) return false;
      c = c << 6 | (next & 0x3f);
    }
    if ((more == 2 && c < 0x800) || (more == 3 && c < 0x10000) || c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) return false;
    if (c < 0x20 || (c >= 0x7f && c < 0xa0)) return false;
    if (c == 0x200e || c == 0x200f || (c >= 0x2028 && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069) || c == 0xfeff) return false;
    i += static_cast<std::size_t>(more) + 1;
  }
  return true;
}

void Out::text(const std::string& s, std::size_t longest) {
  if (!isCleanText(s)) throw WireError("bad text");
  bytes(s, longest);
}

void Out::bytes(const std::string& s, std::size_t longest) {
  if (s.size() > longest) throw WireError("text too long");
  raw(static_cast<std::uint32_t>(s.size()), 2);
  data += s;
}

void In::text(std::string& s, std::size_t longest) {
  bytes(s, longest);
  if (!isCleanText(s)) throw WireError("bad text");
}

void In::bytes(std::string& s, std::size_t longest) {
  const std::size_t n = raw(2);
  if (n > longest) throw WireError("text too long");
  s = std::string(take(n));
}

}  // namespace general::net
