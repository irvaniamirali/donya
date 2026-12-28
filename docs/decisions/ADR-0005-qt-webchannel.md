# ADR-0005: Qt WebChannel Frontend/Backend Bridge

- **Status:** Proposed

## Context
Frontend and native backend state must communicate through a controlled boundary.

## Decision
Use Qt WebChannel with versioned request envelopes and structured event notifications.

## Alternatives
Direct frontend access to native APIs or filesystem/database state is prohibited.

## Consequences
The bridge adds an explicit API boundary and requires typed contracts, cancellation, progress, and error conventions.

## Limitations
Bridge transport and reconnect semantics require implementation verification.
