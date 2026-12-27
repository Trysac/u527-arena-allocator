# Architecture

The library `arena-allocator` lives in the namespace `trysac::arena_allocator`. It uses the standard library only.

## Components

| Component | Role |
|---|---|
| `Arena` | Bump allocator over a list of blocks. A full arena adds a block of twice the last size, capped by `max_block`; `max_bytes` caps the total reserved size. |
| `ArenaScope` | Takes a `Mark` and rewinds to it in its destructor, also during stack unwinding. |
| `Pool<T>` | Fixed number of slots and a stack of free indices, so `create` and `destroy` are constant time and the last freed slot is reused first. |
| `PoolOptions` | `checked = true` makes `destroy` also detect double free. Foreign and null pointers are rejected either way. |
| `ArenaResource`, `PoolResource` | `std::pmr::memory_resource` adapters. |
| `UsageTracker` | Live bytes, peak bytes and allocation count by tag; `leaks()` lists live entries. |
| `PoolError` | Error type of the checks, with the stable codes `double_free`, `foreign_pointer`, `limit_exceeded`, `already_tracked`. |

## Rules

- Failure does not change state: a refused allocation leaves counters and blocks as they were.
- Size arithmetic is overflow checked, so `allocate(SIZE_MAX, 8)` throws `std::bad_alloc`.
- `Arena::make` destructors run in reverse order of creation on `rewind`, `reset` and destruction.
- Nothing is thread safe; callers lock from outside.
- Out of scope: replacing global `new`, and virtual memory reservation.

## Tracker bounds

`UsageTracker` bounds its memory with a tag length limit (256 bytes) and caps on live blocks and distinct tags. It refuses new entries instead of evicting them, because evicting a live entry would hide a leak.
