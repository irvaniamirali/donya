# Development Prerequisites

The observed M1 development environment is Apple Silicon macOS with Apple Clang and Qt 6.12.1. This records a development setup, not an approved release-platform matrix.

## Required

- CMake
- Ninja
- A C++20 compiler
- Qt 6.12 with Core, Gui, Widgets, WebEngineCore, WebEngineWidgets, WebChannel, and Multimedia
- vcpkg with manifest mode
- TagLib from the pinned vcpkg manifest; Qt SQL's QSQLITE driver from the Qt SDK
- Python 3.10 or later available as `python3` for the pinned vcpkg Meson build tool
- Node.js for the React and TypeScript frontend
- Git
- npm
- Liquid Glass registry access during component setup only; normal builds use the copied source and lockfiles

## Recommended

- CMake-compatible IDE support
- SQLite inspection tools
- Audio fixtures for multiple codecs
- CI and packaging tools for confirmed platforms

For a native ARM64 build use the Qt `clang_64` SDK and vcpkg's
`arm64-osx-dynamic` community triplet. Set `QT_ROOT` and `VCPKG_ROOT` in the
shell rather than embedding local paths in project files. Platform support is
unresolved; do not infer release support from the development machine.
