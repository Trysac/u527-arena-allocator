#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

#include "trysac/arena_allocator/arena.hpp"

namespace lib = trysac::arena_allocator;

namespace {

std::uintptr_t address_of(const void* p) { return std::bit_cast<std::uintptr_t>(p); }

struct Recorder {
  Recorder(std::vector<int>* log, int id) : log_(log), id_(id) {}
  Recorder(const Recorder&) = delete;
  Recorder& operator=(const Recorder&) = delete;
  Recorder(Recorder&&) = delete;
  Recorder& operator=(Recorder&&) = delete;
  ~Recorder() {
    try {
      log_->push_back(id_);
    } catch (...) {
      // Destructors are noexcept and cannot report: a failed log append ends the test binary.
      std::terminate();
    }
  }
  std::vector<int>* log_;
  int id_;
};

struct Thrower {
  std::string text;
  Thrower() { throw std::runtime_error("construction failed"); }
};

}  // namespace

TEST_CASE("allocate returns aligned addresses for every power of two up to 4096", "[arena]") {
  lib::Arena arena(4096);
  for (std::size_t alignment = 1; alignment <= 4096; alignment *= 2) {
    for (int round = 0; round < 3; ++round) {
      const void* const p = arena.allocate(3, alignment);
      REQUIRE(address_of(p) % alignment == 0);
    }
  }
}

TEST_CASE("allocate rejects a bad alignment and allows zero bytes", "[arena]") {
  lib::Arena arena(64);
  REQUIRE_THROWS_AS(static_cast<void>(arena.allocate(1, 0)), std::invalid_argument);
  REQUIRE_THROWS_AS(static_cast<void>(arena.allocate(1, 3)), std::invalid_argument);
  REQUIRE(arena.allocate(0, 8) != nullptr);
  REQUIRE(arena.allocate(8) != nullptr);
}

TEST_CASE("constructor validates sizes", "[arena]") {
  REQUIRE_THROWS_AS(lib::Arena(0), std::invalid_argument);
  REQUIRE_THROWS_AS(lib::Arena(64, lib::ArenaOptions{.max_block = 0, .max_bytes = 1024}), std::invalid_argument);
  REQUIRE_THROWS_AS(lib::Arena(64, lib::ArenaOptions{.max_block = 64, .max_bytes = 32}), std::invalid_argument);
}

TEST_CASE("a scope rewinds when an exception leaves the block", "[arena]") {
  lib::Arena arena(4096);
  static_cast<void>(arena.allocate(10, 8));
  const std::size_t before = arena.used_bytes();
  try {
    const lib::ArenaScope scope(arena);
    static_cast<void>(arena.allocate(100, 8));
    REQUIRE(arena.used_bytes() > before);
    throw std::runtime_error("boom");
  } catch (const std::runtime_error& error) {
    CHECK(std::string(error.what()) == "boom");
  }
  CHECK(arena.used_bytes() == before);
}

TEST_CASE("nested scopes rewind to their own marks and destroy objects", "[arena]") {
  lib::Arena arena(256);
  std::vector<int> log;
  {
    const lib::ArenaScope outer(arena);
    static_cast<void>(arena.make<Recorder>(&log, 1));
    const std::size_t mid = arena.used_bytes();
    {
      const lib::ArenaScope inner(arena);
      static_cast<void>(arena.make<Recorder>(&log, 2));
    }
    CHECK(log == std::vector<int>{2});
    CHECK(arena.used_bytes() == mid);
  }
  CHECK(log == std::vector<int>{2, 1});
}

TEST_CASE("reset destroys in reverse order", "[arena]") {
  lib::Arena arena(1024);
  std::vector<int> log;
  static_cast<void>(arena.make<Recorder>(&log, 1));
  static_cast<void>(arena.make<Recorder>(&log, 2));
  static_cast<void>(arena.make<Recorder>(&log, 3));
  const int* const number = arena.make<int>(42);
  CHECK(*number == 42);
  CHECK(log.empty());
  arena.reset();
  CHECK(log == std::vector<int>{3, 2, 1});
  CHECK(arena.used_bytes() == 0);
}

