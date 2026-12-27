#include <algorithm>
#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include "trysac/arena_allocator/arena.hpp"
#include "trysac/arena_allocator/pool.hpp"

namespace lib = trysac::arena_allocator;

namespace {

std::uintptr_t address_of(const void* p) { return std::bit_cast<std::uintptr_t>(p); }

using Intervals = std::map<std::uintptr_t, std::size_t>;

bool overlaps(const Intervals& intervals, std::uintptr_t start, std::size_t size) {
  const auto next = intervals.lower_bound(start);
  if (next != intervals.end() && start + size > next->first) {
    return true;
  }
  if (next != intervals.begin()) {
    const auto previous = std::prev(next);
    if (previous->first + previous->second > start) {
      return true;
    }
  }
  return false;
}

struct Cell {
  explicit Cell(std::uint64_t v) : value(v), padding{v, v, v} {}
  std::uint64_t value;
  std::array<std::uint64_t, 3> padding;
};

struct Record {
  unsigned char* pointer;
  std::size_t size;
  unsigned char fill;
};

bool intact(const Record& record) {
  return std::ranges::all_of(std::span(record.pointer, record.size),
                             [&record](unsigned char byte) { return byte == record.fill; });
}

}  // namespace

TEST_CASE("random_operations", "[properties]") {
  SECTION("pool against a model") {
    const std::uint64_t seed = std::random_device{}();
    INFO("seed " << seed);
    std::mt19937_64 rng(seed);
    lib::Pool<Cell> pool(256, lib::PoolOptions{.checked = true});
    Intervals intervals;
    std::map<std::uintptr_t, std::uint64_t> model;
    std::vector<Cell*> handles;
    for (int op = 0; op < 100000; ++op) {
      if (handles.empty() || (handles.size() < 256 && rng() % 2 == 0)) {
        const std::uint64_t value = rng();
        Cell* cell = pool.create(value);
        REQUIRE_FALSE(overlaps(intervals, address_of(cell), sizeof(Cell)));
        intervals[address_of(cell)] = sizeof(Cell);
        model[address_of(cell)] = value;
        handles.push_back(cell);
      } else {
        const auto index = static_cast<std::size_t>(rng() % handles.size());
        Cell* cell = handles.at(index);
        REQUIRE(cell->value == model.at(address_of(cell)));
        REQUIRE(cell->padding.at(2) == cell->value);
        pool.destroy(cell);
        intervals.erase(address_of(cell));
        model.erase(address_of(cell));
        handles.at(index) = handles.back();
        handles.pop_back();
      }
      REQUIRE(pool.size() == handles.size());
    }
  }

  SECTION("arena against a model") {
    const std::uint64_t seed = std::random_device{}();
    INFO("seed " << seed);
    std::mt19937_64 rng(seed);
    lib::Arena arena(1024, lib::ArenaOptions{.max_block = 8192, .max_bytes = std::numeric_limits<std::size_t>::max()});
    Intervals intervals;
    std::vector<Record> records;
    std::vector<std::pair<lib::Arena::Mark, std::size_t>> marks;
    for (int op = 0; op < 100000; ++op) {
      const auto choice = rng() % 100;
      if (choice < 70) {
        const std::size_t size = 1 + static_cast<std::size_t>(rng() % 200);
        const std::size_t alignment = std::size_t{1} << (rng() % 7);
        auto* pointer = static_cast<unsigned char*>(arena.allocate(size, alignment));
        REQUIRE(address_of(pointer) % alignment == 0);
        REQUIRE_FALSE(overlaps(intervals, address_of(pointer), size));
        const auto fill = static_cast<unsigned char>(rng());
        std::memset(pointer, fill, size);
        intervals[address_of(pointer)] = size;
        records.push_back(Record{.pointer = pointer, .size = size, .fill = fill});
      } else if (choice < 80) {
        if (marks.size() < 1000) {
          marks.emplace_back(arena.mark(), records.size());
        }
      } else if (choice < 85 && !marks.empty()) {
        const auto [mark, count] = marks.back();
        marks.pop_back();
        for (std::size_t i = count; i < records.size(); ++i) {
          intervals.erase(address_of(records.at(i).pointer));
        }
        records.resize(count, Record{.pointer = nullptr, .size = 0, .fill = 0});
        arena.rewind(mark);
      }
      if (op % 1000 == 0) {
        for (const Record& record : records) {
          REQUIRE(intact(record));
        }
      }
    }
    for (const Record& record : records) {
      REQUIRE(intact(record));
    }
    arena.reset();
    CHECK(arena.used_bytes() == 0);
  }
}
