# ADR-0006: FFmpeg for Media Decoding

- **Status:** Accepted

## Context
Local audio decoding and format conversion require a robust media framework.

## Decision
Use FFmpeg (`libavformat`, `libavcodec`, `libswresample`, and `libavutil`) for probing, demuxing, decoding, and conversion. Obtain it through vcpkg with only the required decoder/demuxer/resampler features and without the `gpl` or `nonfree` features. Use shared libraries for the current macOS development triplet.

## Alternatives
Qt Multimedia may be evaluated for output but is not the decoding framework.

## Consequences
FFmpeg build flags and codec licensing affect distributed binaries. The pinned vcpkg port build reports LGPL 2.1-or-later. Distribution still requires preserving the corresponding source and notices and a separate compliance review.

## Limitations
Codec support depends on the final FFmpeg build configuration. Qt Multimedia `QAudioSink` supplies PCM output; its QIODevice-based interface keeps output separate from FFmpeg decoding.
