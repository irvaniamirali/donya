# ADR-0006: FFmpeg for Media Decoding

- **Status:** Proposed

## Context
Local audio decoding and format conversion require a robust media framework.

## Decision
Use FFmpeg (`libavformat`, `libavcodec`, `libswresample`, and `libavutil`) for probing, demuxing, decoding, and conversion.

## Alternatives
Qt Multimedia may be evaluated for output but is not the decoding framework.

## Consequences
FFmpeg build flags and codec licensing affect distributed binaries.

## Limitations
Codec support depends on the final FFmpeg build configuration. Audio output remains a separately evaluated adapter.
