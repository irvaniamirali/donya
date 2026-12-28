# Concurrency Architecture

Qt concurrency facilities are used for work that can run independently of UI
interaction. M2's long-lived decoder uses one owned `std::jthread`; M3's
metadata worker owns its `QThread` and QSQLITE connection; M4's library worker
owns a separate `QThread`, filesystem watcher, and QSQLITE connection. Qt's
WebChannel remains on the application thread.

- `QThreadPool` or `QtConcurrent` for bounded worker tasks.
- `QFuture` for cancellable operations where practical.
- `QThread` only for dedicated long-lived or real-time boundaries.

```mermaid
flowchart LR
    UI[UI Thread] --> BRIDGE[Bridge Dispatch]
    BRIDGE --> APP[Application Coordinator]
    APP --> POOL[Bounded Worker Pool]
    APP --> META_THREAD[Metadata QThread]
    APP --> LIB_THREAD[Library QThread]
    POOL --> SCAN[Scan]
    POOL --> META[Bounded Metadata Tasks]
    POOL --> ART[Artwork]
    POOL --> DB[Database Writer]
    SCAN --> EVENTS[Thread-safe Events]
    META --> EVENTS
    ART --> EVENTS
    DB --> EVENTS
    META_THREAD --> META_DB[TagLib + QSQLITE]
    META_DB --> EVENTS
    LIB_THREAD --> DISCOVERY[QDirListing + Watcher]
    LIB_THREAD --> LIB_DB[FFmpeg + TagLib + QSQLITE]
    DISCOVERY --> LIB_DB
    LIB_DB --> EVENTS
    EVENTS --> UI
```

## Rules

- Never perform blocking database or filesystem work on the UI thread.
- Serialize database writers or use a dedicated database owner thread.
- Create, use, close, and remove each Qt SQL connection in its owning thread.
  M3 serializes metadata requests on its dedicated worker thread. M4 uses a
  separate owner-thread connection; SQLite WAL and its busy timeout serialize
  the two writers without sharing a Qt SQL connection.
- Limit metadata and artwork concurrency to avoid resource exhaustion.
- Pass small immutable or owned data across thread boundaries.
- Use cancellation tokens or Qt cancellation mechanisms consistently.
- Stop workers before closing database and output resources.
- Keep real-time audio callbacks outside general worker pools.
- Audio decoding and seeking run on the dedicated decoder thread. Cancellation
  is atomic, the worker is joined before its buffer is released, and the SPSC
  PCM consumer never takes a mutex.
- Metadata extraction and artwork decoding never run in the WebEngine/UI thread.
  `MetadataService` queues requests to its worker and joins it before teardown.
- Library traversal, FFmpeg probing, TagLib extraction, artwork writes, and
  reconciliation run serially on `LibraryWorker`; no task is created per file.
  Cancellation is atomic and cooperative. The worker preserves prior ownership
  on an incomplete traversal and is stopped before its database connection is
  closed.
- Filesystem notifications are debounced hints. A bounded set of directory
  watches is supplemented by periodic full reconciliation.
