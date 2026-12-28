# Frontend Architecture

The frontend uses React 19 and strict TypeScript inside Qt WebEngine. Vite builds the app with Tailwind CSS v4; the official MIT Liquid Glass `GlassButton` source is copied into `src/components/liquid-glass` using its registry installer and is kept verbatim.

## Boundaries

- Render application state supplied by C++.
- Translate user actions into bridge commands.
- Keep transient UI state locally and persist durable state through the backend.
- Subscribe to backend events for status and notifications.
- Never import or call native filesystem, database, or audio APIs.

The `@/` alias resolves to `src/` in both TypeScript and Vite. WebGL2-capable WebEngine uses the GlassButton effect; the upstream component supplies a CSS fallback when WebGL2 is unavailable. The page also respects reduced-motion preferences.

TypeScript strict mode is enabled. `noUncheckedIndexedAccess` remains disabled because it produces errors in the upstream component's verbatim implementation; the option can be reconsidered when the component source supports it.

The development server binds only to `127.0.0.1:5173`. Production frontend files are embedded as Qt resources and use relative asset URLs.

## State model

UI state should be separated into:

1. **Server state**: tracks, albums, playlists, library sources.
2. **Playback state**: current track, position, queue, play mode.
3. **Transient state**: dialogs, selections, layout, pending actions.

The bridge is the source of truth for durable application state and playback
state. React state may cache responses but must reconcile them on updates.

## M4 library surface

The current frontend provides a focused library view: native directory
selection, root removal, scan/cancel controls, scan counters, library
statistics, and search results. The backend returns canonical paths and
metadata; the React application never enumerates or opens local files. All
actions use the existing typed `BridgeClient` and version-1 WebChannel
envelopes. Search and root listing return an immediate accepted response
followed by a correlated, session-scoped event.

The view uses the installed `GlassButton` for actions and the existing
translucent panel styles. No copied Liquid Glass source or shader is modified.
