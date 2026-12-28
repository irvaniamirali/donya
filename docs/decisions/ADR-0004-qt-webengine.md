# ADR-0004: Qt WebEngine Frontend Runtime

- **Status:** Accepted

## Context
React must run inside a native Qt desktop application.

## Decision
Use Qt WebEngine to host the React frontend. Production content is bundled in Qt resources; a development build may load only the loopback Vite origin.

## Alternatives
Native Qt Widgets/QML or a standalone browser were not selected for the primary frontend.

## Consequences
WebEngine and Chromium runtime dependencies affect packaging and licensing. CSP and bridge exposure require security review.

## Limitations
Distribution notices, transitive licenses, and supported release platforms remain to be verified.
