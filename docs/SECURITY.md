# Security notes

## Threat model

`arena-allocator` is a pure library without I/O and without dependencies at runtime.

Defended:

- **Size arithmetic overflow**: `Arena::allocate` and `PoolResource` check sums and products before use; `allocate(SIZE_MAX, 8)` throws `std::bad_alloc` and does not wrap around.
- **Misalignment**: alignment must be a power of two, otherwise `std::invalid_argument` is thrown; returned addresses honour the requested alignment.
- **Double free and foreign pointers**: `Pool::destroy` throws `PoolError` with `foreign_pointer` for any pointer it does not own, including pointers into the middle of a slot and null, whether or not the pool is checked. A checked `Pool` also throws `double_free`. `PoolResource` validates both.
- **Unbounded tracking memory**: `UsageTracker` rejects tags longer than 256 bytes and refuses new entries beyond its live-block and tag caps.
- **Unbounded growth**: `ArenaOptions::max_bytes` caps the reserved memory; exceeding it throws `std::bad_alloc`.

Not defended:

- **Concurrent use**: the library is not thread safe; data races are the caller's responsibility.
- **Use after free**: an unchecked `Pool` does not detect double free (foreign and null pointers are still rejected), and no allocator detects reads or writes through a pointer after its memory was rewound or destroyed.
- **Stale objects after rewind**: the arena does not zero memory on rewind or reset.
- **Leaks outside the tracker**: `UsageTracker` only reports what is passed to it; it does not observe allocations made elsewhere.
