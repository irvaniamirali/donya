#pragma once

#include "donya/audio/audio_buffer.h"
#include "donya/audio/audio_decoder.h"
#include "donya/audio/audio_output.h"
#include "donya/audio/audio_types.h"

#include <QObject>
#include <QTimer>

#include <atomic>
#include <memory>
#include <optional>
#include <thread>

namespace donya::audio {

class AudioEngine final : public QObject {
    Q_OBJECT

public:
    explicit AudioEngine(QObject* parent = nullptr);
    ~AudioEngine() override;

    [[nodiscard]] std::optional<AudioError> load(const QString& filePath);
    [[nodiscard]] std::optional<AudioError> play();
    [[nodiscard]] std::optional<AudioError> pause();
    [[nodiscard]] std::optional<AudioError> resume();
    [[nodiscard]] std::optional<AudioError> stop();
    [[nodiscard]] std::optional<AudioError> seek(qint64 positionMs);
    [[nodiscard]] std::optional<AudioError> setVolume(qreal volume);

    [[nodiscard]] PlaybackState state() const;
    [[nodiscard]] qint64 positionMs() const;
    [[nodiscard]] qint64 durationMs() const;
    [[nodiscard]] qreal volume() const;
    [[nodiscard]] AudioInfo info() const;

signals:
    void stateChanged(donya::audio::PlaybackState state);
    void positionChanged(qint64 positionMs);
    void durationChanged(qint64 durationMs);
    void errorOccurred(donya::audio::AudioError error);

private:
    void startDecoder(qint64 seekPositionMs);
    void stopDecoder();
    void setState(PlaybackState state);
    void setPosition(qint64 positionMs);
    void updateProgress();
    void decoderOpened(quint64 generation, const AudioInfo& info);
    void decoderFailed(quint64 generation, const AudioError& error);
    void fail(const AudioError& error);
    [[nodiscard]] std::optional<AudioError> startOutput();
    [[nodiscard]] std::optional<AudioError> invalidStateError(const QString& operation) const;

    std::shared_ptr<AudioBuffer> buffer_;
    std::unique_ptr<AudioOutput> output_;
    std::jthread decoderThread_;
    std::atomic_bool cancelled_{false};
    std::atomic_bool decoderFinished_{false};
    QTimer progressTimer_;
    PlaybackState state_ = PlaybackState::Idle;
    PlaybackState stateAfterLoad_ = PlaybackState::Ready;
    AudioInfo info_;
    QString filePath_;
    qint64 positionBaseMs_ = 0;
    qint64 lastReportedPositionMs_ = -1;
    qreal volume_ = 1.0;
    quint64 generation_ = 0;
    bool pendingPlay_ = false;
};

} // namespace donya::audio
