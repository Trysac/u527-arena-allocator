#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

#include "trysac/arena_allocator/arena.hpp"

namespace lib = trysac::arena_allocator;
// NOLINTBEGIN

namespace {

/// Compares the arena with the heap on small objects and prints the numbers; returns whether the sums agree.
/// It measures time but nothing asserts a time.
bool compare_timings(std::size_t rounds, std::size_t per_round) {
  using clock = std::chrono::steady_clock;
  lib::Arena arena(std::size_t{1} << 16);
  std::uint64_t arena_sum = 0;
  std::uint64_t heap_sum = 0;
  const auto arena_start = clock::now();
  for (std::size_t r = 0; r < rounds; ++r) {
    lib::ArenaScope scope(arena);
    for (std::size_t i = 0; i < per_round; ++i) {
      arena_sum += *arena.make<std::uint64_t>(i);
    }
  }
  const auto arena_end = clock::now();
  for (std::size_t r = 0; r < rounds; ++r) {
    std::vector<std::unique_ptr<std::uint64_t>> held;
    held.reserve(per_round);
    for (std::size_t i = 0; i < per_round; ++i) {
      held.push_back(std::make_unique<std::uint64_t>(i));
    }
    for (const auto& item : held) {
      heap_sum += *item;
    }
  }
  const auto heap_end = clock::now();
  const auto arena_ms = std::chrono::duration<double, std::milli>(arena_end - arena_start).count();
  const auto heap_ms = std::chrono::duration<double, std::milli>(heap_end - arena_end).count();
  std::cout << "arena: " << arena_ms << " ms, heap: " << heap_ms << " ms (" << rounds << " x " << per_round << ")\n";
  return arena_sum == heap_sum;
}

}  // namespace

TEST_CASE("the timing comparison runs and both sides compute the same sum", "[benchmark]") {
  CHECK(compare_timings(3, 100));
}

TEST_CASE("timing comparison at full size (manual)", "[.][benchmark]") { CHECK(compare_timings(200, 10000)); }
// NOLINTEND
