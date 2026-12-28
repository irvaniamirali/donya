#pragma once

#include "donya/library/library_repository.h"

#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <atomic>
#include <memory>

namespace donya::metadata {
class ArtworkStore;
class MetadataExtractor;
class TrackRepository;
}

namespace donya::services {

class LibraryWorker final : public QObject {
    Q_OBJECT

public:
    LibraryWorker(QString databasePath, QString artworkDirectory);
    ~LibraryWorker() override;

    void requestCancel(qint64 rootId);

public slots:
    void initialize();
    void shutdown();
    void listRoots(const QString& requestId);
    void addRoot(const QString& requestId, const QString& path);
    void removeRoot(const QString& requestId, qint64 rootId);
    void search(
        const QString& requestId,
        const QString& text,
        qint64 offset,
        int limit,
        const QString& sortField,
        const QString& sortOrder);
    void statistics(const QString& requestId);
    void scan(const QString& requestId, qint64 rootId);

signals:
    void initialized(bool ready, const QString& code, const QString& message);
    void eventPublished(const QString& event, const QJsonObject& payload);

private:
    void scanRoot(const QString& requestId, qint64 rootId);
    void scanConfiguredRoots(const QString& requestId);
    void schedulePendingScans();
    void directoryChanged(const QString& path);
    void addWatch(const QString& path, qint64 rootId);
    void removeRootWatches(qint64 rootId);
    void emitProgress(const library::ScanProgress& progress);
    void recordScanFailure(
        qint64 rootId,
        library::ScanState state,
        const QString& message);

    QString databasePath_;
    QString artworkDirectory_;
    std::unique_ptr<metadata::DatabaseManager> database_;
    std::unique_ptr<library::LibraryRepository> libraryRepository_;
    std::unique_ptr<metadata::TrackRepository> trackRepository_;
    std::unique_ptr<metadata::ArtworkStore> artworkStore_;
    std::unique_ptr<metadata::MetadataExtractor> metadataExtractor_;
    QFileSystemWatcher* watcher_ = nullptr;
    QTimer* debounceTimer_ = nullptr;
    QTimer* reconciliationTimer_ = nullptr;
    QHash<QString, QSet<qint64>> watchedDirectories_;
    QHash<qint64, int> watchCounts_;
    QSet<qint64> degradedMonitoringRoots_;
    QSet<qint64> pendingRoots_;
    std::atomic<qint64> cancelRootId_{0};
    bool initialized_ = false;
    bool shuttingDown_ = false;
};

} // namespace donya::services
