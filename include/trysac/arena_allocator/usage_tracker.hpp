/// @file
/// @brief Usage accounting by tag and leak listing.
#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// NOLINTBEGIN
namespace trysac::arena_allocator {

/// @brief Usage numbers of one tag.
struct TagUsage {
  /// @brief Bytes currently alive.
  std::size_t live_bytes = 0;
  /// @brief Highest value `live_bytes` ever had.
  std::size_t peak_bytes = 0;
  /// @brief Number of allocations ever recorded.
  std::size_t allocations = 0;
  /// @brief Member-wise equality.
  /// @return True when all numbers are equal.
  bool operator==(const TagUsage&) const = default;
};

/// @brief A block that is still alive.
struct Leak {
  /// @brief Its address.
  const void* address;
  /// @brief Its size.
  std::size_t bytes;
  /// @brief Its tag.
  std::string tag;
};

/// @brief Records allocations by tag. Bounded: tags are at most 256 bytes, live blocks and distinct tags are capped.
/// Not thread safe.
class UsageTracker {
 public:
  /// @brief Usage of every tag.
  using Report = std::map<std::string, TagUsage, std::less<>>;

  /// @brief Creates a tracker.
  /// @param max_live Most blocks alive at once.
  /// @param max_tags Most distinct tags.
  explicit UsageTracker(std::size_t max_live = std::size_t{1} << 20, std::size_t max_tags = 4096) noexcept
      : max_live_(max_live), max_tags_(max_tags) {}

  /// @brief Records a new live block.
  /// @param address Address of the block.
  /// @param bytes Its size.
  /// @param tag A label of at most 256 bytes.
  /// @throws PoolError `limit_exceeded` for a long tag or a full tracker, `already_tracked` for a live address.
  void on_allocate(const void* address, std::size_t bytes, std::string_view tag);

  /// @brief Records the release of a block.
  /// @param address Address given to on_allocate.
  /// @throws PoolError `foreign_pointer` when the address is not live (never tracked or already released).
  void on_free(const void* address);

  /// @brief Usage of one tag.
  /// @param tag The label.
  /// @return Its numbers, all zero for an unknown tag.
  [[nodiscard]] TagUsage usage(std::string_view tag) const;

  /// @brief Usage of every tag.
  /// @return A copy of the table.
  [[nodiscard]] Report report() const { return tags_; }

  /// @brief The blocks still alive, ordered by address.
  /// @return The leaks.
  [[nodiscard]] std::vector<Leak> leaks() const;

  /// @brief Number of live blocks.
  /// @return The count.
  [[nodiscard]] std::size_t live_count() const noexcept { return live_.size(); }

 private:
  /// @brief A live block.
  struct Entry {
    /// @brief Its size.
    std::size_t bytes;
    /// @brief Its tag.
    std::string tag;
  };
  /// @brief Live blocks by address.
  std::map<const void*, Entry> live_;
  /// @brief Usage by tag.
  Report tags_;
  /// @brief Cap on live blocks.
  std::size_t max_live_;
  /// @brief Cap on distinct tags.
  std::size_t max_tags_;
};

}  // namespace trysac::arena_allocator
// NOLINTEND
