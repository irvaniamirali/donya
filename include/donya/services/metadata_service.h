#pragma once

#include "donya/metadata/metadata_types.h"

#include <QObject>
#include <QJsonObject>
#include <QPointer>
#include <QThread>

#include <optional>

namespace donya::services {

class MetadataWorker;

class MetadataService final : public QObject {
    Q_OBJECT

public:
    explicit MetadataService(
        QString databasePath = {},
        QString artworkDirectory = {},
        QObject* parent = nullptr);
    ~MetadataService() override;

    void start();
    [[nodiscard]] std::optional<metadata::MetadataError> extract(
        const QString& requestId,
        const QString& filePath);

signals:
    void eventPublished(const QString& event, QJsonObject payload);
    void extractionRequested(const QString& requestId, const QString& filePath);

private:
    QThread workerThread_;
    QPointer<MetadataWorker> worker_;
    bool started_ = false;
};

} // namespace donya::services
