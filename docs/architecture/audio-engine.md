# Audio Engine

FFmpeg is responsible for media probing and decoding. The final audio output device is isolated from decoding.

```mermaid
flowchart LR
    FILE[Media File] --> DEMUX[libavformat Demux]
    DEMUX --> CODEC[libavcodec Decode]
    CODEC --> CONVERT[libswresample Convert]
    CONVERT --> BUFFER[Audio PCM Queue]
    BUFFER --> OUTPUT[Isolated Output Adapter]
    OUTPUT --> DEVICE[System Audio Device]
```

## Initial boundary

The output layer will be evaluated separately. Qt Multimedia or `QAudioSink` is the initial candidate. The interface must expose play, pause, stop, seek, volume, format configuration, and latency/error callbacks without exposing FFmpeg internals.

## Reliability

- Decode work is separate from the real-time output callback.
- Corrupted streams and unsupported formats return typed errors.
- The playback state is reconciled after seek, device loss, and decode failure.
- Gapless playback is investigated after basic stable playback exists.

## Real-time constraints

The audio callback must avoid filesystem and database access, dynamic allocation, long-held locks, and blocking logging. Queued data and state synchronization are used outside the callback.
