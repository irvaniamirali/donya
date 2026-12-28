#include "donya/audio/audio_engine.h"

#include <QMetaObject>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <exception>
#include <span>
#include <utility>

#include <spdlog/spdlog.h>

namespace donya::audio {
namespace {

constexpr auto pcmBufferDuration = std::chrono::seconds(4);
constexpr auto fullBufferRetry = std::chrono::milliseconds(2);

AudioError stateError(const QString& operation)
{
    return {
        AudioErrorCode::InvalidPlaybackState,
        QStringLiteral("Cannot %1 in the current playback state.").arg(operation)
    };
}

} // namespace

AudioEngine::AudioEngine(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<PlaybackState>();
    qRegisterMetaType<AudioError>();
    progressTimer_.setInterval(100);
    connect(&progressTimer_, &QTimer::timeout, this, &AudioEngine::updateProgress);
    progressTimer_.start();
}

AudioEngine::~AudioEngine()
{
    stopDecoder();
    if (output_) {
        output_->stop();
    }
}

std::optional<AudioError> AudioEngine::load(const QString& filePath)
{
    if (filePath.trimmed().isEmpty()) {
        return AudioError{
            AudioErrorCode::InvalidFilePath,
            QStringLiteral("A media file path is required.")
        };
    }

    stopDecoder();
    if (output_) {
        output_->stop();
    }
    buffer_.reset();
    ++generation_;
    filePath_ = filePath;
    info_ = {};
    positionBaseMs_ = 0;
    lastReportedPositionMs_ = -1;
    setPosition(0);
    emit durationChanged(-1);
    pendingPlay_ = false;
    decoderFinished_.store(false, std::memory_order_release);

    AudioError outputError;
    output_ = std::make_unique<AudioOutput>();
    if (!output_->prepare(outputError)) {
        output_.reset();
        filePath_.clear();
        setState(PlaybackState::Error);
        emit errorOccurred(outputError);
        return outputError;
    }

    const QAudioFormat outputFormat = output_->format();
    const std::size_t bufferBytes = static_cast<std::size_t>(
        outputFormat.bytesPerFrame())
        * static_cast<std::size_t>(outputFormat.sampleRate())
        * static_cast<std::size_t>(pcmBufferDuration.count());
    buffer_ = std::make_shared<AudioBuffer>(bufferBytes);
    connect(output_.get(), &AudioOutput::stateChanged,
        this, [this](QtAudio::State state) {
            if (state != QtAudio::StoppedState || state_ != PlaybackState::Playing) {
                return;
            }
            if (output_->error() != QtAudio::NoError) {
                fail({
                    AudioErrorCode::AudioOutputFailed,
                    QStringLiteral("Audio output stopped unexpectedly (error %1).")
                        .arg(static_cast<int>(output_->error()))
                });
            } else {
                fail({
                    AudioErrorCode::AudioOutputFailed,
                    QStringLiteral("Audio output stopped before the media stream ended.")
                });
            }
        });
    connect(output_.get(), &AudioOutput::deviceLost, this, [this] {
        if (state_ == PlaybackState::Playing || state_ == PlaybackState::Paused) {
            fail({
                AudioErrorCode::AudioDeviceUnavailable,
                QStringLiteral("The active audio output device was disconnected.")
            });
        }
    });

    stateAfterLoad_ = PlaybackState::Ready;
    setState(PlaybackState::Loading);
    startDecoder(0);
    return std::nullopt;
}

std::optional<AudioError> AudioEngine::play()
{
    if (state_ == PlaybackState::Playing) {
        return std::nullopt;
    }
    if (state_ == PlaybackState::Loading) {
        pendingPlay_ = true;
        return std::nullopt;
    }
    if (state_ == PlaybackState::Ended) {
        pendingPlay_ = true;
        if (auto error = seek(0)) {
            pendingPlay_ = false;
            return error;
        }
        return std::nullopt;
    }
    if (state_ != PlaybackState::Ready) {
        return invalidStateError(QStringLiteral("play"));
    }

    if (auto error = startOutput()) {
        fail(*error);
        return error;
    }
    setState(PlaybackState::Playing);
    return std::nullopt;
}

std::optional<AudioError> AudioEngine::pause()
{
    if (state_ == PlaybackState::Paused) {
        return std::nullopt;
    }
    if (state_ == PlaybackState::Loading
        && (pendingPlay_ || stateAfterLoad_ == PlaybackState::Playing)) {
        pendingPlay_ = false;
        stateAfterLoad_ = PlaybackState::Ready;
        return std::nullopt;
    }
    if (state_ != PlaybackState::Playing || !output_) {
        return invalidStateError(QStringLiteral("pause"));
    }
    output_->pause();
    setState(PlaybackState::Paused);
    return std::nullopt;
}

std::optional<AudioError> AudioEngine::resume()
{
    if (state_ == PlaybackState::Playing) {
        return std::nullopt;
    }
    if (state_ != PlaybackState::Paused || !output_) {
        return invalidStateError(QStringLiteral("resume"));
    }
    output_->resume();
    setState(PlaybackState::Playing);
    return std::nullopt;
}

std::optional<AudioError> AudioEngine::stop()
{
    if (state_ == PlaybackState::Idle || state_ == PlaybackState::Stopped) {
        return std::nullopt;
    }
    ++generation_;
    stopDecoder();
    if (output_) {
        output_->stop();
        output_.reset();
    }
    buffer_.reset();
    filePath_.clear();
    info_ = {};
    positionBaseMs_ = 0;
    pendingPlay_ = false;
    decoderFinished_.store(false, std::memory_order_release);
    emit durationChanged(0);
    setPosition(0);
    setState(PlaybackState::Stopped);
    return std::nullopt;
}

std::optional<AudioError> AudioEngine::seek(qint64 positionMs)
{
    if (state_ != PlaybackState::Ready
        && state_ != PlaybackState::Playing
        && state_ != PlaybackState::Paused
        && state_ != PlaybackState::Ended) {
        return invalidStateError(QStringLiteral("seek"));
    }
    if (positionMs < 0 || (info_.durationMs >= 0 && positionMs > info_.durationMs)) {
        return AudioError{
            AudioErrorCode::InvalidSeekRequest,
            QStringLiteral("The requested playback position is outside the media duration.")
        };
    }

    const PlaybackState previousState = state_;
    ++generation_;
    stopDecoder();
    if (output_) {
        output_->stop();
    }
    buffer_->clear();
    decoderFinished_.store(false, std::memory_order_release);
    positionBaseMs_ = positionMs;
    setPosition(positionMs);

    if (info_.durationMs >= 0 && positionMs == info_.durationMs) {
        decoderFinished_.store(true, std::memory_order_release);
        setState(PlaybackState::Ended);
        return std::nullopt;
    }

    stateAfterLoad_ = previousState == PlaybackState::Playing
            || previousState == PlaybackState::Paused
        ? previousState
        : PlaybackState::Ready;
    setState(PlaybackState::Loading);
    startDecoder(positionMs);
    return std::nullopt;
}

std::optional<AudioError> AudioEngine::setVolume(qreal volume)
{
    if (!std::isfinite(volume) || volume < 0.0 || volume > 1.0) {
        return AudioError{
            AudioErrorCode::InvalidVolume,
            QStringLiteral("Volume must be a finite value between 0 and 1.")
        };
    }
    volume_ = volume;
    if (output_) {
        output_->setVolume(volume_);
    }
    return std::nullopt;
}

PlaybackState AudioEngine::state() const
{
    return state_;
}

qint64 AudioEngine::positionMs() const
{
    if (state_ == PlaybackState::Ended) {
        return info_.durationMs >= 0 ? info_.durationMs : positionBaseMs_;
    }
    if (!output_ || (state_ != PlaybackState::Playing && state_ != PlaybackState::Paused)) {
        return positionBaseMs_;
    }
    const qint64 elapsedMs = output_->processedUSecs() / 1000;
    const qint64 position = positionBaseMs_ + elapsedMs;
    return info_.durationMs >= 0 ? std::min(position, info_.durationMs) : position;
}

qint64 AudioEngine::durationMs() const
{
    return info_.durationMs;
}

qreal AudioEngine::volume() const
{
    return volume_;
}

AudioInfo AudioEngine::info() const
{
    return info_;
}

void AudioEngine::startDecoder(qint64 seekPositionMs)
{
    const quint64 generation = generation_;
    const QString filePath = filePath_;
    const QAudioFormat outputFormat = output_->format();
    const auto buffer = buffer_;
    cancelled_.store(false, std::memory_order_release);
    decoderFinished_.store(false, std::memory_order_release);

    decoderThread_ = std::jthread(
        [this, generation, filePath, outputFormat, buffer, seekPositionMs] {
            AudioDecoder decoder;
            AudioInfo decodedInfo;
            AudioError error;
            if (!decoder.open(filePath, outputFormat, decodedInfo, error)) {
                QMetaObject::invokeMethod(this, [this, generation, error] {
                    decoderFailed(generation, error);
                }, Qt::QueuedConnection);
                return;
            }
            if (seekPositionMs > 0 && !decoder.seek(seekPositionMs, error)) {
                QMetaObject::invokeMethod(this, [this, generation, error] {
                    decoderFailed(generation, error);
                }, Qt::QueuedConnection);
                return;
            }

            QMetaObject::invokeMethod(this, [this, generation, decodedInfo] {
                decoderOpened(generation, decodedInfo);
            }, Qt::QueuedConnection);

            const bool completed = decoder.decode(
                cancelled_,
                [this, buffer](std::span<const std::byte> pcm) {
                    std::size_t offset = 0;
                    while (offset < pcm.size()
                        && !cancelled_.load(std::memory_order_acquire)) {
                        const std::size_t written = buffer->write(pcm.subspan(offset));
                        offset += written;
                        if (written == 0) {
                            std::this_thread::sleep_for(fullBufferRetry);
                        }
                    }
                    return offset == pcm.size();
                },
                error);
            if (cancelled_.load(std::memory_order_acquire)) {
                return;
            }
            if (!completed) {
                QMetaObject::invokeMethod(this, [this, generation, error] {
                    decoderFailed(generation, error);
                }, Qt::QueuedConnection);
                return;
            }

            decoderFinished_.store(true, std::memory_order_release);
        });
}

void AudioEngine::stopDecoder()
{
    cancelled_.store(true, std::memory_order_release);
    if (decoderThread_.joinable()) {
        decoderThread_.join();
    }
}

void AudioEngine::setState(PlaybackState state)
{
    if (state_ == state) {
        return;
    }
    state_ = state;
    emit stateChanged(state_);
}

void AudioEngine::setPosition(qint64 position)
{
    position = std::max<qint64>(position, 0);
    if (position == lastReportedPositionMs_) {
        return;
    }
    lastReportedPositionMs_ = position;
    emit positionChanged(position);
}

void AudioEngine::updateProgress()
{
    if (state_ == PlaybackState::Playing || state_ == PlaybackState::Paused) {
        setPosition(positionMs());
    }
    if (state_ == PlaybackState::Playing
        && decoderFinished_.load(std::memory_order_acquire)
        && buffer_ && buffer_->available() == 0
        && output_ && output_->state() == QtAudio::IdleState) {
        const qint64 finalPosition = info_.durationMs >= 0
            ? info_.durationMs
            : positionMs();
        output_->stop();
        positionBaseMs_ = finalPosition;
        setPosition(positionBaseMs_);
        setState(PlaybackState::Ended);
    }
}

void AudioEngine::decoderOpened(quint64 generation, const AudioInfo& info)
{
    if (generation != generation_ || state_ != PlaybackState::Loading) {
        return;
    }
    info_ = info;
    emit durationChanged(info_.durationMs);
    if (pendingPlay_ || stateAfterLoad_ == PlaybackState::Playing) {
        pendingPlay_ = false;
        if (auto error = startOutput()) {
            fail(*error);
            return;
        }
        setState(PlaybackState::Playing);
    } else if (stateAfterLoad_ == PlaybackState::Paused) {
        if (auto error = startOutput()) {
            fail(*error);
            return;
        }
        output_->pause();
        setState(PlaybackState::Paused);
    } else {
        setState(PlaybackState::Ready);
    }
}

void AudioEngine::decoderFailed(quint64 generation, const AudioError& error)
{
    if (generation == generation_) {
        fail(error);
    }
}

void AudioEngine::fail(const AudioError& error)
{
    spdlog::warn(
        "Audio engine failure code={} ffmpeg={}",
        errorCodeName(error.code).toStdString(),
        error.ffmpegErrorCode);
    stopDecoder();
    if (output_) {
        output_->stop();
    }
    decoderFinished_.store(false, std::memory_order_release);
    setState(PlaybackState::Error);
    emit errorOccurred(error);
}

std::optional<AudioError> AudioEngine::startOutput()
{
    if (!output_) {
        return AudioError{
            AudioErrorCode::AudioOutputFailed,
            QStringLiteral("Audio output is not available for the loaded media.")
        };
    }
    AudioError error;
    if (!buffer_ || !output_->start(*buffer_, volume_, error)) {
        return error;
    }
    return std::nullopt;
}

std::optional<AudioError> AudioEngine::invalidStateError(const QString& operation) const
{
    return stateError(operation);
}

} // namespace donya::audio
