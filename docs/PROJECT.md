# Project record

## Objective

Provide arena and fixed-size pool allocators with `std::pmr` adapters, usage tracking by tag, and checks for overflow and double free, so that short-lived allocations do not fragment the heap and alignment or leaks are not hidden.

## Scope

- In scope: the public API described in [README.md](../README.md): `Arena`, `ArenaScope`, `Pool`, `PoolOptions`, `ArenaResource`, `PoolResource`, `UsageTracker` and `PoolError`.
- Out of scope: replacing global `new`, use from several threads without outside locking, and virtual memory reservation.

## Timeline

| Date | Event                                                 |
| ---- | ----------------------------------------------------- |
| 2026 | Repository created from the factory utility template. |

## Effort metrics

| Metric                  | Value               |
| ----------------------- | ------------------- |
| Tokens (input / output) | 429892 / 69363      |
| Hours (human)           | pending measurement |
| Cost (USD)              | 0.6311              |
