# Backend Architecture

The C++20/Qt 6 backend owns application logic and native resources.

## M1 implementation

- `MainWindow`: owns the WebEngine host and native window.
- `WebEngineHost`: owns the off-the-record profile, view, page, channel, and bridge lifecycle.
- `WebChannelBridge`: validates and dispatches versioned JSON requests.
- `SystemService`: returns actual application, build, Qt, and capability information.
- `Logging`: routes Qt messages to spdlog.

## M2 implementation

- `AudioService`: validates and handles the versioned playback command set.
- `AudioEngine`: public playback facade, state machine, output coordination,
  and deterministic decoder-worker lifecycle.
- `AudioDecoder`: FFmpeg probing, stream selection, packet/frame decoding,
  seeking, and PCM conversion through libswresample.
- `AudioBuffer`: fixed-capacity SPSC PCM ring between the decoder worker and
  Qt Multimedia's QIODevice pull interface.
- `AudioOutput`: device capability selection and QAudioSink lifecycle.

## M3 implementation

- `MetadataService`: asynchronous metadata extraction request and event facade.
- `MetadataWorker`: owns the dedicated database thread and coordinates
  TagLib, artwork storage, and repository persistence.
- `MetadataExtractor`: content-detected TagLib parsing and normalized metadata.
- `DatabaseManager` / `MigrationRunner`: unique thread-owned QSQLITE connection,
  configuration, integrity checking, and atomic versioned upgrades.
- `TrackRepository`: transactional, path-idempotent track and relationship
  persistence.
- `ArtworkStore`: image validation, SHA-256 deduplication, and atomic files.

The bridge is the only frontend-facing application object. The service layer has no WebEngine or React dependency.

## M4 implementation

- `MusicLibraryService`: async WebChannel-facing command facade.
- `LibraryWorker`: owns the library thread, incremental discovery, FFmpeg
  classification, M3 metadata extraction, watcher scheduling, and progress.
- `LibraryRepository`: roots, scan generations, root ownership, cleanup,
  statistics, and indexed search.
- The worker reuses M2 `AudioDecoder`, M3 `MetadataExtractor`,
  `ArtworkStore`, `DatabaseManager`, and `TrackRepository`; it does not share
  connections or duplicate metadata parsing.

## Future services

- `PlaybackService`: queue and playback state coordination.

## Dependency direction

Presentation depends on the bridge. Application services depend on domain types and infrastructure interfaces. Infrastructure implementations depend on external libraries and platform APIs. Domain code must not depend on Qt WebEngine or React. M1's bridge protocol and system service are independently testable without launching WebEngine.

## Error handling

Backend errors use stable codes, human-readable messages, and optional structured context. Internal exceptions or library details must not be exposed directly to JavaScript.
