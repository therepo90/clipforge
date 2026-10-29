# 0003. C++ code and test conventions

- Status: Accepted
- Date: 2026-10-29

## Context

The owner's general rules are written for TypeScript backends (classes, types in `*.models.*`, constants
instead of literals, tests next to the code, fakes over mocks). This project needs the C++/Qt equivalents.

## Decision

- **Layout**: `src/core` (project model, no media, no widgets), `src/media` (FFmpeg), `src/ui` (widgets),
  `src/app` (`main.cpp`, the composition root). Each area is a CMake library; `core` and `media` form
  `clipforge_core`, which links only Qt Core so tests run without a display.
- **Naming**: Qt style. Types `PascalCase`, functions and variables `camelCase`, members `m_name`, constants
  `kName`, everything in `namespace clipforge`. One class per `PascalCase.h/.cpp` pair; includes are
  rooted at `src` (`#include "core/Timeline.h"`).
- **Data types** live in `<Area>Models.h` (`TimelineModels.h`, `MediaModels.h`) next to the code that owns them.
- **No magic strings for states**: `enum class` or named `constexpr` constants.
- **Errors**: expected failures (a file that is not media) return a result type (`ProbeResult`); exceptions are
  not used for control flow. FFmpeg resources are owned by RAII wrappers (`std::unique_ptr` with a deleter).
- **Objects**: services are classes created in the composition root or by their owning window and passed by
  reference; no singletons. Constructors do no I/O.
- **Tests**: Qt Test, one executable per test file, next to the code: `Thing.cpp` → `Thing.test.cpp`,
  registered with `clipforge_add_test` in `CMakeLists.txt`. One behaviour per test slot, Arrange / Act /
  Assert, names say what it does (`readsTheVideoStream`). Fixtures are generated files with a README; tests
  need no network and no real recordings. Hand-written fakes over mocking libraries.
- **Formatting**: `.clang-format` (LLVM base, 4 spaces, 110 columns), `.editorconfig`, LF line endings.

## Consequences

- `ctest` runs everything; a single test runs with `ctest --preset windows-debug -R Name`.
- UI code is tested by hand for now; logic that UI needs goes into `core` so it can be unit-tested.
