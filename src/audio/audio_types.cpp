#include "donya/audio/audio_types.h"

namespace donya::audio {

QString errorCodeName(AudioErrorCode code)
{
    switch (code) {
    case AudioErrorCode::InvalidFilePath: return QStringLiteral("INVALID_FILE_PATH");
    case AudioErrorCode::FileNotFound: return QStringLiteral("FILE_NOT_FOUND");
    case AudioErrorCode::FileAccessDenied: return QStringLiteral("FILE_ACCESS_DENIED");
    case AudioErrorCode::UnsupportedContainer: return QStringLiteral("UNSUPPORTED_CONTAINER");
    case AudioErrorCode::UnsupportedCodec: return QStringLiteral("UNSUPPORTED_CODEC");
    case AudioErrorCode::MissingAudioStream: return QStringLiteral("MISSING_AUDIO_STREAM");
    case AudioErrorCode::DecoderInitializationFailed: return QStringLiteral("DECODER_INITIALIZATION_FAILED");
    case AudioErrorCode::DemuxingFailed: return QStringLiteral("DEMUXING_FAILED");
    case AudioErrorCode::DecodingFailed: return QStringLiteral("DECODING_FAILED");
    case AudioErrorCode::ResamplingFailed: return QStringLiteral("RESAMPLING_FAILED");
    case AudioErrorCode::AudioDeviceUnavailable: return QStringLiteral("AUDIO_DEVICE_UNAVAILABLE");
    case AudioErrorCode::UnsupportedOutputFormat: return QStringLiteral("UNSUPPORTED_OUTPUT_FORMAT");
    case AudioErrorCode::AudioOutputFailed: return QStringLiteral("AUDIO_OUTPUT_FAILED");
    case AudioErrorCode::InvalidSeekRequest: return QStringLiteral("INVALID_SEEK_REQUEST");
    case AudioErrorCode::InvalidVolume: return QStringLiteral("INVALID_VOLUME");
    case AudioErrorCode::WorkerCancelled: return QStringLiteral("WORKER_CANCELLED");
    case AudioErrorCode::InvalidPlaybackState: return QStringLiteral("INVALID_PLAYBACK_STATE");
    case AudioErrorCode::InternalError: return QStringLiteral("INTERNAL_ERROR");
    }
    return QStringLiteral("INTERNAL_ERROR");
}

QString playbackStateName(PlaybackState state)
{
    switch (state) {
    case PlaybackState::Idle: return QStringLiteral("idle");
    case PlaybackState::Loading: return QStringLiteral("loading");
    case PlaybackState::Ready: return QStringLiteral("ready");
    case PlaybackState::Playing: return QStringLiteral("playing");
    case PlaybackState::Paused: return QStringLiteral("paused");
    case PlaybackState::Stopped: return QStringLiteral("stopped");
    case PlaybackState::Ended: return QStringLiteral("ended");
    case PlaybackState::Error: return QStringLiteral("error");
    }
    return QStringLiteral("error");
}

} // namespace donya::audio
