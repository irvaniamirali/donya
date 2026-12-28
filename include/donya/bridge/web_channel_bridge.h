#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include "donya/bridge/protocol.h"
#include "donya/services/audio_service.h"
#include "donya/services/metadata_service.h"
#include "donya/services/music_library_service.h"
#include "donya/services/system_service.h"

class QFileDialog;

namespace donya::bridge {

class WebChannelBridge final : public QObject {
    Q_OBJECT

public:
    explicit WebChannelBridge(bool developmentMode, QObject* parent = nullptr);
    ~WebChannelBridge() override;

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
    services::MusicLibraryService musicLibraryService_;
    QPointer<QFileDialog> directoryDialog_;
    QString frontendSessionId_;
};

} // namespace donya::bridge
