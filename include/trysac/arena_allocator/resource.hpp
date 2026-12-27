/// @file
/// @brief std::pmr adapters of the allocators.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

#include "trysac/arena_allocator/arena.hpp"

namespace trysac::arena_allocator {

/// @brief A memory resource that allocates from an Arena; deallocation does nothing (memory returns on rewind).
class ArenaResource final : public std::pmr::memory_resource {
 public:
  /// @brief Wraps `arena`, which must outlive the resource.
  /// @param arena The arena to allocate from.
  explicit ArenaResource(Arena& arena) noexcept : arena_(&arena) {}

 private:
  /// @brief Allocates from the arena; throws std::bad_alloc when it is exhausted.
  void* do_allocate(std::size_t bytes, std::size_t alignment) override;
  /// @brief Does nothing.
  void do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) override;
  /// @brief Equal only to itself.
  [[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override;

  /// @brief The arena.
  Arena* arena_;
};

/// @brief A memory resource of `block_count` blocks of one size, alignment up to alignof(std::max_align_t). Not thread
/// safe.
class PoolResource final : public std::pmr::memory_resource {
 public:
  /// @brief Creates the resource and its memory.
  /// @param block_size Largest request served, positive.
  /// @param block_count Number of blocks, positive.
  /// @throws std::invalid_argument when a value is zero or the total size overflows.
  /// @throws std::bad_alloc when the memory cannot be allocated.
  PoolResource(std::size_t block_size, std::size_t block_count);

  /// @brief Number of free blocks.
  /// @return The count.
  [[nodiscard]] std::size_t available() const noexcept { return free_.size(); }

 private:
  /// @brief Serves one block; throws std::bad_alloc when the request is too big or the pool is empty.
  void* do_allocate(std::size_t bytes, std::size_t alignment) override;
  /// @brief Frees a block; throws PoolError for a double free or a foreign pointer.
  void do_deallocate(void* pointer, std::size_t bytes, std::size_t alignment) override;
  /// @brief Equal only to itself.
  [[nodiscard]] bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override;

  /// @brief Alignment of every block.
  static constexpr std::size_t kAlign = alignof(std::max_align_t);
  /// @brief Largest request.
  std::size_t block_size_;
  /// @brief Distance between blocks.
  std::size_t stride_ = 0;
  /// @brief Number of blocks.
  std::size_t count_;
  /// @brief The memory, with padding for alignment.
  std::vector<std::byte> storage_;
  /// @brief Offset in storage_ of the first aligned block.
  std::size_t base_offset_ = 0;
  /// @brief The blocks as one span over storage_.
  [[nodiscard]] std::span<std::byte> slots() noexcept;
  /// @brief Stack of free block indices.
  std::vector<std::size_t> free_;
  /// @brief 1 for a block in use.
  std::vector<unsigned char> live_;
};

}  // namespace trysac::arena_allocator
