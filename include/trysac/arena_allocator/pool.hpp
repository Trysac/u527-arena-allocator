/// @file
/// @brief The fixed-size object pool.
#pragma once

#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

#include "trysac/arena_allocator/errors.hpp"

// NOLINTBEGIN
namespace trysac::arena_allocator {

/// @brief Options of a Pool.
struct PoolOptions {
  /// @brief When true, destroy() detects double frees and foreign pointers and throws PoolError.
  /// When false those are undefined behaviour and destroy() does no validation.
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
      : slots_(capacity), live_(capacity, 0), checked_(options.checked) {
    free_.reserve(capacity);
    for (std::size_t i = capacity; i > 0; --i) {
      free_.push_back(i - 1);
    }
  }

  /// @brief Destroys the objects still alive.
  ~Pool() {
    for (std::size_t i = 0; i < live_.size(); ++i) {
      if (live_[i] != 0) {
        std::launder(reinterpret_cast<T*>(slots_[i].storage))->~T();
      }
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
    T* object = ::new (static_cast<void*>(slots_[index].storage)) T(std::forward<Args>(args)...);
    free_.pop_back();
    live_[index] = 1;
    ++live_count_;
    return object;
  }

  /// @brief Destroys an object and frees its slot.
  /// @param object An object returned by create() of this pool.
  /// @throws PoolError `double_free` or `foreign_pointer` when the pool is checked and the pointer is wrong.
  void destroy(T* object) {
    const std::size_t index = locate(object);
    if (checked_) {
      if (index == kNone) {
        throw PoolError(PoolErrorKind::foreign_pointer);
      }
      if (live_[index] == 0) {
        throw PoolError(PoolErrorKind::double_free);
      }
    }
    object->~T();
    live_[index] = 0;
    --live_count_;
    free_.push_back(index);
  }

  /// @brief Number of slots.
  /// @return The capacity.
  [[nodiscard]] std::size_t capacity() const noexcept { return slots_.size(); }

  /// @brief Number of live objects.
  /// @return The count.
  [[nodiscard]] std::size_t size() const noexcept { return live_count_; }

  /// @brief Number of free slots.
  /// @return The count.
  [[nodiscard]] std::size_t available() const noexcept { return free_.size(); }

 private:
  /// @brief Marker of a pointer outside the pool.
  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);

  /// @brief Storage of one object.
  struct alignas(T) Slot {
    /// @brief The raw bytes.
    std::byte storage[sizeof(T)];
  };

  /// @brief Slot index of a pointer, or kNone when it is not the start of a slot.
  [[nodiscard]] std::size_t locate(const T* object) const noexcept {
    const auto base = reinterpret_cast<std::uintptr_t>(slots_.data());
    const auto address = reinterpret_cast<std::uintptr_t>(object);
    if (address < base) {
      return kNone;
    }
    const std::uintptr_t offset = address - base;
    if (offset % sizeof(Slot) != 0 || offset / sizeof(Slot) >= slots_.size()) {
      return kNone;
    }
    return static_cast<std::size_t>(offset / sizeof(Slot));
  }

  /// @brief The slots.
  std::vector<Slot> slots_;
  /// @brief 1 for a live slot.
  std::vector<unsigned char> live_;
  /// @brief Stack of free indices; the last freed is on top.
  std::vector<std::size_t> free_;
  /// @brief Number of live objects.
  std::size_t live_count_ = 0;
  /// @brief Whether destroy() validates.
  bool checked_;
};

}  // namespace trysac::arena_allocator
// NOLINTEND
