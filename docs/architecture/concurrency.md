# Concurrency Architecture

Qt concurrency facilities are used for work that can run independently of UI
interaction. M2's long-lived decoder uses one owned `std::jthread`; Qt's
WebChannel remains on the application thread.

- `QThreadPool` or `QtConcurrent` for bounded worker tasks.
- `QFuture` for cancellable operations where practical.
- `QThread` only for dedicated long-lived or real-time boundaries.

```mermaid
flowchart LR
    UI[UI Thread] --> BRIDGE[Bridge Dispatch]
    BRIDGE --> APP[Application Coordinator]
    APP --> POOL[Background Worker Pool]
    POOL --> SCAN[Scan]
    POOL --> META[Metadata]
    POOL --> ART[Artwork]
    POOL --> DB[Database Writer]
    SCAN --> EVENTS[Thread-safe Events]
    META --> EVENTS
    ART --> EVENTS
    DB --> EVENTS
    EVENTS --> UI
```

## Rules

- Never perform blocking database or filesystem work on the UI thread.
- Serialize database writers or use a dedicated database owner thread.
- Limit metadata and artwork concurrency to avoid resource exhaustion.
- Pass small immutable or owned data across thread boundaries.
- Use cancellation tokens or Qt cancellation mechanisms consistently.
- Stop workers before closing database and output resources.
- Keep real-time audio callbacks outside general worker pools.
- Audio decoding and seeking run on the dedicated decoder thread. Cancellation
  is atomic, the worker is joined before its buffer is released, and the SPSC
  PCM consumer never takes a mutex.
