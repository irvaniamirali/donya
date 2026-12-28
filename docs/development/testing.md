# Testing Strategy

Catch2 is used for C++ unit and integration tests.

## Required coverage

- Database migrations and transaction rollback.
- Metadata parsing and malformed media.
- Library reconciliation for added, changed, removed, and missing files.
- Bridge request, response, and event contracts.
- Queue and playback state transitions.
- Cancellation and shutdown.
- Audio format and output error recovery.
- Large-library fixtures and benchmark thresholds.

Tests use temporary databases and directories. Tests must not depend on developer-specific media or paths.
