# Build and Development

CMake/Ninja build the Qt application. vcpkg Manifest Mode pins and installs spdlog and Catch2; Qt remains the official Qt SDK installation. The Qt 6.12.1 installation must include Core, Gui, Widgets, WebEngineCore, WebEngineWidgets, and WebChannel.

## One-time setup and production build

Set `QT_ROOT` to the Qt 6.12.1 installation prefix and `VCPKG_ROOT` to the vcpkg checkout in your shell. From the repository root, install npm dependencies:

```sh
cd frontend
npm ci
npm run build
cd ..
```

Configure, compile, test, and launch the locally bundled production frontend:

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET=arm64-osx \
  -DCMAKE_PREFIX_PATH="$QT_ROOT"
cmake --build build
ctest --test-dir build --output-on-failure
open build/Donya.app
```

The native `frontend_build` target builds the frontend first; a following CMake script generates a Qt resource manifest from the current `dist/` tree, so changing hashed asset names does not require a separate configure step. CMake does not install npm packages or require network access during configuration.

## Integrated Vite development

In one terminal, run the loopback-only server:

```sh
cd frontend
npm run dev
```

In a second terminal from the repository root, configure the development-only WebEngine loader and launch:

```sh
cmake -S . -B build-dev -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET=arm64-osx \
  -DCMAKE_PREFIX_PATH="$QT_ROOT" \
  -DDONYA_ENABLE_DEV_SERVER=ON
cmake --build build-dev
open build-dev/Donya.app
```

`DONYA_ENABLE_DEV_SERVER` is a compile-time option and defaults off. Development loads only `http://127.0.0.1:5173`; it does not fall back to a remote URL. Production always loads `qrc:/index.html` from the application bundle. The Vite server uses `strictPort` and binds only to loopback.

## Frontend tasks

Run from `frontend/`: `npm run dev`, `npm run typecheck`, `npm run lint`, `npm test`, `npm run build`, or `npm run preview`. `npm ci` reproduces the committed npm lockfile.

## Build details

`vcpkg.json` declares the native packages, and `vcpkg-configuration.json` pins the builtin registry baseline. Qt package discovery uses `CMAKE_PREFIX_PATH`; no Qt modules are obtained through vcpkg. The app target embeds every built frontend asset as Qt resources, including hashed JavaScript/CSS files.
