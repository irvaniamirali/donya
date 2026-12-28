# ADR-0008: SQLite as the Local Database

- **Status:** Proposed

## Context
Donya needs a reliable, offline, transactional local index.

## Decision
Use SQLite through Qt SQL (`QSQLITE`), with migrations and FTS5 where appropriate.

## Alternatives
Embedded document stores and cloud-backed databases were not selected.

## Consequences
Schema migrations, writer serialization, backup, and indexing require explicit operational rules.

## Limitations
Large-library FTS and index performance require benchmark validation.
