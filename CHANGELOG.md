# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project
adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Add Arena, ArenaScope, Pool, ArenaResource, PoolResource, UsageTracker and PoolError (arena and fixed-size pool allocators with std::pmr adapters, tag usage tracking and double-free checks).
- Initial project structure from the factory utility template.

### Changed

- `Pool::destroy` rejects foreign and null pointers with `foreign_pointer` even when the pool is unchecked; `double_free` remains checked-only.
