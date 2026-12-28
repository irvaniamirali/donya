# Architecture Overview

Donya 2.0 separates UI, native application services, and media infrastructure.

```mermaid
flowchart LR
    UI[React + TypeScript] --> LG[Liquid Glass Components]
    LG --> WE[Qt WebEngine]
    WE --> WC[Qt WebChannel Bridge]
    WC --> APP[C++ Application Services]
    APP --> AUDIO[Audio Engine]
    APP --> LIB[Library Service]
    APP --> DB[(SQLite)]
    LIB --> FS[Qt Filesystem]
    LIB --> META[TagLib]
    AUDIO --> FF[FFmpeg]
    AUDIO --> OUT[Audio Output]
```

## Responsibilities

### Presentation
React, TypeScript, and Liquid Glass render state and handle user interaction. The frontend contains UI state only and never accesses the filesystem or native databases directly.

### Bridge
Qt WebChannel exposes a small versioned API. It translates application requests and events across the JavaScript/native boundary.

### Application
C++ services coordinate commands, workflows, library reconciliation, queue state, and playback state.

### Domain
The domain model consists of tracks, albums, artists, playlists, queues, playback state, and library sources.

### Infrastructure
SQLite, Qt filesystem APIs, TagLib, artwork storage, FFmpeg, logging, and platform services are isolated behind application interfaces.

## Startup and shutdown

```mermaid
sequenceDiagram
    participant Host as Qt Host
    participant Services as C++ Services
    participant DB as SQLite
    participant UI as React UI
    Host->>Services: Initialize
    Services->>DB: Open and migrate
    Services->>Services: Restore library/playback state
    Services->>UI: Expose bridge
    UI->>Services: Initial state request
    Services-->>UI: State and capabilities
    UI-->>Services: Ready
    Host->>Services: Shutdown
    Services->>Services: Cancel background work
    Services->>Services: Stop playback
    Services->>DB: Commit and close
```

Startup must remain controlled and observable. Database failures are reported rather than silently replacing an existing library.
