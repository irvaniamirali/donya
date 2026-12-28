# Music Library

M4 indexes local audio files without moving or modifying the source files. The
React library view uses the existing versioned WebChannel bridge; native Qt
code owns path selection, enumeration, probing, metadata extraction, and SQL.

## Components and ownership

- `MusicLibraryService` validates bridge commands and delegates asynchronous
  work.
- `LibraryWorker` owns its `QThread`, `QFileSystemWatcher`, and
  thread-affine `DatabaseManager` connection. It traverses roots incrementally
  with `QDirListing`, probes candidates with M2's `AudioDecoder`, and reuses
  M3's `MetadataExtractor`, `ArtworkStore`, and `TrackRepository`.
- `LibraryRepository` persists roots, scan generations, root-to-track
  ownership, statistics, and search.
- One track row is keyed by its normalized absolute path. A separate
  many-to-many ownership table lets overlapping roots refer to the same track.
  Removing a root removes only its ownership; a track is removed when no
  remaining root association owns it. Audio and artwork files are never
  deleted by root removal.

The worker serializes its own scan and database operations rather than
submitting one task per discovered file. M3's metadata worker remains a
separate SQL connection owner; SQLite WAL and the configured busy timeout
coordinate writes.

## Reconciliation guarantees

A scan starts a new generation for the root and records each discovered,
accepted file as observed. Existing ownership is not removed while traversal
is in progress. Only a completed traversal with no root-level enumeration
failure performs missing-file cleanup. Cancellation, shutdown, an unavailable
root, or an incomplete traversal preserves previous ownership and records an
interrupted/failed status. Previously committed tracks remain valid after
restart.

New and changed files are checked for a stable size and modification time
before probing and extraction. A failed extraction does not establish that the
old metadata is invalid. File rows and ownership are persisted through the M3
repositories and the generation-aware library repository. The size/mtime
snapshot avoids routine content hashing but cannot detect a rewrite that
preserves both values; a later explicit reconciliation is the recovery path.

Removing a root first removes its watcher and persistent configuration, then
reconciles track ownership. It does not delete media or artwork. A removed
file is therefore removed from the indexed library, not from disk.

## Discovery and monitoring policy

Traversal includes hidden user content except known operating-system metadata
directories. Symbolic links and directory symlinks are not followed, avoiding
cycles, duplicate paths, and traversal outside the selected root. A cheap
extension/signature filter narrows candidates; M2's FFmpeg probe must find an
audio stream before M3 metadata extraction is attempted. Actual metadata
support remains limited by the installed TagLib build: FLAC, MP3, WAV,
MP4/M4A (including AAC/ALAC), and Ogg Vorbis. Raw AAC/ADTS and arbitrary Ogg
codecs are not promised.

Watcher notifications are debounced hints, not a change log. At most 512
directories per root are watched; a periodic full reconciliation repairs
missed notifications and watcher loss. Scan progress is indeterminate while
the total number of entries is unknown.

## Search

Search uses the repository's runtime-probed FTS5 index and synchronization
triggers when available. If FTS5 cannot be created, the repository uses bound
SQLite `LIKE` predicates. Search terms are parameters, not SQL fragments.

## Limitations

- The initial snapshot compares normalized path, file size, and modification
  time rather than hashing audio contents.
- File stability checks are bounded and cannot guarantee that another process
  will not modify a file immediately afterward.
- Directory watch limits vary by platform; periodic reconciliation is required
  for eventual consistency.
- Full-content checksums, identity-based rename detection, playlists, and
  automatic migration of a renamed root are outside M4.

The vcpkg FFmpeg manifest disables default features and selects only the
required `avcodec`, `avformat`, and `swresample` features (plus core `avutil`).
The `gpl`, `version3`, and `nonfree` features are not selected. This dependency
configuration is separate from any system FFmpeg executable; final binary
licensing and distribution obligations still require review.
