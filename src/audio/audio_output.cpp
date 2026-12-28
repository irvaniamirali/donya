#include "donya/audio/audio_output.h"

#include <QAudioFormat>

#include <algorithm>
#include <cstddef>
#include <span>

namespace donya::audio {

class AudioOutput::PcmDevice final : public QIODevice {
public:
    explicit PcmDevice(AudioBuffer& buffer)
        : buffer_(buffer)
    {
        open(QIODevice::ReadOnly);
    }

    [[nodiscard]] qint64 bytesAvailable() const override
    {
        return static_cast<qint64>(buffer_.available()) + QIODevice::bytesAvailable();
    }

    [[nodiscard]] bool isSequential() const override
    {
        return true;
    }

protected:
    qint64 readData(char* data, qint64 maxSize) override
    {
        if (maxSize <= 0) {
            return 0;
        }
        return static_cast<qint64>(buffer_.read(std::span<std::byte>(
            reinterpret_cast<std::byte*>(data), static_cast<std::size_t>(maxSize))));
    }

    qint64 writeData(const char*, qint64) override
    {
        return -1;
    }

private:
    AudioBuffer& buffer_;
};

AudioOutput::AudioOutput(QObject* parent)
    : QObject(parent)
{
    connect(&mediaDevices_, &QMediaDevices::audioOutputsChanged, this, [this] {
        const QList<QAudioDevice> devices = QMediaDevices::audioOutputs();
        const bool stillAvailable = std::any_of(
            devices.cbegin(), devices.cend(), [this](const QAudioDevice& available) {
                return available.id() == device_.id();
            });
        if (sink_ && !stillAvailable) {
            emit deviceLost();
        }
    });
}

AudioOutput::~AudioOutput()
{
    stop();
}

bool AudioOutput::selectDeviceAndFormat(AudioError& error)
{
    device_ = QMediaDevices::defaultAudioOutput();
    if (device_.isNull()) {
        const QList<QAudioDevice> devices = QMediaDevices::audioOutputs();
        if (!devices.isEmpty()) {
            device_ = devices.constFirst();
        }
    }
    if (device_.isNull()) {
        error = {
            AudioErrorCode::AudioDeviceUnavailable,
            QStringLiteral("No audio output device is available.")
        };
        return false;
    }

    const QAudioFormat preferred = device_.preferredFormat();
    if (preferred.isValid() && device_.isFormatSupported(preferred)) {
        format_ = preferred;
        return true;
    }

    const QAudioFormat::SampleFormat sampleFormats[] = {
        QAudioFormat::Float,
        QAudioFormat::Int16,
        QAudioFormat::Int32,
        QAudioFormat::UInt8
    };
    const int sampleRates[] = {48'000, 44'100, 32'000};
    const int channelCounts[] = {2, 1};
    for (const int sampleRate : sampleRates) {
        for (const int channelCount : channelCounts) {
            for (const auto sampleFormat : sampleFormats) {
                QAudioFormat candidate;
                candidate.setSampleRate(sampleRate);
                candidate.setChannelCount(channelCount);
                candidate.setSampleFormat(sampleFormat);
                if (device_.isFormatSupported(candidate)) {
                    format_ = candidate;
                    return true;
                }
            }
        }
    }

    error = {
        AudioErrorCode::UnsupportedOutputFormat,
        QStringLiteral("The selected audio device does not support a usable PCM format.")
    };
    return false;
}

bool AudioOutput::prepare(AudioError& error)
{
    return selectDeviceAndFormat(error);
}

bool AudioOutput::start(AudioBuffer& buffer, qreal volume, AudioError& error)
{
    stop();
    if ((!format_.isValid() || device_.isNull()) && !prepare(error)) {
        return false;
    }

    buffer_ = &buffer;
    pcmDevice_ = std::make_unique<PcmDevice>(*buffer_);
    sink_ = std::make_unique<QAudioSink>(device_, format_);
    if (sink_->isNull()) {
        error = {
            AudioErrorCode::AudioDeviceUnavailable,
            QStringLiteral("Qt Multimedia could not create the selected audio output.")
        };
        stop();
        return false;
    }

    sink_->setBufferSize(format_.bytesForDuration(250'000));
    sink_->setVolume(std::clamp(volume, qreal{0.0}, qreal{1.0}));
    connect(sink_.get(), &QAudioSink::stateChanged, this, &AudioOutput::stateChanged);
    sink_->start(pcmDevice_.get());
    if (sink_->error() != QtAudio::NoError
        || sink_->state() == QtAudio::StoppedState) {
        error = {
            AudioErrorCode::AudioOutputFailed,
            QStringLiteral("Qt Multimedia failed to start audio output (error %1).")
                .arg(static_cast<int>(sink_->error()))
        };
        stop();
        return false;
    }
    return true;
}

void AudioOutput::pause()
{
    if (sink_) {
        sink_->suspend();
    }
}

void AudioOutput::resume()
{
    if (sink_) {
        sink_->resume();
    }
}

void AudioOutput::stop()
{
    if (sink_) {
        disconnect(sink_.get(), nullptr, this, nullptr);
        sink_->stop();
        sink_.reset();
    }
    pcmDevice_.reset();
    buffer_ = nullptr;
}

void AudioOutput::setVolume(qreal volume)
{
    if (sink_) {
        sink_->setVolume(std::clamp(volume, qreal{0.0}, qreal{1.0}));
    }
}

QAudioFormat AudioOutput::format() const
{
    return format_;
}

QtAudio::State AudioOutput::state() const
{
    return sink_ ? sink_->state() : QtAudio::StoppedState;
}

QtAudio::Error AudioOutput::error() const
{
    return sink_ ? sink_->error() : QtAudio::NoError;
}

qint64 AudioOutput::processedUSecs() const
{
    return sink_ ? sink_->processedUSecs() : 0;
}

} // namespace donya::audio
