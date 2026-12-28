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

The bridge is the only frontend-facing application object. The service layer has no WebEngine or React dependency.

## Future services

- `LibraryService`: directory selection and reconciliation.
- `ScanService`: background scanning and file discovery.
- `MetadataService`: TagLib metadata extraction and updates.
- `ArtworkService`: artwork extraction, storage, and cache lookup.
- `PlaybackService`: queue and playback state coordination.
- `LibraryService`: directory selection and reconciliation.
- `DatabaseService`: migrations and persistence.
- `BridgeService`: WebChannel request/event translation.

## Dependency direction

Presentation depends on the bridge. Application services depend on domain types and infrastructure interfaces. Infrastructure implementations depend on external libraries and platform APIs. Domain code must not depend on Qt WebEngine or React. M1's bridge protocol and system service are independently testable without launching WebEngine.

## Error handling

Backend errors use stable codes, human-readable messages, and optional structured context. Internal exceptions or library details must not be exposed directly to JavaScript.
