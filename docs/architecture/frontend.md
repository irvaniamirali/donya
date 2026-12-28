# Frontend Architecture

The frontend uses React and TypeScript inside Qt WebEngine. Liquid Glass is the component library for the UI.

## Boundaries

- Render application state supplied by C++.
- Translate user actions into bridge commands.
- Keep transient UI state locally and persist durable state through the backend.
- Subscribe to backend events for playback, progress, scanning, and errors.
- Never import or call native filesystem, database, or audio APIs.

## State model

UI state should be separated into:

1. **Server state**: tracks, albums, playlists, library sources.
2. **Playback state**: current track, position, queue, play mode.
3. **Transient state**: dialogs, selections, layout, pending actions.

The bridge is the source of truth for durable application state and playback state. React state may cache responses but must reconcile them on updates.
