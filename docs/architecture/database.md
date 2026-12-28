# Database and Metadata Architecture

M3 persists extracted metadata with Qt SQL's `QSQLITE` driver and reads embedded
tags with TagLib. Extraction, artwork validation/storage, and repository
transactions are coordinated by `MetadataService`; no library scanner or UI
depends on this service yet.

## Ownership and location

`DatabaseManager::applicationPaths()` resolves `QStandardPaths::AppLocalDataLocation`.
It places `donya.sqlite3` and the managed `Artwork/` directory beneath that
application-specific persistent data location. Tests inject temporary paths;
the production path is never based on the working directory. Startup logs the
absolute database path for development inspection; the artwork files sit beside
the database in `Artwork/`.

`MetadataService` owns one long-lived `QThread`. Its worker creates, uses, and
destroys its `QSqlDatabase` connection in that worker thread. The UI/bridge
thread never shares that connection or performs metadata I/O. Other
`DatabaseManager` instances must likewise remain on their creating thread.
Named UUID connections are removed only after worker-owned repositories and
queries have been released.

## SQLite configuration and migrations

Each connection enables and verifies foreign keys, sets a 5-second busy
timeout, requests WAL journal mode, and verifies `synchronous=FULL`. SQLite's
default WAL autocheckpoint remains in effect; there is no background checkpoint
worker. Initialization checks the runtime SQLite version, probes FTS5 with a
temporary virtual table, runs `quick_check(1)`, then applies migrations.
Unsupported WAL/foreign-key/durability configuration is a reported startup
error, not a silent fallback.

`schema_migrations` records stable, ordered migration names and UTC timestamps;
`PRAGMA user_version` is updated inside each migration transaction. Initial
schema definitions live in `src/metadata/migration_catalog.cpp`. Migration 2
adds configured library roots and many-to-many root/track ownership without
changing the M3 schema. A failed migration rolls back its DDL and history
entry. Repeated initialization skips applied migrations; a database with a
newer version is rejected without downgrade. Released migration identifiers
and definitions must not be changed.

## Schema

```mermaid
erDiagram
    ALBUM ||--o{ TRACK : contains
    TRACK ||--o{ TRACK_ARTIST : credited
    ARTIST ||--o{ TRACK_ARTIST : performs
    ALBUM ||--o{ ALBUM_ARTIST : credited
    ARTIST ||--o{ ALBUM_ARTIST : represents
    TRACK ||--o{ TRACK_GENRE : categorized
    GENRE ||--o{ TRACK_GENRE : names
    TRACK ||--o{ TRACK_ARTWORK : displays
    ALBUM ||--o{ ALBUM_ARTWORK : displays
    ARTWORK ||--o{ TRACK_ARTWORK : referenced
    ARTWORK ||--o{ ALBUM_ARTWORK : referenced
    LIBRARY_ROOT ||--o{ LIBRARY_ROOT_TRACK : owns
    TRACK ||--o{ LIBRARY_ROOT_TRACK : indexed_by
```

Tracks are unique by canonical absolute path. Unknown extracted values are SQL
`NULL`, not fabricated defaults; duration is stored in integer milliseconds.
Artist, album-artist, and genre relationships preserve source order and
multiple values. Album identity is the normalized, case-folded title, ordered
album artists, and release year; matching values reuse one album. Track artists
remain independent. Ordinary M3 extraction uses `MetadataMergePolicy::PreserveMissing`: incomplete
later extraction updates known file facts and non-empty metadata but does not
erase previously known metadata or artwork. A successful M4 re-extraction of a
changed file uses `ReplaceMissing`, so deleted tags, artist/genre relations, and
track artwork do not remain stale. An extraction failure never invokes that
replacement policy. Albums no longer referenced by any track are removed;
shared album artwork is retained when another track in the album still owns
artwork.

Relationship tables use explicit foreign keys and stable positions. Removing a
track deletes only its track relationships; referenced artists, albums,
genres, and artwork are retained. Artwork references cannot cascade-delete
shared assets. Indexes cover title, album lookup, metadata status, reverse
artist/genre/artwork lookups, and one-primary-artwork constraints.

## Metadata and artwork

TagLib 2.3.1 properties are converted to UTF-8/`QString`; supported containers
are detected from file contents, not extensions: FLAC, MP3, RIFF/RF64 WAV,
MP4/M4A (including AAC and ALAC), and Ogg Vorbis. Raw AAC/ADTS and other Ogg
codecs are not claimed as supported. WAV metadata is format-dependent; the
fixture verifies common fields, while album-artist/disc fields may be absent.
Missing tags are a successful partial or no-embedded-metadata result. Source
audio files are opened read-only and never saved.

Embedded pictures retain their TagLib type and description. A front-cover
picture is preferred as primary; otherwise the first extracted picture is used.
The store accepts decoded JPEG, PNG, and WebP images with a 20 MiB per-image
limit, 8,192-pixel edge limit, and 16-million-pixel limit. MIME type is checked
against decoded content. SHA-256 names deduplicate content; writes use
`QSaveFile`, and resolution rejects missing, symlinked, or hash-mismatched
assets. Images remain files rather than per-track database blobs.

## Library ownership and search

`library_roots` stores canonical absolute paths, scan generations, and the last
scan outcome. `library_root_tracks` associates one canonical track record with
every configured root that observed it. A generation becomes authoritative
only after full enumeration; failed, interrupted, and cancelled scans never
remove ownership records. Removing a root removes a track only after its last
root owner is gone and no remaining enabled root contains its path. Audio and
artwork files are never deleted.

The database manager probes FTS5 at runtime. When available, M4 creates a
versioned FTS5 index and SQLite triggers that keep it synchronized with track,
artist, album, and genre relationship changes. If FTS5 is unavailable or index
creation fails, search falls back to parameterized SQL `LIKE` queries. FTS
terms use Unicode tokenization and prefix matching; the fallback favors
portability over large-library search speed.

Artwork asset files remain content-addressed and are not automatically removed
when a track or album is deleted; this avoids deleting shared data. Orphan
cleanup remains a separate maintenance concern.
