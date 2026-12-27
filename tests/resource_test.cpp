#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory_resource>
#include <new>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "trysac/arena_allocator/arena.hpp"
#include "trysac/arena_allocator/errors.hpp"
#include "trysac/arena_allocator/resource.hpp"

namespace lib = trysac::arena_allocator;

TEST_CASE("ArenaResource works with std::pmr::vector and std::pmr::string", "[resource]") {
  lib::Arena arena(256);
  lib::ArenaResource resource(arena);
  const std::pmr::memory_resource& base = resource;
  CHECK(base.is_equal(resource));
  {
    std::pmr::vector<int> values(&resource);
    for (int i = 0; i < 1000; ++i) {
      values.push_back(i);
    }
    CHECK(values.at(999) == 999);
    std::pmr::string text(&resource);
    text.assign(200, 'x');
    CHECK(text.size() == 200);
    std::pmr::vector<std::pmr::string> words(&resource);
    words.emplace_back("a rather long string that does not fit in the small buffer");
    CHECK(words.at(0).size() > 30);
  }
  CHECK(arena.used_bytes() > 0);
  arena.reset();
  CHECK(arena.used_bytes() == 0);
}

TEST_CASE("ArenaResource reports exhaustion as std::bad_alloc", "[resource]") {
  lib::Arena arena(64, lib::ArenaOptions{.max_block = 64, .max_bytes = 64});
  lib::ArenaResource resource(arena);
  std::pmr::vector<int> values(&resource);
  REQUIRE_THROWS_AS(values.resize(1000), std::bad_alloc);
  const lib::ArenaResource other(arena);
  CHECK_FALSE(static_cast<const std::pmr::memory_resource&>(resource).is_equal(other));
}

TEST_CASE("PoolResource works with std::pmr::vector and std::pmr::string", "[resource]") {
  lib::PoolResource resource(64, 4);
  CHECK(resource.available() == 4);
  {
    std::pmr::vector<int> values(&resource);
    values.reserve(8);
    for (int i = 0; i < 8; ++i) {
      values.push_back(i);
    }
    CHECK(values.at(7) == 7);
    std::pmr::string text(&resource);
    text.assign(40, 'y');
    CHECK(text.size() == 40);
    CHECK(resource.available() == 2);
  }
  CHECK(resource.available() == 4);
}

TEST_CASE("PoolResource validates requests and frees", "[resource]") {
  lib::PoolResource resource(16, 2);
  std::pmr::memory_resource& base = resource;
  REQUIRE_THROWS_AS(static_cast<void>(base.allocate(17, 8)), std::bad_alloc);
  REQUIRE_THROWS_AS(static_cast<void>(base.allocate(8, 1024)), std::bad_alloc);
  void* a = base.allocate(8, 8);
  void* b = base.allocate(16, 16);
  CHECK(std::bit_cast<std::uintptr_t>(b) % 16 == 0);
  REQUIRE_THROWS_AS(static_cast<void>(base.allocate(8, 8)), std::bad_alloc);
  base.deallocate(a, 8, 8);
  CHECK(base.allocate(8, 8) == a);
  base.deallocate(a, 8, 8);
  try {
    base.deallocate(a, 8, 8);
    FAIL("expected PoolError");
  } catch (const lib::PoolError& error) {
    CHECK(error.kind() == lib::PoolErrorKind::double_free);
  }
  int local = 0;
  try {
    base.deallocate(&local, 4, 4);
    FAIL("expected PoolError");
  } catch (const lib::PoolError& error) {
    CHECK(error.kind() == lib::PoolErrorKind::foreign_pointer);
  }
  try {
    base.deallocate(std::span(static_cast<std::byte*>(b), 16).subspan(1).data(), 4, 1);
    FAIL("expected PoolError");
  } catch (const lib::PoolError& error) {
    CHECK(error.kind() == lib::PoolErrorKind::foreign_pointer);
  }
  const lib::PoolResource second(16, 2);
  CHECK_FALSE(base.is_equal(second));
  CHECK(base.is_equal(resource));
}

TEST_CASE("PoolResource validates its constructor", "[resource]") {
  constexpr std::size_t kMax = std::numeric_limits<std::size_t>::max();
  REQUIRE_THROWS_AS(lib::PoolResource(0, 1), std::invalid_argument);
  REQUIRE_THROWS_AS(lib::PoolResource(1, 0), std::invalid_argument);
  REQUIRE_THROWS_AS(lib::PoolResource(kMax, 1), std::invalid_argument);
  REQUIRE_THROWS_AS(lib::PoolResource(std::size_t{1048576}, kMax), std::invalid_argument);
}
