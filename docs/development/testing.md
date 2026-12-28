# Testing

The native unit tests use Catch2 and Qt Core without requiring a physical audio device or WebEngine. The frontend client tests use Vitest with an injected fake transport; that verifies the client's unit behavior, not the real Qt channel.

From the repository root:

```sh
cd frontend
npm ci
npm run typecheck
npm run lint
npm test
npm run build
cd ..

cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET=arm64-osx \
  -DCMAKE_PREFIX_PATH="$QT_ROOT" \
  -DDONYA_ENABLE_WEBENGINE_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

`DONYA_ENABLE_WEBENGINE_TESTS` adds a GUI-dependent production test that checks local asset loading, bridge requests/events, and reconnection after page reload. Leave it off on builders without a usable Qt WebEngine display; CTest then runs only the native unit tests.

The M1 tests cover versioned request parsing, malformed messages, required fields, unsupported versions, response/event serialization, request-ID preservation, system information, and advertised capabilities. Frontend tests cover not-ready behavior, handshake, response correlation, structured errors, timeouts, protocol mismatch, event delivery/session filtering, and connection cleanup.

## Manual Qt integration validation

Launch `build/Donya.app` and confirm that the page shows `connected`, native application and Qt versions, the `system.ping` response, and the native notification. Click **Ping native service** and confirm the timestamp updates. Reload the page with Cmd+R and confirm that the new frontend session reconnects and receives one status/notification event. Close the window and confirm the process exits without WebEngine warnings or a lingering process.

For Vite integration, start `npm run dev`, launch an application built with `DONYA_ENABLE_DEV_SERVER=ON`, and confirm the same bridge behavior while editing a frontend file triggers hot reload. Production validation must launch the app with Vite stopped to verify bundled `qrc:` assets.

Database, audio, metadata, playback, and large-library tests are future-milestone coverage and are not represented as implemented in M1.
