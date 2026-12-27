#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <new>
#include <stdexcept>
#include <utility>

#include "trysac/arena_allocator/pool.hpp"

namespace lib = trysac::arena_allocator;

namespace {

struct Counted {
  static int alive;
  int value;
  explicit Counted(int v) : value(v) { ++alive; }
  Counted(const Counted&) = delete;
  Counted& operator=(const Counted&) = delete;
  Counted(Counted&&) = delete;
  Counted& operator=(Counted&&) = delete;
  ~Counted() { --alive; }
};
int Counted::alive = 0;

struct Fragile {
  explicit Fragile(bool fail) {
    if (fail) {
      throw std::runtime_error("construction failed");
    }
  }
};

template <class F>
lib::PoolErrorKind kind_of(F&& action) {
  try {
    std::forward<F>(action)();
  } catch (const lib::PoolError& error) {
    return error.kind();
  }
  throw std::logic_error("PoolError expected");
}

}  // namespace

TEST_CASE("Pool reuses the last freed slot", "[pool]") {
  lib::Pool<int> pool(128);
  CHECK(pool.capacity() == 128);
  int* a = pool.create(1);
  int* b = pool.create(2);
  CHECK(a != b);
  CHECK(pool.size() == 2);
  pool.destroy(a);
  pool.destroy(b);
  CHECK(pool.available() == 128);
  CHECK(pool.create(3) == b);
  CHECK(pool.create(4) == a);
}

TEST_CASE("Pool throws std::bad_alloc when full", "[pool]") {
  lib::Pool<int> pool(2);
  static_cast<void>(pool.create(1));
  static_cast<void>(pool.create(2));
  REQUIRE_THROWS_AS(static_cast<void>(pool.create(3)), std::bad_alloc);
  lib::Pool<int> empty(0, lib::PoolOptions{.checked = true});
  REQUIRE_THROWS_AS(static_cast<void>(empty.create(1)), std::bad_alloc);
  int local = 0;
  CHECK(kind_of([&] { empty.destroy(&local); }) == lib::PoolErrorKind::foreign_pointer);
}

TEST_CASE("a checked Pool detects double free and foreign pointers", "[pool]") {
  lib::Pool<std::uint64_t> pool(4, lib::PoolOptions{.checked = true});
  lib::Pool<std::uint64_t> other(4, lib::PoolOptions{.checked = true});
  std::uint64_t* p = pool.create(1);
  std::uint64_t* q = other.create(2);
  std::uint64_t local = 0;
  auto* inside = std::bit_cast<std::uint64_t*>(std::bit_cast<std::uintptr_t>(p) + 1);
  CHECK(kind_of([&] { pool.destroy(&local); }) == lib::PoolErrorKind::foreign_pointer);
  CHECK(kind_of([&] { pool.destroy(q); }) == lib::PoolErrorKind::foreign_pointer);
  CHECK(kind_of([&] { pool.destroy(inside); }) == lib::PoolErrorKind::foreign_pointer);
  CHECK(kind_of([&] { pool.destroy(nullptr); }) == lib::PoolErrorKind::foreign_pointer);
  pool.destroy(p);
  CHECK(kind_of([&] { pool.destroy(p); }) == lib::PoolErrorKind::double_free);
  CHECK(pool.size() == 0);
}

TEST_CASE("an unchecked Pool still rejects foreign and null pointers", "[pool]") {
  lib::Pool<int> pool(2);
  lib::Pool<int> other(2);
  int* p = pool.create(1);
  int* q = other.create(2);
  int local = 0;
  CHECK(kind_of([&] { pool.destroy(&local); }) == lib::PoolErrorKind::foreign_pointer);
  CHECK(kind_of([&] { pool.destroy(q); }) == lib::PoolErrorKind::foreign_pointer);
  CHECK(kind_of([&] { pool.destroy(nullptr); }) == lib::PoolErrorKind::foreign_pointer);
  CHECK(pool.size() == 1);
  CHECK(*p == 1);
  pool.destroy(p);
  CHECK(pool.size() == 0);
}

TEST_CASE("PoolError carries a stable code", "[pool]") {
  CHECK(lib::PoolError(lib::PoolErrorKind::double_free).code() == "double_free");
  CHECK(lib::PoolError(lib::PoolErrorKind::foreign_pointer).code() == "foreign_pointer");
  CHECK(lib::PoolError(lib::PoolErrorKind::limit_exceeded).code() == "limit_exceeded");
  CHECK(lib::PoolError(lib::PoolErrorKind::already_tracked).code() == "already_tracked");
  CHECK(std::string(lib::PoolError(lib::PoolErrorKind::double_free).what()).find("double_free") != std::string::npos);
}

TEST_CASE("an unchecked Pool destroys and the destructor frees live objects", "[pool]") {
  {
    lib::Pool<Counted> pool(4);
    Counted* a = pool.create(1);
    static_cast<void>(pool.create(2));
    static_cast<void>(pool.create(3));
    CHECK(Counted::alive == 3);
    CHECK(a->value == 1);
    pool.destroy(a);
    CHECK(Counted::alive == 2);
  }
  CHECK(Counted::alive == 0);
}

TEST_CASE("a throwing constructor leaves the Pool unchanged", "[pool]") {
  lib::Pool<Fragile> pool(1);
  REQUIRE_THROWS_AS(static_cast<void>(pool.create(true)), std::runtime_error);
  CHECK(pool.available() == 1);
  CHECK(pool.size() == 0);
  CHECK(pool.create(false) != nullptr);
}

TEST_CASE("a Pool returns over-aligned objects at their alignment", "[pool]") {
  struct alignas(64) OverAligned {
    std::uint64_t value;
  };
  lib::Pool<OverAligned> pool(3, lib::PoolOptions{.checked = true});
  OverAligned* a = pool.create(OverAligned{1});
  OverAligned* b = pool.create(OverAligned{2});
  CHECK(std::bit_cast<std::uintptr_t>(a) % alignof(OverAligned) == 0);
  CHECK(std::bit_cast<std::uintptr_t>(b) % alignof(OverAligned) == 0);
  CHECK(a->value == 1);
  CHECK(b->value == 2);
  pool.destroy(a);
  CHECK(kind_of([&] { pool.destroy(a); }) == lib::PoolErrorKind::double_free);
  CHECK(pool.create(OverAligned{3}) == a);
}
