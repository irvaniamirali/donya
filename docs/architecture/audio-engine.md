# Audio Engine

The audio subsystem is a native service. It has no WebEngine, React, library,
or database dependency. `AudioService` validates the versioned bridge request
and translates engine events; `AudioEngine` owns playback state and coordinates
the decoder, PCM buffer, and output.

```mermaid
flowchart LR
    FE[Local audio file] --> DEMUX[libavformat]
    DEMUX --> PACKETS[Encoded AVPackets]
    PACKETS --> DECODE[libavcodec]
    DECODE --> FRAMES[Decoded AVFrames]
    FRAMES --> RESAMPLE[libswresample]
    RESAMPLE --> PCM[Packed interleaved PCM]
    PCM --> RING[4-second bounded SPSC ring]
    RING --> QIO[QIODevice pull source]
    QIO --> SINK[QAudioSink Qt 6.12]
    SINK --> DEVICE[System audio output]
```

## Components and ownership

- `AudioEngine` is the public control facade. Its methods run on its owning Qt
  thread. The engine owns the current bounded buffer, `AudioOutput`, and one
  joinable `std::jthread`.
- The decoder worker owns one `AudioDecoder` and all of its FFmpeg objects.
  Opening, probing, demuxing, decoding, resampling, and seeking happen off the
  UI thread. The worker reports immutable metadata and errors through queued
  invocations.
- `AudioDecoder` selects the best audio stream by media content, decodes with
  FFmpeg's send/receive API, and converts each frame into the selected output
  format. FFmpeg resources use custom-deleter `unique_ptr`s.
- `AudioBuffer` is a fixed-capacity SPSC byte ring. The decoder worker is its
  only producer; Qt's `QIODevice` pull side is its only consumer. Acquire/release
  index publication protects the data. A full ring throttles only the worker;
  reads never wait, allocate, or log. The ring is cleared only after stopping
  output and joining the producer.
- `AudioOutput` selects the default output device (or the first available
  device), validates the preferred format, and falls back to supported
  mono/stereo PCM formats at 48, 44.1, or 32 kHz. Device removal is observed
  through `QMediaDevices::audioOutputsChanged`.

The normalized format is packed, interleaved, native-endian PCM using the
selected device's supported `QAudioFormat` sample type (unsigned 8-bit, signed
16/32-bit, or float). FFmpeg's `AVChannelLayout` and `libswresample` perform
sample format, rate, and channel conversion. Output frame sizes come from
`QAudioFormat::bytesPerFrame()`.

## Qt output choice and real-time behavior

Qt's QIODevice-based `QAudioSink::start(QIODevice*)` interface is used instead
of the callback API. In Qt 6.12 this interface is intended for the application
thread and Qt uses its own bounded, wait-free ring buffer to transfer audio to
the device thread (250 ms by default). This avoids running application logic
inside a soft-real-time callback. The custom `readData()` only consumes bytes
from the SPSC ring; on temporary starvation it returns the available byte count
(including zero), allowing Qt to output silence and resume when data arrives.
The decoder never runs on the UI or audio device thread.

The application ring holds four seconds of the selected PCM format. Decoding
waits in short intervals when it is full and checks cancellation each time.
Pause suspends the sink; decoding may fill the bounded ring and then waits.
Volume is per-stream and clamped to Qt's 0.0–1.0 range.

## Lifecycle and state transitions

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Loading: load
    Stopped --> Loading: load
    Ended --> Loading: load / seek
    Error --> Loading: load
    Loading --> Ready: probe succeeded
    Loading --> Playing: queued play / resumed seek
    Loading --> Paused: paused seek
    Loading --> Error: probe, decode, or output error
    Ready --> Playing: play
    Playing --> Paused: pause
    Paused --> Playing: resume
    Playing --> Ended: decoder and output drained
    Ready --> Stopped: stop
    Playing --> Stopped: stop
    Paused --> Stopped: stop
    Loading --> Stopped: stop
    Playing --> Loading: seek
    Paused --> Loading: seek
    Ready --> Loading: seek
    Ended --> Loading: seek before end
```

`load()` replaces the prior track and asynchronously probes/decodes it. Calling
`play()` while loading queues playback. `play()` at end restarts from zero.
`stop()` cancels and joins the worker, stops Qt output, clears PCM, releases
track resources, and reports position zero. Repeated play/pause/resume/stop
calls are idempotent where meaningful; invalid transitions return typed errors.

Seeking stops Qt output before cancelling and joining the current worker. The
ring is then cleared, a fresh decoder opens the same file, and
`avformat_seek_file()` seeks in the selected stream's time base. FFmpeg's
demuxer and decoder buffers are flushed before decoding resumes. This prevents
pre-seek PCM from reaching the next output stream. The requested position is
the new playback base; output progress is measured from
`QAudioSink::processedUSecs()` relative to that base. It is the amount of audio
Qt reports processed, not a claim about exact speaker latency. Unknown duration
is represented as `-1`.

Shutdown and track replacement request cancellation and join the worker before
releasing the buffer or output. The worker's full-buffer wait is bounded to a
2 ms retry interval; no detached threads are used.

## Errors and bridge

`AudioError` distinguishes file/path, container, codec, stream, decoder,
demuxer, resampler, device, output, seek, volume, and state failures. FFmpeg's
integer error code is retained for diagnostics and translated with
`av_strerror()`. The WebChannel exposes only stable error codes and safe
messages, never FFmpeg pointers or internal objects.

Commands are `audio.load`, `audio.play`, `audio.pause`, `audio.resume`,
`audio.stop`, `audio.seek`, `audio.setVolume`, and `audio.getState`. State,
position, duration, and error notifications use the existing versioned
WebChannel event envelope. `audio.load` accepts an absolute local path; probing
and decoding remain off the bridge/UI thread.

## Dependencies and licensing

The pinned vcpkg baseline provides FFmpeg 9.1. The manifest disables default
features and enables only `avcodec`, `avformat`, and `swresample` (with the
required `avutil` core). Neither `gpl` nor `nonfree` is selected, and the port
does not enable optional external codec libraries. The application does not
link the machine's Homebrew FFmpeg: its observed build enables `--enable-gpl`
and `--enable-version3`. The Homebrew headers and libraries are not evidence of
an acceptable distribution build.

The development triplet is vcpkg's pinned `arm64-osx-dynamic` community
triplet. The actual port build disabled static FFmpeg libraries, enabled shared
libraries, and reported `LGPL version 2.1 or later`; neither
`--enable-gpl` nor `--enable-nonfree` was passed. The vcpkg port derives its
license from the configure output and fails packaging if it cannot identify
it. LGPL compliance still requires distribution-specific review, including
corresponding FFmpeg source, notices, and third-party dependencies. This
documentation is not legal advice.

## Build and tests

See [build instructions](../development/build.md) and
[audio tests](../development/testing.md). Decoder and buffer tests do not
require an audio device. Playback-device testing requires a functioning Qt
Multimedia output backend.

## Known limitations

- No gapless playback, crossfade, DSP, metadata extraction, or playlist support.
- Device loss is reported; automatic migration to another output device is not
  implemented.
- The position follows Qt's processed-audio clock and can differ from physical
  output latency.
- Codec availability is determined by the selected FFmpeg build, not filename
  extensions. The pinned LGPL configuration is the supported build.
