# ADR-0005: Qt WebChannel Frontend/Backend Bridge

- **Status:** Accepted

## Context
Frontend and native backend state must communicate through a controlled boundary.

## Decision
Use Qt WebChannel with version 1 JSON request, response, and event envelopes, request correlation, and structured error notifications.

## Alternatives
Direct frontend access to native APIs or filesystem/database state is prohibited.

## Consequences
The bridge is the sole frontend/native API boundary. Future long-running operations must add asynchronous cancellation/progress conventions without blocking the Qt UI thread.

## Limitations
Bridge transport and reconnect semantics require implementation verification.