TEST_CASE("the destructor of the arena destroys pending objects", "[arena]") {
  std::vector<int> log;
  {
    lib::Arena arena(1024);
    static_cast<void>(arena.make<Recorder>(&log, 7));
    for (int i = 0; i < 20; ++i) {
      static_cast<void>(arena.make<Recorder>(&log, i));
    }
  }
  CHECK(log.size() == 21);
  CHECK(log.front() == 19);
  CHECK(log.back() == 7);
}

TEST_CASE("make restores the state when the constructor throws", "[arena]") {
  lib::Arena arena(256);
  const std::size_t before = arena.used_bytes();
  REQUIRE_THROWS_AS(static_cast<void>(arena.make<Thrower>()), std::runtime_error);
  CHECK(arena.used_bytes() == before);
}

TEST_CASE("a full arena grows 2x up to max_block", "[arena]") {
  lib::Arena arena(64, lib::ArenaOptions{.max_block = 256, .max_bytes = std::numeric_limits<std::size_t>::max()});
  CHECK(arena.reserved_bytes() == 64);
  static_cast<void>(arena.allocate(64, 1));
  CHECK(arena.block_count() == 1);
  static_cast<void>(arena.allocate(128, 1));
  CHECK(arena.reserved_bytes() == 192);
  static_cast<void>(arena.allocate(256, 1));
  CHECK(arena.reserved_bytes() == 448);
  static_cast<void>(arena.allocate(1, 1));
  CHECK(arena.reserved_bytes() == 704);
  CHECK(arena.block_count() == 4);
}

TEST_CASE("max_bytes throws std::bad_alloc without changing the state", "[arena]") {
  lib::Arena arena(64, lib::ArenaOptions{.max_block = 64, .max_bytes = 128});
  static_cast<void>(arena.allocate(64, 1));
  static_cast<void>(arena.allocate(64, 1));
  const std::size_t used = arena.used_bytes();
  const std::size_t reserved = arena.reserved_bytes();
  const std::size_t blocks = arena.block_count();
  REQUIRE_THROWS_AS(static_cast<void>(arena.allocate(1, 1)), std::bad_alloc);
  REQUIRE_THROWS_AS(static_cast<void>(arena.allocate(1, (std::numeric_limits<std::size_t>::max() / 2) + 1)),
                    std::bad_alloc);
  CHECK(arena.used_bytes() == used);
  CHECK(arena.reserved_bytes() == reserved);
  CHECK(arena.block_count() == blocks);
}

TEST_CASE("growth falls back to the exact size when doubling would pass max_bytes", "[arena]") {
  lib::Arena arena(64, lib::ArenaOptions{.max_block = 1024, .max_bytes = 100});
  static_cast<void>(arena.allocate(64, 1));
  static_cast<void>(arena.allocate(36, 1));
  CHECK(arena.reserved_bytes() == 100);
}

TEST_CASE("allocate(SIZE_MAX, 8) throws std::bad_alloc and never wraps around", "[arena]") {
  lib::Arena arena(64);
  const std::size_t used = arena.used_bytes();
  REQUIRE_THROWS_AS(static_cast<void>(arena.allocate(SIZE_MAX, 8)), std::bad_alloc);
  REQUIRE_THROWS_AS(static_cast<void>(arena.allocate(SIZE_MAX - 6, 8)), std::bad_alloc);
  CHECK(arena.used_bytes() == used);
  CHECK(arena.block_count() == 1);
}

TEST_CASE("rewind reuses the blocks and rejects foreign marks", "[arena]") {
  lib::Arena arena(64);
  const auto start = arena.mark();
  static_cast<void>(arena.allocate(200, 1));
  const std::size_t blocks = arena.block_count();
  arena.rewind(start);
  CHECK(arena.used_bytes() == 0);
  static_cast<void>(arena.allocate(200, 1));
  CHECK(arena.block_count() == blocks);
  REQUIRE_THROWS_AS(arena.rewind(lib::Arena::Mark{99, 0, 0}), std::invalid_argument);
  REQUIRE_THROWS_AS(arena.rewind(lib::Arena::Mark{0, 65, 0}), std::invalid_argument);
}
