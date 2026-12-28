# Database Architecture

SQLite is accessed through Qt SQL (`QSQLITE`). A versioned migration runner initializes the database before application services are made available.

## Core entities

```mermaid
erDiagram
    LIBRARY_SOURCE ||--o{ TRACK : contains
    ARTIST ||--o{ ALBUM : creates
    ALBUM ||--o{ TRACK : contains
    ARTIST ||--o{ TRACK : performs
    PLAYLIST ||--o{ PLAYLIST_TRACK : has
    TRACK ||--o{ PLAYLIST_TRACK : included_in
    TRACK {
        integer id PK
        text path UK
        integer duration_ms
        integer artist_id FK
        integer album_id FK
        text title
        text fingerprint
    }
    ALBUM {
        integer id PK
        text title
        integer artist_id FK
        text artwork_path
    }
    ARTIST {
        integer id PK
        text name
    }
    LIBRARY_SOURCE {
        integer id PK
        text path UK
        text scan_policy
    }
    PLAYLIST {
        integer id PK
        text name
        text created_at
    }
    PLAYLIST_TRACK {
        integer playlist_id FK
        integer track_id FK
        integer position
    }
```

## Rules

- Use transactions for multi-row scans and reconciliation.
- Add indexes for browsing and foreign-key lookups.
- Add FTS5 for metadata search where it improves required query patterns.
- Preserve database consistency during interrupted scans.
- Store canonical absolute paths separately from display metadata.
- Use migrations for every schema change.

This diagram is a logical model and may be refined by migration implementation.
