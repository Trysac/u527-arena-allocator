#include "trysac/arena_allocator/arena.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

// NOLINTBEGIN
namespace trysac::arena_allocator {

namespace {

bool is_power_of_two(std::size_t value) noexcept { return value != 0 && (value & (value - 1)) == 0; }

}  // namespace

Arena::Block Arena::make_block(std::size_t size) {
  return Block{std::make_unique_for_overwrite<std::byte[]>(size), size, 0};
}

void* Arena::carve(Block& block, std::size_t bytes, std::size_t alignment) noexcept {
  const auto base = reinterpret_cast<std::uintptr_t>(block.data.get());
  const std::uintptr_t mask = alignment - 1;
  const std::uintptr_t cursor = base + block.used;
  if (cursor > std::numeric_limits<std::uintptr_t>::max() - mask) {
    return nullptr;
  }
  const std::uintptr_t aligned = (cursor + mask) & ~mask;
  const std::size_t offset = static_cast<std::size_t>(aligned - base);
  if (offset > block.size || bytes > block.size - offset) {
    return nullptr;
  }
  block.used = offset + bytes;
  return block.data.get() + offset;
}

Arena::Arena(std::size_t initial_block, ArenaOptions options) : options_(options) {
  if (initial_block == 0 || options.max_block == 0 || initial_block > options.max_bytes) {
    throw std::invalid_argument("invalid arena sizes");
  }
  blocks_.push_back(make_block(initial_block));
  reserved_ = initial_block;
}

Arena::~Arena() {
  try {
    reset();
  } catch (...) {
  }
}

void* Arena::allocate(std::size_t bytes, std::size_t alignment) {
  if (!is_power_of_two(alignment)) {
    throw std::invalid_argument("alignment must be a power of two");
  }
  for (std::size_t i = current_; i < blocks_.size(); ++i) {
    if (void* p = carve(blocks_[i], bytes, alignment)) {
      current_ = i;
      return p;
    }
  }
  constexpr std::size_t kMax = std::numeric_limits<std::size_t>::max();
  if (bytes > kMax - (alignment - 1)) {
    throw std::bad_alloc();
  }
  const std::size_t need = bytes + alignment - 1;
  const std::size_t remaining = options_.max_bytes - reserved_;
  if (need > remaining) {
    throw std::bad_alloc();
  }
  const std::size_t last = blocks_.back().size;
  const std::size_t doubled = last > options_.max_block / 2 ? options_.max_block : last * 2;
  std::size_t size = std::max(doubled, need);
  if (size > remaining) {
    size = need;
  }
  Block block = make_block(size);
  void* p = carve(block, bytes, alignment);
  if (p == nullptr) {
    throw std::bad_alloc();
  }
  blocks_.push_back(std::move(block));
  reserved_ += size;
  current_ = blocks_.size() - 1;
  return p;
}

Arena::Mark Arena::mark() const noexcept { return Mark{current_, blocks_[current_].used, finalizers_.size()}; }

void Arena::rewind(const Mark& mark) {
  if (mark.block >= blocks_.size() || mark.offset > blocks_[mark.block].size) {
    throw std::invalid_argument("invalid arena mark");
  }
  while (finalizers_.size() > mark.finalizers) {
    const Finalizer finalizer = finalizers_.back();
    finalizers_.pop_back();
    finalizer.destroy(finalizer.object);
  }
  for (std::size_t i = mark.block + 1; i < blocks_.size(); ++i) {
    blocks_[i].used = 0;
  }
  blocks_[mark.block].used = mark.offset;
  current_ = mark.block;
}

void Arena::reset() { rewind(Mark{0, 0, 0}); }

std::size_t Arena::used_bytes() const noexcept {
  std::size_t total = 0;
  for (const Block& block : blocks_) {
    total += block.used;
  }
  return total;
}

std::size_t Arena::reserved_bytes() const noexcept { return reserved_; }

std::size_t Arena::block_count() const noexcept { return blocks_.size(); }

}  // namespace trysac::arena_allocator
// NOLINTEND
