#pragma once

#include "donya/metadata/artwork_store.h"
#include "donya/metadata/database_manager.h"
#include "donya/metadata/metadata_extractor.h"
#include "donya/metadata/track_repository.h"

#include <QObject>

#include <memory>

namespace donya::services {

class MetadataWorker final : public QObject {
    Q_OBJECT

public:
    MetadataWorker(QString databasePath, QString artworkDirectory);
    ~MetadataWorker() override;

public slots:
    void initialize();
    void extract(const QString& requestId, const QString& filePath);
    void shutdown();

signals:
    void databaseStatus(bool ready, const QString& code, const QString& message);
    void extractionCompleted(
        const QString& requestId,
        qint64 trackId,
        const QString& status,
        int artworkWarnings);
    void extractionFailed(
        const QString& requestId,
        const QString& code,
        const QString& message);

private:
    void verifyArtworkReferences();

    QString databasePath_;
    QString artworkDirectory_;
    std::unique_ptr<metadata::DatabaseManager> database_;
    std::unique_ptr<metadata::ArtworkStore> artworkStore_;
    std::unique_ptr<metadata::TrackRepository> trackRepository_;
};

} // namespace donya::services
