# Architecture Overview

Donya 2.0 separates UI, native application services, and media infrastructure.

```mermaid
flowchart LR
    UI[React 19 + TypeScript] --> LG[Liquid Glass GlassButton]
    LG --> WE[Qt WebEngine]
    WE --> WC[Qt WebChannel Bridge]
    WC --> SYS[SystemService]
    WC --> AUDIO_SERVICE[AudioService]
    AUDIO_SERVICE --> ENGINE[AudioEngine]
    ENGINE --> AUDIO[FFmpeg decoder + Qt Multimedia output]
    SYS --> LOG[spdlog]
    WC --> META_SERVICE[MetadataService]
    META_SERVICE --> META_THREAD[TagLib worker + QSQLITE]
    META_THREAD --> DB[(SQLite)]
    META_THREAD --> ART[Managed artwork files]
    WC --> LIBRARY_SERVICE[MusicLibraryService]
    LIBRARY_SERVICE --> LIBRARY_THREAD[LibraryWorker]
    LIBRARY_THREAD --> LIBRARY_REPO[Root ownership + search]
    LIBRARY_REPO --> DB
    LIBRARY_THREAD --> WATCHER[QFileSystemWatcher]
    LIBRARY_THREAD --> M2[FFmpeg probe + M3 metadata]
    WE --> ASSETS[Bundled qrc frontend assets]
```

The frontend is served by Vite at `127.0.0.1:5173` in an explicitly enabled development build. Production builds load the generated Vite assets from Qt resources and do not require a web server.

## Responsibilities

### Presentation
React 19, TypeScript, Tailwind CSS v4, and the copied Liquid Glass button render the M1 bridge test surface. The frontend contains presentation state only and never accesses the filesystem or native databases directly.

### Bridge
Qt WebChannel exposes a single versioned JSON endpoint. It translates request, response, and event envelopes across the JavaScript/native boundary.

### Application
C++ `SystemService` supplies runtime information and capabilities. `AudioService`
validates playback commands and translates `AudioEngine` state, position,
duration, and error events through the same WebChannel protocol.

### Domain
The domain model consists of tracks, albums, artists, playlists, queues, playback state, and library sources.

### Infrastructure
M1 infrastructure includes Qt WebEngine/WebChannel, Qt resources, and spdlog.
M2 adds vcpkg FFmpeg and Qt Multimedia output. M3 adds TagLib extraction,
Qt SQL/SQLite persistence, and validated managed artwork. M4 adds persistent
library roots, safe background reconciliation, filesystem monitoring, and
search on a dedicated worker connection. The frontend remains outside the
metadata and database implementation details.

## Startup and shutdown

```mermaid
sequenceDiagram
    participant App as QApplication
    participant Window as MainWindow
    participant Web as WebEngineHost
    participant Bridge as WebChannelBridge
    participant UI as React
    App->>App: Initialize logging and identity
    App->>Window: Construct main window
    Window->>Web: Construct view, profile, page
    Web->>Bridge: Register one bridge object
    Web->>UI: Load Vite URL or qrc:/index.html
    UI->>Bridge: Initialize Qt WebChannel and frontendReady
    Bridge-->>UI: Correlated ready response and events
    UI->>Bridge: system.ping / getInfo / getCapabilities
    Bridge-->>UI: Versioned responses
    App->>Web: Shutdown and stop loading
    Web->>Web: Detach channel, destroy page before profile
    App->>App: Flush logging and exit
```

The profile and its request interceptor outlive the page. The channel and bridge are page-owned; shutdown detaches the channel and destroys the page before the profile.
