# arena-allocator

Arena and fixed-size pool allocators for C++20 with `std::pmr` adapters, usage tracking by tag, and checks for overflow and double free. Standard library only, MIT licence.

## Problem

Many short-lived allocations fragment the heap, and custom allocators often break alignment or hide leaks. This library provides a bump arena that releases a whole batch at once, a pool for fixed-size objects with constant-time `create` and `destroy`, and a tracker that reports live bytes per tag and lists what is still alive.

## Install

The package is not published to any registry. Use it from a clone of the repository, either with CMake `add_subdirectory` or with `FetchContent_Declare(arena_allocator GIT_REPOSITORY <url of your clone> GIT_TAG <commit>)`, then link the CMake target `trysac::arena_allocator`.

## Usage

```cpp
#include <trysac/arena_allocator/arena.hpp>
#include <trysac/arena_allocator/resource.hpp>
#include <vector>
int main() {
  trysac::arena_allocator::Arena arena(4096);
  trysac::arena_allocator::ArenaResource resource(arena);
  std::pmr::vector<int> values(&resource);
  values.assign({1, 2, 3});
  return values.size() == 3 ? 0 : 1;
}
```

## Public API

- `Arena(std::size_t initial_block, ArenaOptions options = {})`: `allocate(bytes, alignment)` returns memory aligned to a power of two, `make<T>(args...)` constructs an object whose destructor runs on rewind, reset or destruction (in reverse order of creation), `mark()` and `rewind(mark)`, `reset()`, `used_bytes()`, `reserved_bytes()`, `block_count()`.
- `ArenaOptions{max_block, max_bytes}`: a full arena adds a block of twice the last block size, capped by `max_block`; `max_bytes` caps the total reserved size.
- `ArenaScope(arena)`: rewinds the arena to the mark taken at construction when it is destroyed, including during stack unwinding.
- `Pool<T>(capacity, PoolOptions{.checked = true})`: `create(args...)`, `destroy(pointer)`, `size()`, `available()`, `capacity()`. Slots are reused last freed first.
- `ArenaResource(arena)` and `PoolResource(block_size, block_count)`: adapters deriving from `std::pmr::memory_resource`.
- `UsageTracker`: `on_allocate(address, bytes, tag)`, `on_free(address)`, `usage(tag)` returning `TagUsage{live_bytes, peak_bytes, allocations}`, `report()`, `live_count()`, `leaks()` returning each live entry with its address, bytes and tag.

## Errors

- `std::invalid_argument`: alignment that is not a power of two, zero sizes or inconsistent options, and invalid arena marks.
- `std::bad_alloc`: arena exhaustion under `max_bytes`, size arithmetic overflow (for example `allocate(SIZE_MAX, 8)`), a full pool, or a request larger than the pool block size. A refused request leaves the state unchanged.
- `PoolError` with `kind()` and `code()`: `foreign_pointer` from any `Pool` (checked or not) and from `PoolResource`; `double_free` from a checked `Pool` and from `PoolResource`; `limit_exceeded` and `already_tracked` from `UsageTracker`.

## Limits

- Not thread safe; callers must lock from outside when sharing an instance.
- Global `new` is not replaced.
- No virtual memory is reserved.
- An unchecked `Pool` does not detect double free; it still rejects foreign and null pointers with `foreign_pointer`.
- `UsageTracker` refuses tags longer than 256 bytes and refuses new entries beyond its live-block and tag caps.

## How to verify

From the repository root:

```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

The test `random_operations` runs 100,000 operations per container against a model. A timing comparison with the heap is a function in `tests/benchmark_test.cpp` that prints its numbers; no test asserts a time, and this README quotes none.

## Security

See [docs/SECURITY.md](docs/SECURITY.md) for the threat model.
