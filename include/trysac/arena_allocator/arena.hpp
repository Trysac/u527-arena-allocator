/// @file
/// @brief The growing arena allocator and its scope guard.
#pragma once

#include <cstddef>
#include <exception>
#include <limits>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

namespace trysac::arena_allocator {

/// @brief Growth limits of an Arena.
struct ArenaOptions {
  /// @brief Largest block the 2x growth produces; a bigger request gets a block of exactly the needed size.
  std::size_t max_block = std::size_t{1} << std::size_t{20};
  /// @brief Cap on the total bytes of all blocks; reaching it makes allocate throw std::bad_alloc.
  std::size_t max_bytes = std::numeric_limits<std::size_t>::max();
};

/// @brief A bump allocator over a list of blocks. Not thread safe: lock outside when sharing.
class Arena {
 public:
  /// @brief A position of the arena that rewind() can return to.
  struct Mark {
    /// @brief Index of the current block.
    std::size_t block;
    /// @brief Bytes used in that block.
    std::size_t offset;
    /// @brief Number of registered destructors.
    std::size_t finalizers;
  };

  /// @brief Creates an arena with a first block of `initial_block` bytes.
  /// @param initial_block Size of the first block, positive.
  /// @param options Growth limits.
  /// @throws std::invalid_argument when a size is zero or the first block exceeds `max_bytes`.
  /// @throws std::bad_alloc when the first block cannot be allocated.
  explicit Arena(std::size_t initial_block, ArenaOptions options = {});

  /// @brief Runs the pending destructors in reverse order and frees the blocks.
  ~Arena();

  Arena(const Arena&) = delete;
  Arena& operator=(const Arena&) = delete;
  Arena(Arena&&) = delete;
  Arena& operator=(Arena&&) = delete;

  /// @brief Returns `bytes` bytes whose address is a multiple of `alignment`.
  /// @param bytes Size of the request; zero is allowed.
  /// @param alignment A power of two.
  /// @return The address, valid until the arena rewinds past it.
  /// @throws std::invalid_argument when `alignment` is not a power of two.
  /// @throws std::bad_alloc when the request cannot be met within `max_bytes` or would overflow; the state is
  /// unchanged.
  [[nodiscard]] void* allocate(std::size_t bytes, std::size_t alignment = alignof(std::max_align_t));

  /// @brief Constructs a `T` in the arena; a non-trivial destructor runs on rewind/reset in reverse order.
  /// @param args Constructor arguments.
  /// @return The new object.
  /// @throws std::bad_alloc when memory is not available; whatever the constructor throws (the state is restored).
  template <class T, class... Args>
  [[nodiscard]] T* make(Args&&... args) {
    static_assert(!std::is_array_v<T> && !std::is_const_v<T>, "T must be a non-const object type");
    constexpr bool needs_destroy = !std::is_trivially_destructible_v<T>;
    if constexpr (needs_destroy) {
      if (finalizers_.size() == finalizers_.capacity()) {
        finalizers_.reserve(finalizers_.capacity() < 8 ? 8 : finalizers_.capacity() * 2);
      }
    }
    const Mark before = mark();
    void* memory = allocate(sizeof(T), alignof(T));
    T* object = nullptr;
    try {
      object = std::construct_at(static_cast<T*>(memory), std::forward<Args>(args)...);
    } catch (...) {
      rewind(before);
      throw;
    }
    if constexpr (needs_destroy) {
      finalizers_.push_back(Finalizer{object, [](void* p) { std::destroy_at(static_cast<T*>(p)); }});
    }
    return object;
  }

  /// @brief The current position.
  /// @return A mark for rewind().
  [[nodiscard]] Mark mark() const noexcept;

  /// @brief Returns to `mark`, destroying the objects made after it in reverse order. Blocks are kept for reuse.
  /// @param mark A mark of this arena.
  /// @throws std::invalid_argument when the mark does not fit the arena.
  void rewind(const Mark& mark);

  /// @brief Rewinds to the very beginning.
  void reset() noexcept;

  /// @brief Bytes handed out, padding included.
  /// @return The sum over all blocks.
  [[nodiscard]] std::size_t used_bytes() const noexcept;

  /// @brief Total bytes of all blocks.
  /// @return The reserved size.
  [[nodiscard]] std::size_t reserved_bytes() const noexcept;

  /// @brief Number of blocks.
  /// @return The block count.
  [[nodiscard]] std::size_t block_count() const noexcept;

 private:
  /// @brief One chunk of memory.
  struct Block {
    /// @brief The memory.
    std::vector<std::byte> data;
    /// @brief Its size.
    std::size_t size;
    /// @brief Bytes handed out.
    std::size_t used;
  };
  /// @brief A registered destructor call.
  struct Finalizer {
    /// @brief The object.
    void* object;
    /// @brief Its destructor.
    void (*destroy)(void*);
  };

  /// @brief Allocates a block.
  static Block make_block(std::size_t size);
  /// @brief Takes an aligned span from a block, or returns null when it does not fit.
  static void* carve(Block& block, std::size_t bytes, std::size_t alignment) noexcept;
  /// @brief Runs the destructors after `mark` and resets the block offsets; `mark` must be valid.
  void unwind(const Mark& mark) noexcept;

  /// @brief Growth limits.
  ArenaOptions options_;
  /// @brief The blocks; later blocks than current_ are empty.
  std::vector<Block> blocks_;
  /// @brief Destructors in creation order.
  std::vector<Finalizer> finalizers_;
  /// @brief Index of the block being filled.
  std::size_t current_ = 0;
  /// @brief Sum of the block sizes.
  std::size_t reserved_ = 0;
};

/// @brief Rewinds an arena to the mark taken at construction when the scope ends, also on exceptions.
class ArenaScope {
 public:
  /// @brief Takes a mark of `arena`.
  /// @param arena The arena, which must outlive the scope.
  explicit ArenaScope(Arena& arena) : arena_(&arena), mark_(arena.mark()) {}

  /// @brief Rewinds the arena to the mark.
  ~ArenaScope() {
    try {
      arena_->rewind(mark_);
    } catch (...) {
      std::terminate();
    }
  }

  ArenaScope(const ArenaScope&) = delete;
  ArenaScope& operator=(const ArenaScope&) = delete;
  ArenaScope(ArenaScope&&) = delete;
  ArenaScope& operator=(ArenaScope&&) = delete;

 private:
  /// @brief The guarded arena.
  Arena* arena_;
  /// @brief The position to return to.
  Arena::Mark mark_;
};

}  // namespace trysac::arena_allocator
