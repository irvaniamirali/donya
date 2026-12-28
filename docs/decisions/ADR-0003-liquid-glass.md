# ADR-0003: Liquid Glass UI Components

- **Status:** Accepted

## Context
The UI requires one consistent component library.

## Decision
Use the official Liquid Glass component library wherever applicable. M1 copies the GlassButton registry source verbatim; the upstream registry declares MIT and the notice is retained beside the copied component.

Documentation: https://liquidglass.onemorethink.dev/docs

## Alternatives
A separate visual design system or unrelated component framework will not be introduced.

## Consequences
Dependencies and compatibility are documented. The M1 component requires React 19, Tailwind CSS v4, and UI SDK `0.1.0-beta.13`.

## Limitations
WebGL2 is used where available; the component's CSS fallback is retained for environments without it.
