# Nuklear++ - Modern C++20 Scaffolding for Nuklear

A modern C++20 library scaffolding for [Nuklear](https://github.com/Immediate-Mode-UI/Nuklear.git) immediate-mode GUI with an optional SDL3 backend, structured and built using [neutrino-cmake](https://github.com/devbrain/neutrino-cmake.git) in the same spirit as `lib_sdlpp`.

## Key Architectural Principles

1. **Independent Core (`nuklearpp`)**: The core C++20 wrapper library is **completely independent of SDL3**. It has zero SDL3 headers, zero SDL3 dependencies, and can be used with any custom backend or windowing system.
2. **Optional SDL3 Backend (`nuklearpp_sdl3`)**: When enabled via `NUKLEARPP_BUILD_SDL3_BACKEND` (default `ON`), a separate backend target `nuklearpp_sdl3` (alias `nuklearpp::sdl3`) is built, linking `nuklearpp` and `SDL3::SDL3`.
3. **Pure FetchContent**: All third-party dependencies (`Nuklear`, `neutrino-cmake`, `SDL3`, `expected`, `failsafe`, `doctest`) are managed strictly via CMake `FetchContent`. No local prefetched or installed libraries are required.

## Directory Structure

```
lib_nuklearpp/
├── CMakeLists.txt                # Root CMake project configuration
├── README.md                     # Project documentation
├── cmake/
│   ├── nuklearppConfig.cmake.in  # CMake package configuration
│   └── nuklearpp.pc.in           # pkg-config file template
├── include/
│   └── nuklearpp/
│       ├── nuklearpp.hh          # Main umbrella header (100% independent of SDL3)
│       ├── nuklear.hh            # Clean Nuklear C inclusion with warning suppressions
│       ├── backend/
│       │   └── sdl3.hh           # SDL3 backend C declarations and integration
│       └── detail/
│           ├── compiler.hh       # Compiler detection (GCC, Clang, MSVC)
│           ├── export.hh         # Export macros (NUKLEARPP_EXPORT)
│           ├── expected.hh       # std::expected / tl::expected integration
│           ├── pointer.hh        # RAII smart pointer utilities
│           └── type_utils.hh     # Type conversion utilities
├── src/
│   └── nuklearpp/
│       ├── CMakeLists.txt        # Targets: nuklearpp & optional nuklearpp_sdl3
│       ├── nuklearpp.cc          # Core library translation unit
│       ├── nuklear_impl.c        # Nuklear core C implementation unit (zero SDL3)
│       └── backend/
│           └── nuklear_sdl3_backend.c # Nuklear SDL3 renderer backend implementation
├── test/
│   ├── CMakeLists.txt            # Doctest unit test configuration
│   ├── main.cc                   # Doctest runner (headless SDL dummy driver)
│   ├── test_core.cc              # Tests for pure core nuklearpp (zero SDL3)
│   └── test_sdl3_backend.cc      # Tests for nuklearpp_sdl3 backend target
└── examples/
    ├── CMakeLists.txt            # Example applications configuration
    └── basic_sdl3/
        └── main.cc               # Interactive SDL3 + Nuklear sample application
```

## Building

### Full build (with SDL3 backend)

```bash
cd lib_nuklearpp
cmake -B build
cmake --build build
```

### Core build only (without SDL3)

```bash
cd lib_nuklearpp
cmake -B build -DNUKLEARPP_BUILD_SDL3_BACKEND=OFF
cmake --build build
```

## Running Tests

```bash
ctest --test-dir build --output-on-failure
# Or directly run the test binary:
./build/bin/nuklearpp_unittest
```
