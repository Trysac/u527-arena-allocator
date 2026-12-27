# Stack

## Used

| Tool | Why |
|---|---|
| C++20 + CMake | The library is written in C++20 and built with CMake; the tests link against one Catch2 executable. |
| Catch2 v3 | Test framework for the unit, property and benchmark test files in `tests/`. |
| `std::pmr` | Provides the `memory_resource` interface that the resource adapters implement. |

## Dependencies

None at runtime. The library uses the standard library only; the tests need Catch2.
