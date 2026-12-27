#include "trysac/arena_allocator/resource.hpp"

#include <bit>
#include <limits>
#include <memory>
#include <new>
#include <span>
#include <stdexcept>

#include "trysac/arena_allocator/errors.hpp"

namespace trysac::arena_allocator {

void* ArenaResource::do_allocate(std::size_t bytes, std::size_t alignment) {
  return arena_->allocate(bytes, alignment);
}

void ArenaResource::do_deallocate([[maybe_unused]] void* pointer, [[maybe_unused]] std::size_t bytes,
                                  [[maybe_unused]] std::size_t alignment) {}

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
  const std::size_t pool_bytes = stride_ * count_;
  storage_.resize(pool_bytes + kAlign);
  void* first = storage_.data();
  std::size_t space = storage_.size();
  if (std::align(kAlign, pool_bytes, first, space) == nullptr) {
    throw std::bad_alloc();
  }
  base_offset_ = storage_.size() - space;
  live_.assign(count_, 0);
  free_.reserve(count_);
  for (std::size_t i = count_; i > 0; --i) {
    free_.push_back(i - 1);
  }
}

std::span<std::byte> PoolResource::slots() noexcept {
  return std::span(storage_).subspan(base_offset_, stride_ * count_);
}

void* PoolResource::do_allocate(std::size_t bytes, std::size_t alignment) {
  if (bytes > block_size_ || alignment > kAlign || free_.empty()) {
    throw std::bad_alloc();
  }
  const std::size_t index = free_.back();
  free_.pop_back();
  live_.at(index) = 1;
  return slots().subspan(index * stride_).data();
}

void PoolResource::do_deallocate(void* pointer, [[maybe_unused]] std::size_t bytes,
                                 [[maybe_unused]] std::size_t alignment) {
  const auto base = std::bit_cast<std::uintptr_t>(slots().data());
  const auto address = std::bit_cast<std::uintptr_t>(pointer);
  if (address < base || address - base >= stride_ * count_ || (address - base) % stride_ != 0) {
    throw PoolError(PoolErrorKind::foreign_pointer);
  }
  const auto index = static_cast<std::size_t>((address - base) / stride_);
  if (live_.at(index) == 0) {
    throw PoolError(PoolErrorKind::double_free);
  }
  live_.at(index) = 0;
  free_.push_back(index);
}

bool PoolResource::do_is_equal(const std::pmr::memory_resource& other) const noexcept { return this == &other; }

}  // namespace trysac::arena_allocator
