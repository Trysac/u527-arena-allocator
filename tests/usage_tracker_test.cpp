#include <catch2/catch_test_macros.hpp>
#include <string>
#include <utility>

#include "trysac/arena_allocator/errors.hpp"
#include "trysac/arena_allocator/usage_tracker.hpp"

namespace lib = trysac::arena_allocator;

namespace {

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

TEST_CASE("UsageTracker reports live_bytes, peak_bytes and allocations by tag", "[tracker]") {
  lib::UsageTracker tracker;
  int a = 0;
  int b = 0;
  int c = 0;
  tracker.on_allocate(&a, 100, "net");
  tracker.on_allocate(&b, 50, "net");
  tracker.on_allocate(&c, 8, "disk");
  CHECK(tracker.usage("net") == lib::TagUsage{150, 150, 2});
  tracker.on_free(&a);
  CHECK(tracker.usage("net") == lib::TagUsage{50, 150, 2});
  CHECK(tracker.usage("disk").live_bytes == 8);
  CHECK(tracker.usage("missing") == lib::TagUsage{});
  CHECK(tracker.report().size() == 2);
  CHECK(tracker.live_count() == 2);
}

TEST_CASE("leaks lists what is still alive with its tag", "[tracker]") {
  lib::UsageTracker tracker;
  int a = 0;
  int b = 0;
  tracker.on_allocate(&a, 4, "first");
  tracker.on_allocate(&b, 8, "second");
  tracker.on_free(&a);
  const auto leaks = tracker.leaks();
  REQUIRE(leaks.size() == 1);
  CHECK(leaks.at(0).address == &b);
  CHECK(leaks.at(0).bytes == 8);
  CHECK(leaks.at(0).tag == "second");
  tracker.on_free(&b);
  CHECK(tracker.leaks().empty());
}

TEST_CASE("UsageTracker rejects unknown, repeated and over-limit input", "[tracker]") {
  lib::UsageTracker tracker(1, 1);
  int a = 0;
  int b = 0;
  CHECK(kind_of([&] { tracker.on_free(&a); }) == lib::PoolErrorKind::foreign_pointer);
  CHECK(kind_of([&] { tracker.on_allocate(&a, 1, std::string(257, 't')); }) == lib::PoolErrorKind::limit_exceeded);
  tracker.on_allocate(&a, 1, "x");
  CHECK(kind_of([&] { tracker.on_allocate(&a, 1, "x"); }) == lib::PoolErrorKind::already_tracked);
  CHECK(kind_of([&] { tracker.on_allocate(&b, 1, "x"); }) == lib::PoolErrorKind::limit_exceeded);
  tracker.on_free(&a);
  CHECK(kind_of([&] { tracker.on_free(&a); }) == lib::PoolErrorKind::foreign_pointer);
  CHECK(kind_of([&] { tracker.on_allocate(&b, 1, "y"); }) == lib::PoolErrorKind::limit_exceeded);
  tracker.on_allocate(&b, 1, "x");
  CHECK(tracker.usage("x").allocations == 2);
}
