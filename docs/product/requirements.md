# Functional and Quality Requirements

## Functional requirements

- Select and maintain local music directories.
- Scan supported media, extract metadata, and build a local index.
- Browse tracks, albums, and artists.
- Search the library quickly.
- Create, edit, and remove playlists.
- Maintain a playback queue and playback state.
- Play, pause, seek, set volume, shuffle, repeat, and skip tracks.
- Display and cache artwork.
- Handle missing, changed, corrupted, or unsupported files.
- Synchronize library and playback state across backend services and UI.

## Quality requirements

- The UI thread must remain responsive during scans and database work.
- Background operations must support cancellation and shutdown.
- Startup, scan, search, artwork, and database operations must be measurable.
- Database updates must be transactional and migration-controlled.
- Playback state must be recoverable after controlled restarts.
- Errors must be represented consistently at the bridge and UI boundaries.
- Large libraries of 50,000–100,000 tracks are a design target, not a verified benchmark.

## Availability and offline behavior

Core playback and library management must work offline. No feature may require a network service to perform its primary function.
