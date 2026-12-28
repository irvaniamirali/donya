# Audio test fixtures

The committed audio fixtures are short synthetic 997 Hz sine tones generated
from an FFmpeg `lavfi` source. They contain no sourced recordings or
copyrighted music and are dedicated to the public domain (CC0 1.0).

Regenerate them with FFmpeg 9.1 or later and the `libmp3lame` encoder enabled:

```sh
sh tests/audio/generate-fixtures.sh
```

The generator writes a 250 ms, 44.1 kHz stereo tone as PCM WAV, FLAC, MP3,
AAC-in-M4A, ALAC-in-M4A, and Ogg Vorbis. The decoder tests use these fixtures
to validate actual content probing and non-empty converted PCM; they do not
need an audio device.
