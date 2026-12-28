# Feature Scope

## Core

| Area | Expected behavior |
|---|---|
| Library | Directory selection, scan, reconciliation, missing-file handling |
| Metadata | Track tags, artist, album, artwork, and supported field updates |
| Browsing | Track, album, artist, and playlist views |
| Search | Fast text search across indexed metadata |
| Playback | Queue, seek, volume, shuffle, repeat, pause, resume |
| Playlists | Create, edit, reorder, remove, and persist playlists |
| Settings | Library directories and playback/library preferences |

## Background operations

Scanning, metadata extraction, artwork processing, database writes, and file reconciliation run outside the UI thread. Operations expose progress and cancellation when practical.

## Deferred UX

Advanced visualizations, extensions, remote devices, and social or cloud features are not baseline requirements and need a separate approval.
