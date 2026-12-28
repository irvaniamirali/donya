# Testing

The native unit tests use Catch2. Audio decoder and buffer tests do not require
a physical output device or WebEngine; audio fixtures are small generated
synthetic tones documented in `tests/audio/README.md`. The frontend client tests
use Vitest with an injected fake transport; that verifies the client's unit
behavior, not the real Qt channel.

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
  -DVCPKG_TARGET_TRIPLET=arm64-osx-dynamic \
  -DVCPKG_OVERLAY_TRIPLETS="$VCPKG_ROOT/triplets/community" \
  -DCMAKE_PREFIX_PATH="$QT_ROOT" \
  -DDONYA_ENABLE_WEBENGINE_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

`DONYA_ENABLE_WEBENGINE_TESTS` adds a GUI-dependent smoke test for the
frontend loader selected at configure time. Production builds verify bundled
Qt resources; builds with `DONYA_ENABLE_DEV_SERVER=ON` require the Vite server
at `127.0.0.1:5173`. Both modes check bridge requests/events and reconnection
after page reload. Leave the test off on builders without a usable Qt
WebEngine display; CTest then runs only the native unit tests.

The native tests cover versioned request parsing, malformed messages, required
fields, unsupported versions, response/event serialization, request-ID
preservation, system information, advertised capabilities, PCM ring boundaries
and concurrency, and generated WAV/FLAC/MP3/AAC/ALAC/Ogg decoding with resampled
PCM output. M3 tests use generated tagged FLAC/MP3/WAV/AAC/ALAC/Ogg fixtures
and temporary databases/artwork directories. They exercise QSQLITE settings
and runtime features, migration replay/rollback/upgrade/future-version refusal,
transactional repository upserts and relationships, Unicode extraction,
read-only source handling, artwork validation/deduplication/hash checks, and
the asynchronous metadata worker lifecycle. Frontend tests cover not-ready behavior, handshake, response
correlation, structured errors, timeouts, protocol mismatch, event
delivery/session filtering, and connection cleanup.

## Manual Qt integration validation

Launch `build/Donya.app` and confirm that the page shows `connected`, native application and Qt versions, the `system.ping` response, and the native notification. Click **Ping native service** and confirm the timestamp updates. Reload the page with Cmd+R and confirm that the new frontend session reconnects and receives one status/notification event. Close the window and confirm the process exits without WebEngine warnings or a lingering process.

For Vite integration, start `npm run dev`, launch an application built with `DONYA_ENABLE_DEV_SERVER=ON`, and confirm the same bridge behavior while editing a frontend file triggers hot reload. Production validation must launch the app with Vite stopped to verify bundled `qrc:` assets.

Playback through an actual system audio device is a manual integration check:
load a supported local fixture, exercise play/pause/resume/seek/volume/stop,
switch files, and verify device errors and clean shutdown. The current frontend
does not add playback controls; M2 exposes the native service through the
existing WebChannel protocol. Large-library testing and physical audio-device playback remain manual or
future-milestone work. The Qt SQL runtime in the M3 development build reported
SQLite 3.54.1 with FTS5; tests probe rather than require FTS5 because other
Qt-distributed SQLite builds may omit it.

M4 library tests use isolated temporary roots and SQLite databases. They cover
overlapping-root ownership, successful-only missing-file cleanup, changed
metadata and search-index synchronization, an actual FFmpeg/TagLib fixture
import, and removal reconciliation. They do not inspect or modify a user's
music folders. Search tests accept either the runtime-probed FTS5 index or its
SQL fallback.
