#pragma once
#include <cmath>
#include <cstdint>

namespace general {

// The original computes in 80-bit x87 registers. Where long double is only 64 bits wide
// (MSVC, ARM) a result may rarely differ by one unit from the original.
using Real = long double;

// Nearest integer, halves to even, like Delphi's Round. Relies on the default rounding mode.
inline int roundEven(Real x) { return static_cast<int>(std::nearbyint(x)); }
inline int trunc(Real x) { return static_cast<int>(x); }

// The generator used by Borland's run-time library.
class Rng {
public:
  explicit Rng(std::uint32_t seed = 1) : seed_(seed) {}
  // 0 <= result < 1
  Real real() { return static_cast<Real>(step()) / 4294967296.0L; }
  // 0 <= result < n; 0 when n <= 0
  int below(int n) {
    const auto s = step();
    return n <= 0 ? 0 : static_cast<int>((static_cast<std::uint64_t>(s) * static_cast<std::uint32_t>(n)) >> 32);
  }
  std::uint32_t seed() const { return seed_; }

private:
  std::uint32_t step() { return seed_ = seed_ * 0x08088405u + 1u; }
  std::uint32_t seed_;
};

}  // namespace general
