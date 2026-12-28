#include "metadata_worker.h"

#include <QDateTime>

#include <spdlog/spdlog.h>

namespace donya::services {

MetadataWorker::MetadataWorker(QString databasePath, QString artworkDirectory)
    : databasePath_(std::move(databasePath))
    , artworkDirectory_(std::move(artworkDirectory))
{
}

MetadataWorker::~MetadataWorker()
{
    shutdown();
}

void MetadataWorker::initialize()
{
    database_ = std::make_unique<metadata::DatabaseManager>(databasePath_);
    metadata::DatabaseError error;
    if (!database_->initialize(error)) {
        spdlog::error(
            "Metadata database initialization failed code={} details={}",
            metadata::databaseErrorCodeName(error.code).toStdString(),
            error.diagnostic.toStdString());
        emit databaseStatus(
            false,
            metadata::databaseErrorCodeName(error.code),
            error.message);
        database_.reset();
        return;
    }

    artworkStore_ = std::make_unique<metadata::ArtworkStore>(artworkDirectory_);
    trackRepository_ = std::make_unique<metadata::TrackRepository>(*database_);
    verifyArtworkReferences();
    emit databaseStatus(true, {}, QStringLiteral("Metadata database is ready."));
}

void MetadataWorker::extract(const QString& requestId, const QString& filePath)
{
    if (!database_ || !database_->isInitialized()
        || !trackRepository_ || !artworkStore_) {
        emit extractionFailed(
            requestId,
            QStringLiteral("DATABASE_NOT_READY"),
            QStringLiteral("The metadata database is not ready."));
        return;
    }

    metadata::TrackMetadata track;
    metadata::MetadataError extractionError;
    const metadata::MetadataExtractor extractor;
    if (!extractor.extract(filePath, track, extractionError)) {
        emit extractionFailed(
            requestId,
            metadata::metadataErrorCodeName(extractionError.code),
            extractionError.message);
        return;
    }

    QList<metadata::StoredArtwork> storedArtwork;
    int artworkWarnings = track.artworkWarnings;
    for (const metadata::ArtworkPicture& picture : track.artwork) {
        metadata::StoredArtwork stored;
        metadata::ArtworkError artworkError;
        if (!artworkStore_->store(picture, stored, artworkError)) {
            ++artworkWarnings;
            spdlog::warn(
                "Embedded artwork rejected code={} details={}",
                static_cast<int>(artworkError.code),
                artworkError.diagnostic.toStdString());
            continue;
        }
        storedArtwork.append(std::move(stored));
    }

    qint64 trackId = 0;
    metadata::DatabaseError databaseError;
    if (!trackRepository_->upsert(track, storedArtwork, trackId, databaseError)) {
        spdlog::error(
            "Track metadata persistence failed code={} details={}",
            metadata::databaseErrorCodeName(databaseError.code).toStdString(),
            databaseError.diagnostic.toStdString());
        emit extractionFailed(
            requestId,
            metadata::databaseErrorCodeName(databaseError.code),
            databaseError.message);
        return;
    }

    emit extractionCompleted(
        requestId,
        trackId,
        metadata::metadataStatusName(track.status),
        artworkWarnings);
}

void MetadataWorker::shutdown()
{
    trackRepository_.reset();
    artworkStore_.reset();
    if (database_) {
        database_->close();
        database_.reset();
    }
}

void MetadataWorker::verifyArtworkReferences()
{
    if (!trackRepository_ || !artworkStore_) {
        return;
    }

    QStringList references;
    metadata::DatabaseError databaseError;
    if (!trackRepository_->artworkReferences(references, databaseError)) {
        spdlog::warn(
            "Could not inspect artwork references code={}",
            metadata::databaseErrorCodeName(databaseError.code).toStdString());
        return;
    }

    metadata::ArtworkError artworkError;
    const QStringList missing = artworkStore_->missingAssets(references, artworkError);
    if (!artworkError.message.isEmpty()) {
        spdlog::warn("Could not validate managed artwork references.");
    } else if (!missing.isEmpty()) {
        spdlog::warn("Metadata database has {} missing artwork assets.", missing.size());
    }

    artworkError = {};
    const QStringList orphaned = artworkStore_->orphanedAssets(references, artworkError);
    if (!orphaned.isEmpty()) {
        spdlog::info("Found {} unreferenced managed artwork assets.", orphaned.size());
    }

    QStringList removed;
    artworkError = {};
    const qint64 staleBefore = QDateTime::currentMSecsSinceEpoch()
        - 24LL * 60 * 60 * 1000;
    if (!artworkStore_->cleanStaleTemporaryFiles(staleBefore, removed, artworkError)) {
        spdlog::warn("Stale artwork temporary-file cleanup could not be completed.");
    } else if (!removed.isEmpty()) {
        spdlog::info("Removed {} stale temporary artwork files.", removed.size());
    }
}

} // namespace donya::services
