#pragma once

#include <QObject>
#include <QString>

#include "donya/bridge/protocol.h"
#include "donya/services/audio_service.h"
#include "donya/services/metadata_service.h"
#include "donya/services/system_service.h"

namespace donya::bridge {

class WebChannelBridge final : public QObject {
    Q_OBJECT

public:
    explicit WebChannelBridge(bool developmentMode, QObject* parent = nullptr);

    void resetFrontendSession();

public slots:
    void sendMessage(const QString& serializedRequest);

signals:
    void messageToFrontend(const QString& serializedMessage);

private:
    void publishEvent(const QString& event, QJsonObject payload);

    services::SystemService systemService_;
    services::AudioService audioService_;
    services::MetadataService metadataService_;
    QString frontendSessionId_;
};

} // namespace donya::bridge
