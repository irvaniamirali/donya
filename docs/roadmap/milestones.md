# Milestones

## M0 — Repository and Architecture Foundation

- **Objectives:** Clean obsolete implementation and define architecture.
- **Deliverables:** Documentation, branch foundation, license review, dependency decisions.
- **Acceptance:** Obsolete source removed, docs complete, no application implementation added.
- **Risks:** Unclear release targets and unresolved third-party licensing.

## M1 — Desktop Application Foundation

- Qt 6 application and WebEngine integration.
- React and TypeScript frontend.
- Liquid Glass components.
- WebChannel bridge and lifecycle.
- **Acceptance:** A stable bridge can exchange versioned requests and events.

## M2 — Audio Engine

- FFmpeg probing, decoding, conversion, and output candidate.
- Basic play, pause, seek, volume, and typed media errors.
- **Acceptance:** Core formats play reliably; long-running callbacks remain stable.

## M3 — Metadata and Database

- SQLite migrations and indexed schema.
- TagLib metadata extraction and artwork storage.
- **Acceptance:** Interrupted and repeated operations remain consistent.
- **Implementation:** Metadata worker, version-1 schema, TagLib extraction for
  FLAC/MP3/WAV/MP4 (AAC/ALAC)/Ogg Vorbis, validated content-addressed artwork,
  and migration/repository tests are implemented. Directory scanning and
  search remain M4.

## M4 — Music Library

- Directory selection, scanning, monitoring, reconciliation, and search.
- **Acceptance:** Added, changed, and removed files reconcile correctly.
- **Implementation:** Native directory selection, persistent roots and
  many-to-many track ownership, generation-based successful-scan cleanup,
  background discovery, FFmpeg validation, M3 metadata/artwork reuse, debounced
  QFileSystemWatcher monitoring plus periodic reconciliation, optional FTS5
  search with a SQL fallback, and a minimal typed WebChannel UI.

## M5 — Playback Experience

- Queue, playlists, resume behavior, repeat/shuffle, and error recovery.
- **Acceptance:** Playback state survives expected restart and error conditions.

## M6 — Complete User Experience

- Main screens, search, track details, playlists, settings, and UI persistence.
- **Acceptance:** Primary workflows are usable end-to-end.

## M7 — Performance and Reliability

- Large-library, startup, search, memory, audio, database, concurrency, and shutdown tests.
- **Acceptance:** Documented benchmarks pass repeated runs.

## M8 — Release Preparation

- Confirm release platforms, package formats, CI/CD, and distribution.
- **Acceptance:** Signed or published artifacts and release validation pass for confirmed platforms.

No milestone is complete until its acceptance criteria are verified.
