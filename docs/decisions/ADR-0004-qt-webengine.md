# ADR-0004: Qt WebEngine Frontend Runtime

- **Status:** Proposed

## Context
React must run inside a native Qt desktop application.

## Decision
Use Qt WebEngine to host the React frontend.

## Alternatives
Native Qt Widgets/QML or a standalone browser were not selected for the primary frontend.

## Consequences
WebEngine and Chromium runtime dependencies affect packaging and licensing. CSP and bridge exposure require security review.

## Limitations
The exact Qt WebEngine distribution and supported platform packaging remain to be verified.
