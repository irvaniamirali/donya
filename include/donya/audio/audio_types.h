#pragma once

#include <QAudioFormat>
#include <QString>

#include <optional>

namespace donya::audio {

enum class PlaybackState {
    Idle,
    Loading,
    Ready,
    Playing,
    Paused,
    Stopped,
    Ended,
    Error
};

enum class AudioErrorCode {
    InvalidFilePath,
    FileNotFound,
    FileAccessDenied,
    UnsupportedContainer,
    UnsupportedCodec,
    MissingAudioStream,
    DecoderInitializationFailed,
    DemuxingFailed,
    DecodingFailed,
    ResamplingFailed,
    AudioDeviceUnavailable,
    UnsupportedOutputFormat,
    AudioOutputFailed,
    InvalidSeekRequest,
    InvalidVolume,
    WorkerCancelled,
    InvalidPlaybackState,
    InternalError
};

struct AudioError {
    AudioErrorCode code = AudioErrorCode::InternalError;
    QString message;
    int ffmpegErrorCode = 0;
};

struct AudioInfo {
    qint64 durationMs = -1;
    int sampleRate = 0;
    int channels = 0;
    QString codecName;
    QAudioFormat outputFormat;
};

[[nodiscard]] QString errorCodeName(AudioErrorCode code);
[[nodiscard]] QString playbackStateName(PlaybackState state);

} // namespace donya::audio

Q_DECLARE_METATYPE(donya::audio::PlaybackState)
Q_DECLARE_METATYPE(donya::audio::AudioError)
