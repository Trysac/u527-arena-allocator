/// @file
/// @brief The fixed-size object pool.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <new>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "trysac/arena_allocator/errors.hpp"

namespace trysac::arena_allocator {

/// @brief Options of a Pool.
struct PoolOptions {
  /// @brief When true, destroy() also detects double frees and throws PoolError.
  /// When false a double free is undefined behaviour; foreign pointers are always rejected.
  bool checked = false;
};

/// @brief A pool of `capacity` slots for objects of type `T`; create and destroy take constant time. Not thread safe.
template <class T>
class Pool {
  static_assert(std::is_object_v<T> && !std::is_const_v<T> && !std::is_array_v<T>, "T must be a plain object type");

 public:
  /// @brief Creates a pool.
  /// @param capacity Number of slots; the memory is allocated here.
  /// @param options Checking options.
  /// @throws std::bad_alloc when the slots cannot be allocated.
  explicit Pool(std::size_t capacity, PoolOptions options = {})
      : storage_(allocate_slots(capacity)), capacity_(capacity), live_(capacity, 0), checked_(options.checked) {
    free_.reserve(capacity);
    for (std::size_t i = capacity; i > 0; --i) {
      free_.push_back(i - 1);
    }
  }

  /// @brief Destroys the objects still alive.
  ~Pool() {
    const std::span<T> all = slots();
    auto slot = all.begin();
    for (const unsigned char live : live_) {
      if (live != 0) {
        std::destroy_at(std::addressof(*slot));
      }
      ++slot;
    }
  }

  Pool(const Pool&) = delete;
  Pool& operator=(const Pool&) = delete;
  Pool(Pool&&) = delete;
  Pool& operator=(Pool&&) = delete;

  /// @brief Constructs a `T` in the most recently freed slot.
  /// @param args Constructor arguments.
  /// @return The new object.
  /// @throws std::bad_alloc when the pool is full; whatever the constructor throws (the pool is unchanged).
  template <class... Args>
  [[nodiscard]] T* create(Args&&... args) {
    if (free_.empty()) {
      throw std::bad_alloc();
    }
    const std::size_t index = free_.back();
    const std::span<T> all = slots();
    T* object = std::construct_at(std::addressof(*std::next(all.begin(), static_cast<std::ptrdiff_t>(index))),
                                  std::forward<Args>(args)...);
    free_.pop_back();
    live_.at(index) = 1;
    ++live_count_;
    return object;
  }

  /// @brief Destroys an object and frees its slot.
  /// @param object An object returned by create() of this pool.
  /// @throws PoolError `foreign_pointer` for a pointer not owned by this pool; `double_free` when checked and already
  /// freed.
  void destroy(T* object) {
    const std::size_t index = locate(object);
    if (object == nullptr || index == kNone) {
      throw PoolError(PoolErrorKind::foreign_pointer);
    }
    if (checked_ && live_.at(index) == 0) {
      throw PoolError(PoolErrorKind::double_free);
    }
    std::destroy_at(object);
    live_.at(index) = 0;
    --live_count_;
    free_.push_back(index);
  }

  /// @brief Number of slots.
  /// @return The capacity.
  [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }

  /// @brief Number of live objects.
  /// @return The count.
  [[nodiscard]] std::size_t size() const noexcept { return live_count_; }

  /// @brief Number of free slots.
  /// @return The count.
  [[nodiscard]] std::size_t available() const noexcept { return free_.size(); }

 private:
  /// @brief Marker of a pointer outside the pool.
  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);

  /// @brief Releases the slot memory without running destructors; it never holds live objects.
  struct Deleter {
    /// @brief Number of slots allocated.
    std::size_t count;
    /// @brief Frees the memory.
    /// @param memory The block returned by allocate_slots().
    void operator()(T* memory) const noexcept { std::allocator<T>{}.deallocate(memory, count); }
  };

  /// @brief Owning handle of the slot memory.
  using Storage = std::unique_ptr<T, Deleter>;

  /// @brief Allocates uninitialized memory for `count` slots; a zero count holds no memory.
  /// @param count Number of slots.
  /// @return The owning handle.
  /// @throws std::bad_alloc when the memory cannot be allocated.
  [[nodiscard]] static Storage allocate_slots(std::size_t count) {
    if (count == 0) {
      return Storage(nullptr, Deleter{0});
    }
    return Storage(std::allocator<T>{}.allocate(count), Deleter{count});
  }

  /// @brief The slots as a span of `capacity_` elements.
  /// @return The span over the slot memory.
  [[nodiscard]] std::span<T> slots() const noexcept { return std::span<T>(storage_.get(), capacity_); }

  /// @brief Slot index of a pointer, or kNone when it is not the start of a slot.
  [[nodiscard]] std::size_t locate(const T* object) const noexcept {
    const auto base = std::bit_cast<std::uintptr_t>(storage_.get());
    const auto address = std::bit_cast<std::uintptr_t>(object);
    if (address < base) {
      return kNone;
    }
    const std::uintptr_t offset = address - base;
    if (offset % sizeof(T) != 0 || offset / sizeof(T) >= capacity_) {
      return kNone;
    }
    return static_cast<std::size_t>(offset / sizeof(T));
  }

  /// @brief The slot memory.
  Storage storage_;
  /// @brief Number of slots.
  std::size_t capacity_;
  /// @brief 1 for a live slot.
  std::vector<unsigned char> live_;
  /// @brief Stack of free indices; the last freed is on top.
  std::vector<std::size_t> free_;
  /// @brief Number of live objects.
  std::size_t live_count_ = 0;
  /// @brief Whether destroy() detects double free.
  bool checked_;
};

}  // namespace trysac::arena_allocator
