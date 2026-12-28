# Qt WebChannel Bridge

Qt WebEngine hosts the React application. Qt WebChannel is the only supported communication mechanism between JavaScript and C++.

```mermaid
sequenceDiagram
    participant R as React
    participant WC as WebChannel
    participant C as C++ API
    participant S as Application Service
    R->>WC: Request envelope
    WC->>C: Validate and dispatch
    C->>S: Execute command
    S-->>C: Result or error
    C-->>WC: Response envelope
    WC-->>R: Resolve or reject
    S-->>C: Progress/event
    C-->>WC: Notification
    WC-->>R: Event
```

## Envelope conventions

Use explicit command and event names, for example `library.scan.start`, `library.scan.progress`, and `playback.state.changed`.

Requests contain:

- API version
- Request ID
- Command name
- Typed arguments
- Optional cancellation key

Responses contain:

- Matching request ID
- Success or a structured error
- Typed result

## Errors

An error has a stable code, category, user-safe message, and optional retry/correlation data. No internal stack traces or implementation names should cross the bridge.

## Operations

Long-running operations emit progress, support cancellation where the domain operation allows it, and provide terminal success or error events. Frontend state is reconciled after reconnect or reload.

## Frontend API version

Bridge capabilities and request/response schemas require a documented version. Breaking changes require a version bump or compatibility adapter.
