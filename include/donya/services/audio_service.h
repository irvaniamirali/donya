#pragma once

#include "donya/audio/audio_engine.h"
#include "donya/bridge/protocol.h"
#include "donya/services/service_result.h"

#include <QObject>

namespace donya::services {

class AudioService final : public QObject {
    Q_OBJECT

public:
    explicit AudioService(QObject* parent = nullptr);

    [[nodiscard]] ServiceResult handle(const bridge::Request& request);

signals:
    void eventPublished(const QString& event, QJsonObject payload);

private:
    void publishState(donya::audio::PlaybackState state);
    void publishError(const donya::audio::AudioError& error);

    donya::audio::AudioEngine engine_;
};

} // namespace donya::services
