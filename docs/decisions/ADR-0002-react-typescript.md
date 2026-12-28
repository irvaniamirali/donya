# ADR-0002: React and TypeScript Frontend

- **Status:** Proposed

## Context
The UI is hosted in a native Qt web runtime and needs typed component and state boundaries.

## Decision
Use React and TypeScript for the presentation layer.

## Alternatives
Qt Widgets and QML were not selected as the primary frontend. No unrelated UI framework is approved.

## Consequences
Bridge contracts require typed TypeScript models and deliberate state synchronization.

## Limitations
React state is not the source of truth for durable library or playback state.
