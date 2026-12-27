#include "trysac/arena_allocator/usage_tracker.hpp"

#include <algorithm>
#include <limits>

#include "trysac/arena_allocator/errors.hpp"

namespace trysac::arena_allocator {

namespace {

constexpr std::size_t kMaxTagLength = 256;

std::size_t saturating_add(std::size_t a, std::size_t b) noexcept {
  return b > std::numeric_limits<std::size_t>::max() - a ? std::numeric_limits<std::size_t>::max() : a + b;
}

}  // namespace

void UsageTracker::on_allocate(const void* address, std::size_t bytes, std::string_view tag) {
  if (tag.size() > kMaxTagLength) {
    throw PoolError(PoolErrorKind::limit_exceeded);
  }
  if (live_.contains(address)) {
    throw PoolError(PoolErrorKind::already_tracked);
  }
  if (live_.size() >= max_live_) {
    throw PoolError(PoolErrorKind::limit_exceeded);
  }
  auto usage = tags_.find(tag);
  if (usage == tags_.end()) {
    if (tags_.size() >= max_tags_) {
      throw PoolError(PoolErrorKind::limit_exceeded);
    }
    usage = tags_.emplace(std::string(tag), TagUsage{}).first;
  }
  live_.emplace(address, Entry{.bytes = bytes, .tag = std::string(tag)});
  TagUsage& numbers = usage->second;
  numbers.live_bytes = saturating_add(numbers.live_bytes, bytes);
  numbers.peak_bytes = std::max(numbers.peak_bytes, numbers.live_bytes);
  numbers.allocations = saturating_add(numbers.allocations, 1);
}

void UsageTracker::on_free(const void* address) {
  const auto entry = live_.find(address);
  if (entry == live_.end()) {
    throw PoolError(PoolErrorKind::foreign_pointer);
  }
  TagUsage& numbers = tags_.find(entry->second.tag)->second;
  numbers.live_bytes = numbers.live_bytes >= entry->second.bytes ? numbers.live_bytes - entry->second.bytes : 0;
  live_.erase(entry);
}

TagUsage UsageTracker::usage(std::string_view tag) const {
  const auto found = tags_.find(tag);
  return found == tags_.end() ? TagUsage{} : found->second;
}

std::vector<Leak> UsageTracker::leaks() const {
  std::vector<Leak> result;
  result.reserve(live_.size());
  for (const auto& [address, entry] : live_) {
    result.push_back(Leak{.address = address, .bytes = entry.bytes, .tag = entry.tag});
  }
  return result;
}

}  // namespace trysac::arena_allocator
