# ADR-0007: TagLib Metadata Library

- **Status:** Accepted

## Context
Metadata reading and writing must be independent of media decoding.

## Decision
Use vcpkg TagLib 2.3.1 for read-only metadata and embedded-picture extraction.
Select format-specific TagLib readers after bounded content sniffing rather
than trusting filename extensions. Convert TagLib values into UTF-8/Qt
application types at the extraction boundary. Never save tags to source media.

## Alternatives
No metadata implementation will be coupled directly to FFmpeg.

## Consequences
TagLib must be built consistently across platforms and tested against supported
formats. The manifest license expression is `LGPL-2.1-only OR MPL-1.1`.
Metadata extraction supports FLAC, MP3, RIFF/RF64 WAV, MP4/M4A (AAC and ALAC),
and Ogg Vorbis. Raw AAC/ADTS is not a supported metadata container. WAV tag
availability is format-dependent; TagLib's actual `PropertyMap` values are
preserved when present. Artwork bytes are decoded and validated independently
before managed storage.

## Limitations
There is no tag-writing support. Other Ogg codecs, raw AAC/ADTS, and containers
outside the explicitly recognized signatures are not claimed. Artwork storage
accepts validated JPEG, PNG, and WebP content only.
