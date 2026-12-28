# ADR-0008: SQLite as the Local Database

- **Status:** Accepted

## Context
Donya needs a reliable, offline, transactional local index.

## Decision
Use Qt SQL's `QSQLITE` driver with a thread-owned connection, versioned atomic
migrations, foreign-key enforcement, WAL, a 5-second busy timeout, and
`synchronous=FULL`. Probe FTS5 on the runtime connection; do not make it a
startup dependency or add search indexing before library query patterns exist.

## Alternatives
Embedded document stores and cloud-backed databases were not selected.

## Consequences
The metadata worker owns the production connection on a dedicated `QThread`.
SQLite's default WAL autocheckpoint is retained. The app-data database is
`donya.sqlite3`; artwork is stored separately and referenced by content hash.
Migration history and `PRAGMA user_version` are committed atomically with each
migration. Current schema version is 1.

## Limitations
The development Qt SQL driver reported SQLite 3.54.1 with FTS5 available.
FTS5 schema/search, backups, large-library performance, and WAL checkpoint
policy beyond SQLite's default remain future work.
