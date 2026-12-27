#include "trysac/arena_allocator/errors.hpp"

#include <string>
#include <string_view>

// NOLINTBEGIN
namespace trysac::arena_allocator {

namespace {

std::string_view name_of(PoolErrorKind kind) noexcept {
  switch (kind) {
    case PoolErrorKind::double_free:
      return "double_free";
    case PoolErrorKind::foreign_pointer:
      return "foreign_pointer";
    case PoolErrorKind::limit_exceeded:
      return "limit_exceeded";
    case PoolErrorKind::already_tracked:
      return "already_tracked";
  }
  return "unknown";
}

}  // namespace

PoolError::PoolError(PoolErrorKind kind)
    : std::runtime_error(std::string("allocator error: ") + std::string(name_of(kind))), kind_(kind) {}

PoolErrorKind PoolError::kind() const noexcept { return kind_; }

std::string_view PoolError::code() const noexcept { return name_of(kind_); }

}  // namespace trysac::arena_allocator
// NOLINTEND
