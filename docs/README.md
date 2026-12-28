# Donya 2.0 Documentation

This documentation records the target architecture and current implementation.
M1 establishes the Qt desktop host, React frontend, and WebChannel bridge. M2
implements native FFmpeg decoding and Qt Multimedia playback. M3 implements
metadata extraction, SQLite persistence, and managed artwork. M4 implements
library roots, background scanning, reconciliation, monitoring, and search.

## Product

- [Vision](product/vision.md)
- [Requirements](product/requirements.md)
- [Features](product/features.md)
- [Non-goals](product/non-goals.md)

## Architecture

- [Overview](architecture/overview.md)
- [Frontend](architecture/frontend.md)
- [Backend](architecture/backend.md)
- [Bridge](architecture/bridge.md)
- [Audio engine](architecture/audio-engine.md)
- [Database](architecture/database.md)
- [Music library](architecture/library.md)
- [Filesystem](architecture/filesystem.md)
- [Concurrency](architecture/concurrency.md)

## Roadmap

- [Milestones](roadmap/milestones.md)
- [Development plan](roadmap/development-plan.md)

## Development

- [Prerequisites](development/prerequisites.md)
- [Build](development/build.md)
- [Dependencies](development/dependencies.md)
- [Testing](development/testing.md)
- [Coding standards](development/coding-standards.md)

## Performance and release

- [Requirements](performance/requirements.md)
- [Benchmarking](performance/benchmarking.md)
- [Packaging](release/packaging.md)
- [Distribution](release/distribution.md)

## Decisions

- [Decision index](decisions/README.md)
