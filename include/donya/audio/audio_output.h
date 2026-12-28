#pragma once

#include "donya/audio/audio_buffer.h"
#include "donya/audio/audio_types.h"

#include <QObject>
#include <QAudioDevice>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>

#include <memory>

namespace donya::audio {

class AudioOutput final : public QObject {
    Q_OBJECT

public:
    explicit AudioOutput(QObject* parent = nullptr);
    ~AudioOutput() override;

    [[nodiscard]] bool prepare(AudioError& error);
    [[nodiscard]] bool start(AudioBuffer& buffer, qreal volume, AudioError& error);
    void pause();
    void resume();
    void stop();
    void setVolume(qreal volume);

    [[nodiscard]] QAudioFormat format() const;
    [[nodiscard]] QtAudio::State state() const;
    [[nodiscard]] QtAudio::Error error() const;
    [[nodiscard]] qint64 processedUSecs() const;

signals:
    void stateChanged(QtAudio::State state);
    void deviceLost();

private:
    class PcmDevice;
    [[nodiscard]] bool selectDeviceAndFormat(AudioError& error);

    AudioBuffer* buffer_ = nullptr;
    QMediaDevices mediaDevices_;
    QAudioDevice device_;
    QAudioFormat format_;
    std::unique_ptr<PcmDevice> pcmDevice_;
    std::unique_ptr<QAudioSink> sink_;
};

} // namespace donya::audio
