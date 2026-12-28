# Qt WebChannel Bridge

Qt WebChannel is the only supported JavaScript/native boundary. One page-owned `WebChannelBridge` object is registered as `donyaBridge`; JavaScript sends JSON strings through its `sendMessage` slot and receives JSON from its `messageToFrontend` signal. The bridge validates messages before dispatching to application services.

```mermaid
sequenceDiagram
    participant R as React BridgeClient
    participant Q as Qt WebChannel
    participant B as WebChannelBridge
    participant S as SystemService
    participant M as MetadataService
    R->>Q: sendMessage(request JSON)
    Q->>B: queued QObject slot
    B->>B: Validate version, id, type, method, payload
    B->>S: Dispatch system method
    S-->>B: Payload or stable error
    B->>M: Queue metadata.extract
    M-->>B: Accepted response and later metadata events
    B-->>Q: messageToFrontend(response JSON)
    Q-->>R: Correlated response
    B-->>Q: Event JSON after frontendReady
    Q-->>R: system.statusChanged / system.notification
```

## Version 1 envelopes

Request:

```json
{
  "protocolVersion": 1,
  "type": "request",
  "requestId": "unique-id",
  "method": "system.ping",
  "payload": {}
}
```

Success response:

```json
{
  "protocolVersion": 1,
  "type": "response",
  "requestId": "unique-id",
  "success": true,
  "payload": { "pong": true, "timestamp": "UTC ISO-8601" }
}
```

Error response:

```json
{
  "protocolVersion": 1,
  "type": "response",
  "requestId": "unique-id",
  "success": false,
  "error": { "code": "UNSUPPORTED_METHOD", "message": "The requested method is not supported." }
}
```

Event:

```json
{
  "protocolVersion": 1,
  "type": "event",
  "event": "system.statusChanged",
  "payload": { "status": "ready", "sessionId": "frontend-session-id" }
}
```

All requests require an object payload and a request ID of 1–128 characters. Malformed JSON, missing fields, wrong payload types, unsupported versions, and unknown methods return structured errors without exposing implementation details. Invalid JSON has no usable request ID; its response uses an empty ID and cannot satisfy an ordinary frontend promise.

## Methods and events

- `system.ping`: returns `pong` and a UTC timestamp.
- `system.getInfo`: returns application, build, protocol, Qt, and build-mode versions.
- `system.getCapabilities`: returns only the implemented system methods and events.
- `system.frontendReady`: internal handshake carrying a per-page session ID; it is not advertised as an application capability.
- `metadata.extract`: accepts an absolute local `filePath` and immediately returns `{ "accepted": true }`; extraction and persistence run asynchronously.
- `library.addRoot`: opens a native Qt directory picker; the frontend never supplies a filesystem path.
- `library.listRoots`: queues a configured-root listing.
- `library.removeRoot`: removes a configured root and reconciles track ownership.
- `library.scan`: queues a root scan, or a full reconciliation when `rootId` is omitted/zero.
- `library.cancelScan`: requests cooperative cancellation for one root or the active scan.
- `library.search`: queues a paginated search with validated sort field/order.
- `library.getStatistics`: queues current track, artist, album, and root counts.
- `system.statusChanged`: reports the current frontend session ready.
- `system.notification`: confirms native-to-frontend event delivery.
- `metadata.databaseStatus`: reports worker database readiness and a stable error code on failure.
- `metadata.completed`: returns `requestId`, persisted `trackId`, metadata `status`, and artwork warning count.
- `metadata.error`: returns `requestId`, a stable error `code`, and a user-safe `message` for deferred failures.
- `library.databaseStatus`: reports worker database readiness.
- `library.roots`, `library.rootAdded`, `library.rootRemoved`: return root management results.
- `library.scanProgress`, `library.scanCompleted`, `library.scanBatchCompleted`: report indeterminate progress and whether destructive reconciliation completed.
- `library.searchResults`, `library.statistics`: return correlated query results.
- `library.error`, `library.operationCancelled`: report deferred failures and native picker cancellation.

The frontend creates a cryptographically random session ID and unique request IDs. Responses resolve or reject the matching promise. Requests made before connection fail with `BRIDGE_NOT_READY`; unanswered requests fail after five seconds with `REQUEST_TIMEOUT`. Long-running library operations acknowledge immediately and report their eventual results through correlated events. The bridge adds the active session ID to service events; late responses and events from a different session are ignored.

Production loads Qt's `qrc:///qtwebchannel/qwebchannel.js` resource directly. In Vite development mode, Chromium blocks a `qrc:` script requested by the loopback HTTP page, so the native host injects the same Qt-provided script into the main world at document creation; Vite omits the production script tag in that mode.

Error codes used in version 1 include `INVALID_REQUEST`, `INVALID_JSON`, `UNSUPPORTED_PROTOCOL_VERSION`, `UNSUPPORTED_METHOD`, `INVALID_ARGUMENT`, `INTERNAL_ERROR`, `REQUEST_TIMEOUT`, and `BRIDGE_NOT_READY`.

## Lifecycle and threading

The page owns the WebChannel and registered bridge object. Page load start clears the old session; a page reload creates a new JavaScript client, handshake, and session. Bridge slots execute on the Qt object thread and perform bounded JSON validation. Metadata and library requests are queued to their dedicated workers; the bridge does not wait for parsing, artwork I/O, scanning, or SQL operations.

The bridge version is shared by the native protocol code and TypeScript types. Breaking changes require a protocol version update or an explicit compatibility adapter.
