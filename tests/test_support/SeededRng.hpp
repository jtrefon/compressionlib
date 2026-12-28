#pragma once

#include <cstddef>
#include <cstdint>

// Deterministic xorshift32 so failures reproduce exactly (no <random> state
// to pin down, no libFuzzer dependency — CI-stable mutation fuzz). Shared by
// the codec fuzz gate (tests/security/FuzzGatesTest.cpp) and the archive
// fuzz gate (tests/security/ArchiveFuzzGateTest.cpp).
namespace test_support {

class SeededRng {
public:
  explicit SeededRng(uint32_t seed) : state_(seed == 0 ? 0x12345678u : seed) {}

  uint32_t next() {
    uint32_t x = state_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state_ = x;
    return x;
  }

  std::size_t below(std::size_t bound) {
    return bound == 0 ? 0 : next() % bound;
  }

  uint8_t byte() { return static_cast<uint8_t>(next()); }

private:
  uint32_t state_;
};

} // namespace test_support
