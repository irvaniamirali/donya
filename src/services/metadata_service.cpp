 #include "donya/services/metadata_service.h"

#include "donya/metadata/database_manager.h"
#include "metadata_worker.h"

#include <QFileInfo>
#include <QMetaObject>
#include <QJsonObject>

namespace donya::services {

MetadataService::MetadataService(
    QString databasePath,
    QString artworkDirectory,
    QObject* parent)
    : QObject(parent)
{
    if (databasePath.isEmpty() || artworkDirectory.isEmpty()) {
        QString defaultDatabasePath;
        QString defaultArtworkDirectory;
        metadata::DatabaseError error;
        if (metadata::DatabaseManager::applicationPaths(
                defaultDatabasePath, defaultArtworkDirectory, error)) {
            if (databasePath.isEmpty()) {
                databasePath = std::move(defaultDatabasePath);
            }
            if (artworkDirectory.isEmpty()) {
                artworkDirectory = std::move(defaultArtworkDirectory);
            }
        }
    }

    worker_ = new MetadataWorker(
        std::move(databasePath),
        std::move(artworkDirectory));
    connect(this, &MetadataService::extractionRequested,
        worker_, &MetadataWorker::extract);
    connect(worker_, &MetadataWorker::databaseStatus, this,
        [this](bool ready, const QString& code, const QString& message) {
            emit eventPublished(QStringLiteral("metadata.databaseStatus"), {
                {QStringLiteral("ready"), ready},
                {QStringLiteral("code"), code},
                {QStringLiteral("message"), message}
            });
        });
    connect(worker_, &MetadataWorker::extractionCompleted, this,
        [this](const QString& requestId, qint64 trackId,
            const QString& status, int artworkWarnings) {
            emit eventPublished(QStringLiteral("metadata.completed"), {
                {QStringLiteral("requestId"), requestId},
                {QStringLiteral("trackId"), static_cast<double>(trackId)},
                {QStringLiteral("status"), status},
                {QStringLiteral("artworkWarnings"), artworkWarnings}
            });
        });
    connect(worker_, &MetadataWorker::extractionFailed, this,
        [this](const QString& requestId, const QString& code, const QString& message) {
            emit eventPublished(QStringLiteral("metadata.error"), {
                {QStringLiteral("requestId"), requestId},
                {QStringLiteral("code"), code},
                {QStringLiteral("message"), message}
            });
        });
    workerThread_.setObjectName(QStringLiteral("DonyaMetadataDatabase"));
}

MetadataService::~MetadataService()
{
    if (started_) {
        if (workerThread_.isRunning() && worker_) {
            QMetaObject::invokeMethod(
                worker_.data(), "shutdown", Qt::BlockingQueuedConnection);
        }
        workerThread_.quit();
        workerThread_.wait();
        delete worker_.data();
        worker_ = nullptr;
    } else {
        delete worker_.data();
        worker_ = nullptr;
    }
}

void MetadataService::start()
{
    if (started_) {
        return;
    }
    worker_->moveToThread(&workerThread_);
    connect(&workerThread_, &QThread::started, worker_, &MetadataWorker::initialize);
    connect(&workerThread_, &QThread::finished, worker_, &QObject::deleteLater);
    started_ = true;
    workerThread_.start();
}

std::optional<metadata::MetadataError> MetadataService::extract(
    const QString& requestId,
    const QString& filePath)
{
    if (!started_) {
        return metadata::MetadataError{
            metadata::MetadataErrorCode::ExtractionFailed,
            QStringLiteral("The metadata service has not been started."),
            {}
        };
    }
    if (requestId.trimmed().isEmpty()
        || filePath.trimmed().isEmpty()
        || filePath.size() > 4096
        || !QFileInfo(filePath).isAbsolute()) {
        return metadata::MetadataError{
            metadata::MetadataErrorCode::InvalidPath,
            QStringLiteral("An absolute media file path and request identifier are required."),
            {}
        };
    }
    emit extractionRequested(requestId, filePath);
    return std::nullopt;
}

} // namespace donya::services
