# ADR-0007: TagLib Metadata Library

- **Status:** Proposed

## Context
Metadata reading and writing must be independent of media decoding.

## Decision
Use TagLib for supported audio metadata.

## Alternatives
No metadata implementation will be coupled directly to FFmpeg.

## Consequences
TagLib must be built consistently across platforms and tested against supported formats.

## Limitations
Format support and write behavior require format-specific verification.
