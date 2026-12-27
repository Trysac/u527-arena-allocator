/// @file
/// @brief The error type of the library.
#pragma once

#include <stdexcept>
#include <string_view>

namespace trysac::arena_allocator {

/// @brief Why a PoolError was raised.
enum class PoolErrorKind : unsigned char {
  double_free,      ///< The block was already released.
  foreign_pointer,  ///< The pointer does not belong to this pool or tracker.
  limit_exceeded,   ///< A named size limit was exceeded.
  already_tracked,  ///< The address is already tracked as live.
};

/// @brief The base error of the library, with a stable machine-readable code.
class PoolError : public std::runtime_error {
 public:
  /// @brief Creates the error for `kind`; the message never contains caller input.
  /// @param kind The reason of the error.
  explicit PoolError(PoolErrorKind kind);

  /// @brief The reason of the error.
  /// @return The kind given at construction.
  [[nodiscard]] PoolErrorKind kind() const noexcept;

  /// @brief The stable code: `double_free`, `foreign_pointer`, `limit_exceeded` or `already_tracked`.
  /// @return The code as text.
  [[nodiscard]] std::string_view code() const noexcept;

 private:
  /// @brief The reason of the error.
  PoolErrorKind kind_;
};

}  // namespace trysac::arena_allocator
