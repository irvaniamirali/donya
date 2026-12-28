# ADR-0001: C++20 and Qt 6 Native Foundation

- **Status:** Accepted

## Context
Donya requires local filesystem access, native playback orchestration, database integration, and desktop UI hosting.

## Decision
Use C++20 and Qt 6 for the native application foundation.

## Alternatives
Preserving the Tauri/Rust prototype was considered but does not match the required Qt architecture. Other native frameworks were not selected.

## Consequences
The implementation requires Qt distributions and C++ build discipline. Qt provides filesystem, SQL, threading, WebEngine, and desktop lifecycle facilities.

## Limitations
Qt licensing, supported Qt versions, and platform toolchains require verification before distribution.

## Open questions
Confirmed release platforms and Qt distribution method remain to be approved.
