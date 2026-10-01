# Nuklear++ - Modern C++20 Scaffolding for Nuklear (SDL3 Backend)

A modern C++20 library scaffolding for [Nuklear](https://github.com/Immediate-Mode-UI/Nuklear.git) immediate-mode GUI with SDL3 backend support, structured and built using [neutrino-cmake](https://github.com/devbrain/neutrino-cmake.git) in the same spirit as `lib_sdlpp`.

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
│       ├── nuklearpp.hh          # Main umbrella header
│       ├── nuklear.hh            # Clean Nuklear + SDL3 backend C inclusion
│       └── detail/
│           ├── compiler.hh       # Compiler detection (GCC, Clang, MSVC)
│           ├── export.hh         # Export macros (NUKLEARPP_EXPORT)
│           ├── expected.hh       # std::expected / tl::expected integration
│           ├── pointer.hh        # RAII smart pointer utilities
│           └── type_utils.hh     # Type conversion utilities
├── src/
│   └── nuklearpp/
│       ├── CMakeLists.txt        # Target setup and dependencies
│       ├── nuklearpp.cc          # Core library translation unit
│       └── backend/
│           └── nuklear_sdl3_backend.c # Nuklear + SDL3 backend C implementation
├── test/
│   ├── CMakeLists.txt            # Doctest unit test configuration
│   ├── main.cc                   # Doctest runner (headless SDL dummy driver)
│   └── test_scaffolding.cc       # Smoke tests for scaffolding
└── examples/
    ├── CMakeLists.txt            # Example applications configuration
    └── basic_sdl3/
        └── main.cc               # Interactive SDL3 + Nuklear sample application
```

## Features & Scaffolding Highlights

- **Modern C++20 Standards**: Compiles with strict ISO C++20 settings.
- **neutrino-cmake Integration**: Consumes standard Neutrino ecosystem modules:
  - `NeutrinoInit`
  - `neutrino_define_library_options(nuklearpp)`
  - `neutrino_target_warnings(nuklearpp)`
  - Automated dependency fetching for `SDL3`, `expected`, `failsafe`, and `doctest`.
- **Nuklear SDL3 Backend**: Encapsulates Nuklear's single-header implementation and SDL3 renderer backend into the library target with symbol visibility control and warning isolation.
- **Ready for Custom C++20 Wrapper**: Provides standard `detail/` headers (`expected.hh`, `pointer.hh`, `compiler.hh`, `export.hh`) and a clean foundation for your own RAII and type-safe wrapper classes.

## Building

```bash
cd lib_nuklearpp
cmake -B build
cmake --build build
```

## Running Tests

```bash
ctest --test-dir build --output-on-failure
# Or directly run the test binary:
./build/bin/nuklearpp_unittest
```
