# Donya 2.0

Donya is a local-first desktop music player in development. This repository now contains the M1 desktop foundation: a Qt 6.12 application hosting a React 19 frontend through Qt WebEngine, with a versioned Qt WebChannel bridge. Audio playback, library management, and persistence are not implemented in M1.

## Architecture

- C++20 and Qt 6.12 host the native application.
- Qt WebEngine serves the React/TypeScript frontend from bundled Qt resources in production.
- Qt WebChannel is the only frontend/native communication boundary.
- Vite serves a loopback-only frontend for development.
- CMake/Ninja build the application; vcpkg Manifest Mode supplies spdlog and Catch2.

See the [documentation index](docs/README.md), [architecture overview](docs/architecture/overview.md), [bridge protocol](docs/architecture/bridge.md), and [build instructions](docs/development/build.md).

## Quick build

Install the frontend dependencies and build its assets first:

```sh
cd frontend
npm ci
npm run build
cd ..
```

Set `QT_ROOT` to the Qt 6.12.1 installation prefix and `VCPKG_ROOT` to the vcpkg checkout, then configure and build:

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET=arm64-osx \
  -DCMAKE_PREFIX_PATH="$QT_ROOT"
cmake --build build
ctest --test-dir build --output-on-failure
```

See [development/build.md](docs/development/build.md) for development-server and production workflows.

## License

The application is licensed under the [MIT License](LICENSE). Third-party notices and distribution questions are documented in [dependencies](docs/development/dependencies.md).
