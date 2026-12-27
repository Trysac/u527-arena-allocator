# Arena with marks and finalizer list; pool with index stack

Status: accepted (generated, pending human review)

## Context

Short-lived allocations fragment the heap, and custom allocators often break alignment, wrap around on huge sizes or hide leaks. The library must be standard-library only, portable and testable without threads.

## Decision

Arena is a list of blocks grown 2x up to max_block with a max_bytes cap; alignment is computed on addresses with overflow-checked arithmetic. Rewinding uses a Mark (block, offset, finalizer count); non-trivial objects register a destructor in a vector that is unwound in reverse order. Pool<T> keeps slots in a vector and free indices in a stack, giving constant time and last-freed reuse, with optional validation of double free; foreign and null pointers are always rejected. PoolResource tracks its own state and always validates. UsageTracker keeps maps by address and tag with named caps and refuses instead of evicting.

## Consequences

Blocks are kept after rewind for reuse, so memory is returned only on destruction. Block requests reserve alignment-1 extra bytes, which can waste a little. Unchecked pools have undefined behaviour on a double free; foreign and null pointers are rejected. Nothing is thread safe.
