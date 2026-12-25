#pragma once
#include <bit>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// The encoding of messages: little-endian integers of 1, 2 or 4 bytes, depending on the
// largest value allowed, and texts as a 2-byte length and UTF-8. One `transfer` function
// per message describes both directions. Reading checks every value.
namespace general::net {

struct WireError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// Valid UTF-8 without control characters or marks that change the direction of writing.
bool isCleanText(std::string_view text);

constexpr int bytesFor(long long low, long long high) { return low < 0 || high > 0xffff ? 4 : high > 0xff ? 2 : 1; }

class Out {
public:
  static constexpr bool reading = false;
  std::string data;

  void raw(std::uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) data.push_back(static_cast<char>(v >> (8 * i)));
  }
  void text(const std::string& s, std::size_t longest);
  void bytes(const std::string& s, std::size_t longest);
};

class In {
public:
  static constexpr bool reading = true;
  explicit In(std::string_view data) : data_(data) {}

  std::uint32_t raw(int bytes) {
    std::uint32_t v = 0;
    const auto part = take(static_cast<std::size_t>(bytes));
    for (int i = 0; i < bytes; ++i) v |= static_cast<std::uint32_t>(static_cast<unsigned char>(part[static_cast<std::size_t>(i)])) << (8 * i);
    return v;
  }
  void text(std::string& s, std::size_t longest);
  void bytes(std::string& s, std::size_t longest);
  void exactly(std::string& s, std::size_t n) { s = std::string(take(n)); }
  void end() const {
    if (!data_.empty()) throw WireError("unexpected content");
  }

private:
  std::string_view take(std::size_t n) {
    if (n > data_.size()) throw WireError("incomplete message");
    const auto part = data_.substr(0, n);
    data_.remove_prefix(n);
    return part;
  }
  std::string_view data_;
};

template <class A, class T>
void number(A& a, T& v, int low, int high) {
  const int bytes = bytesFor(low, high);
  if constexpr (A::reading) {
    const auto n = static_cast<int>(a.raw(bytes));
    if (n < low || n > high) throw WireError("impossible value");
    v = static_cast<T>(n);
  } else {
    const int n = static_cast<int>(v);
    if (n < low || n > high) throw WireError("impossible value");
    a.raw(static_cast<std::uint32_t>(n), bytes);
  }
}

template <class A, class T>
void flag(A& a, T& v) { number(a, v, 0, 1); }

template <class A, class T>
void word(A& a, T& v) {  // any 32 bits
  if constexpr (A::reading) v = a.raw(4);
  else a.raw(v, 4);
}

template <class A, class F>
void real(A& a, F& v) {
  std::uint32_t bits = 0;
  static_assert(sizeof(float) == sizeof bits);
  if constexpr (A::reading) {
    bits = a.raw(4);
    v = std::bit_cast<float>(bits);
    if (!(v >= 0 && v < 1e9f)) throw WireError("impossible value");
  } else {
    a.raw(std::bit_cast<std::uint32_t>(v), 4);
  }
}

template <class A, class List, class Each>
void list(A& a, List& items, int most, Each each) {
  int n = static_cast<int>(items.size());
  number(a, n, 0, most);
  if constexpr (A::reading) items.resize(static_cast<std::size_t>(n));
  for (auto& item : items) each(item);
}

}  // namespace general::net
