#include "trysac/arena_allocator/resource.hpp"

#include <limits>
#include <new>
#include <stdexcept>

#include "trysac/arena_allocator/errors.hpp"

// NOLINTBEGIN
namespace trysac::arena_allocator {

void* ArenaResource::do_allocate(std::size_t bytes, std::size_t alignment) {
  return arena_->allocate(bytes, alignment);
}

void ArenaResource::do_deallocate(void*, std::size_t, std::size_t) {}

bool ArenaResource::do_is_equal(const std::pmr::memory_resource& other) const noexcept { return this == &other; }

PoolResource::PoolResource(std::size_t block_size, std::size_t block_count)
    : block_size_(block_size), count_(block_count) {
  constexpr std::size_t kMax = std::numeric_limits<std::size_t>::max();
  if (block_size == 0 || block_count == 0) {
    throw std::invalid_argument("block size and count must be positive");
  }
  if (block_size > kMax - (kAlign - 1)) {
    throw std::invalid_argument("block size too large");
  }
  stride_ = (block_size + kAlign - 1) / kAlign * kAlign;
  if (block_count > (kMax - kAlign) / stride_) {
    throw std::invalid_argument("pool too large");
  }
  storage_ = std::make_unique_for_overwrite<std::byte[]>(stride_ * count_ + kAlign);
  const auto address = reinterpret_cast<std::uintptr_t>(storage_.get());
  base_ = storage_.get() + ((kAlign - address % kAlign) % kAlign);
  live_.assign(count_, 0);
  free_.reserve(count_);
  for (std::size_t i = count_; i > 0; --i) {
    free_.push_back(i - 1);
  }
}

void* PoolResource::do_allocate(std::size_t bytes, std::size_t alignment) {
  if (bytes > block_size_ || alignment > kAlign || free_.empty()) {
    throw std::bad_alloc();
  }
  const std::size_t index = free_.back();
  free_.pop_back();
  live_[index] = 1;
  return base_ + index * stride_;
}

void PoolResource::do_deallocate(void* pointer, std::size_t, std::size_t) {
  const auto base = reinterpret_cast<std::uintptr_t>(base_);
  const auto address = reinterpret_cast<std::uintptr_t>(pointer);
  if (address < base || address - base >= stride_ * count_ || (address - base) % stride_ != 0) {
    throw PoolError(PoolErrorKind::foreign_pointer);
  }
  const std::size_t index = static_cast<std::size_t>((address - base) / stride_);
  if (live_[index] == 0) {
    throw PoolError(PoolErrorKind::double_free);
  }
  live_[index] = 0;
  free_.push_back(index);
}

bool PoolResource::do_is_equal(const std::pmr::memory_resource& other) const noexcept { return this == &other; }

}  // namespace trysac::arena_allocator
// NOLINTEND
