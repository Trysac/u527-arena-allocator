# Testing

## Running

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

## Test files

- `tests/arena_test.cpp`: alignment for every power of two up to 4096, rejection of bad alignment, constructor validation, `ArenaScope` rewind on exception, nested scopes with destructor order, `reset` order, destruction of pending objects, `make` restoring state when a constructor throws, 2x block growth up to `max_block`, `max_bytes` refusal without state change, growth fallback to the exact size, `SIZE_MAX` overflow, and rewind with foreign marks.
- `tests/pool_test.cpp`: slot reuse order, `bad_alloc` when full, checked double-free and foreign-pointer detection, `PoolError::code()` values, destruction of live objects, and a throwing constructor leaving the pool unchanged.
- `tests/resource_test.cpp`: `ArenaResource` and `PoolResource` with `std::pmr::vector` and `std::pmr::string`, exhaustion and request validation, free checks, and constructor validation.
- `tests/usage_tracker_test.cpp`: per-tag `live_bytes`, `peak_bytes` and `allocations`, `leaks()` contents, and rejection of unknown, repeated and over-limit input.
- `tests/arena_pool_properties_test.cpp`: the `random_operations` test, with a `Pool` section and an `Arena` section. Each runs 100,000 operations from a fixed seed against a model and checks that no live blocks overlap and that stored values stay intact.
- `tests/benchmark_test.cpp`: `compare_timings` compares the arena with heap allocation and prints the numbers. One test checks only that both sums agree; a manual test with the `[.]` tag runs at full size. No test asserts a time.

## Policy

- Tests are deterministic: fixed seeds and no network access.
- Tests exercise the public API and check returned values and thrown exception types.
