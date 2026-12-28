#include "library_worker.h"

#include "donya/audio/audio_decoder.h"
#include "donya/metadata/artwork_store.h"
#include "donya/metadata/metadata_extractor.h"
#include "donya/metadata/track_repository.h"

#include <QAudioFormat>
#include <QDateTime>
#include <QDir>
#include <QDirListing>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QThread>

#include <algorithm>
#include <utility>

#include <spdlog/spdlog.h>

namespace donya::services {
namespace {

constexpr int debounceIntervalMs = 700;
constexpr int reconciliationIntervalMs = 15 * 60 * 1000;
constexpr int maxWatchCountPerRoot = 512;
constexpr qint64 recentModificationWindowMs = 2000;

struct FileSnapshot {
    QString path;
    qint64 size = 0;
    qint64 modifiedMs = 0;
};

QJsonObject rootJson(const library::LibraryRoot& root, bool monitoringDegraded)
{
    return {
        {QStringLiteral("id"), root.id},
        {QStringLiteral("path"), root.path},
        {QStringLiteral("displayName"), root.displayName},
        {QStringLiteral("enabled"), root.enabled},
        {QStringLiteral("createdAt"), root.createdAt.toString(Qt::ISODateWithMs)},
        {QStringLiteral("lastSuccessfulScan"),
            root.lastSuccessfulScan.isValid()
                ? QJsonValue(root.lastSuccessfulScan.toString(Qt::ISODateWithMs))
                : QJsonValue(QJsonValue::Null)},
        {QStringLiteral("scanGeneration"), root.scanGeneration},
        {QStringLiteral("scanState"), library::scanStateName(root.scanState)},
        {QStringLiteral("lastScanError"), root.lastScanError},
        {QStringLiteral("monitoringDegraded"), monitoringDegraded}
    };
}

QJsonObject progressJson(const library::ScanProgress& progress)
{
    return {
        {QStringLiteral("rootId"), progress.rootId},
        {QStringLiteral("rootPath"), progress.rootPath},
        {QStringLiteral("state"), library::scanStateName(progress.state)},
        {QStringLiteral("discoveredFiles"), progress.discoveredFiles},
        {QStringLiteral("processedFiles"), progress.processedFiles},
        {QStringLiteral("addedTracks"), progress.addedTracks},
        {QStringLiteral("updatedTracks"), progress.updatedTracks},
        {QStringLiteral("unchangedTracks"), progress.unchangedTracks},
        {QStringLiteral("removedTracks"), progress.removedTracks},
        {QStringLiteral("skippedFiles"), progress.skippedFiles},
        {QStringLiteral("errors"), progress.errors},
        {QStringLiteral("currentPath"), progress.currentPath},
        {QStringLiteral("startedAt"), progress.startedAt.toString(Qt::ISODateWithMs)},
        {QStringLiteral("totalKnown"), progress.totalKnown}
    };
}

QJsonObject trackJson(const library::LibraryTrack& track)
{
    QJsonArray artists;
    for (const QString& name : track.artists) {
        artists.append(name);
    }
    QJsonArray genres;
    for (const QString& name : track.genres) {
        genres.append(name);
    }
    return {
        {QStringLiteral("id"), track.id},
        {QStringLiteral("path"), track.path},
        {QStringLiteral("title"), track.title},
        {QStringLiteral("artists"), artists},
        {QStringLiteral("album"), track.album},
        {QStringLiteral("genres"), genres},
        {QStringLiteral("durationMs"), track.durationMs},
        {QStringLiteral("fileSize"), track.fileSize},
        {QStringLiteral("fileModifiedMs"), track.fileModifiedMs}
    };
}

QStringList rootSystemDirectories()
{
    return {
        QStringLiteral(".fseventsd"),
        QStringLiteral(".spotlight-v100"),
        QStringLiteral(".trashes"),
        QStringLiteral(".temporaryitems"),
        QStringLiteral("system volume information"),
        QStringLiteral("$recycle.bin")
    };
}

bool hasSupportedExtension(const QString& path)
{
    static const QSet<QString> extensions{
        QStringLiteral("flac"),
        QStringLiteral("mp3"),
        QStringLiteral("wav"),
        QStringLiteral("wave"),
        QStringLiteral("m4a"),
        QStringLiteral("m4b"),
        QStringLiteral("mp4"),
        QStringLiteral("ogg")
    };
    return extensions.contains(QFileInfo(path).suffix().toCaseFolded());
}

bool hasKnownAudioSignature(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray header = file.read(64 * 1024);
    if (header.startsWith("fLaC") || header.startsWith("ID3")
        || header.startsWith("OggS")
        || (header.size() >= 12
            && (header.startsWith("RIFF") || header.startsWith("RF64"))
            && header.mid(8, 4) == "WAVE")
        || (header.size() >= 8 && header.mid(4, 4) == "ftyp")) {
        return true;
    }
    const qsizetype limit = std::min<qsizetype>(header.size() - 3, 4096);
    for (qsizetype i = 0; i < limit; ++i) {
        const auto first = static_cast<unsigned char>(header.at(i));
        const auto second = static_cast<unsigned char>(header.at(i + 1));
        if (first == 0xff && (second & 0xe0) == 0xe0) {
            return true;
        }
    }
    return false;
}

bool readSnapshot(const QString& path, FileSnapshot& snapshot)
{
    QFileInfo info(path);
    info.refresh();
    if (!info.exists() || !info.isFile() || info.isSymLink() || !info.isReadable()) {
        return false;
    }
    const QString canonical = info.canonicalFilePath();
    if (canonical.isEmpty() || info.size() < 0) {
        return false;
    }
    snapshot = {
        canonical,
        info.size(),
        info.lastModified().toMSecsSinceEpoch()
    };
    return true;
}

bool sameSnapshot(const FileSnapshot& left, const FileSnapshot& right)
{
    return left.path == right.path
        && left.size == right.size
        && left.modifiedMs == right.modifiedMs;
}

bool isPathWithinRoot(const QString& path, const QString& root)
{
    const QString relative = QDir::cleanPath(QDir(root).relativeFilePath(path));
    return relative == QStringLiteral(".")
        || (relative != QStringLiteral("..")
            && !relative.startsWith(QStringLiteral("../"))
            && !relative.startsWith(QStringLiteral("..\\")));
}

bool isRecentlyModified(const FileSnapshot& snapshot)
{
    return snapshot.modifiedMs > 0
        && QDateTime::currentMSecsSinceEpoch() - snapshot.modifiedMs
            < recentModificationWindowMs;
}

bool waitForStableFile(
    const QString& path,
    FileSnapshot& snapshot,
    const std::atomic<qint64>& cancelRootId,
    qint64 rootId)
{
    if (!isRecentlyModified(snapshot)) {
        return true;
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (cancelRootId.load(std::memory_order_acquire) == -1
            || cancelRootId.load(std::memory_order_acquire) == rootId) {
            return false;
        }
        QThread::msleep(150U * static_cast<unsigned>(attempt + 1));
        FileSnapshot current;
        if (!readSnapshot(path, current)) {
            return false;
        }
        if (sameSnapshot(snapshot, current)) {
            return true;
        }
        snapshot = std::move(current);
    }
    return false;
}

QAudioFormat probeFormat()
{
    QAudioFormat format;
    format.setSampleRate(48000);
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Int16);
    return format;
}

} // namespace

LibraryWorker::LibraryWorker(QString databasePath, QString artworkDirectory)
    : databasePath_(std::move(databasePath))
    , artworkDirectory_(std::move(artworkDirectory))
{
}

LibraryWorker::~LibraryWorker() = default;

void LibraryWorker::requestCancel(qint64 rootId)
{
    cancelRootId_.store(rootId == 0 ? -1 : rootId, std::memory_order_release);
}

void LibraryWorker::initialize()
{
    if (initialized_ || shuttingDown_) {
        return;
    }
    database_ = std::make_unique<metadata::DatabaseManager>(databasePath_);
    metadata::DatabaseError error;
    if (!database_->initialize(error)) {
        emit initialized(
            false,
            metadata::databaseErrorCodeName(error.code),
            error.message);
        database_.reset();
        return;
    }
    libraryRepository_ = std::make_unique<library::LibraryRepository>(*database_);
    if (!libraryRepository_->initialize(error)) {
        emit initialized(
            false,
            metadata::databaseErrorCodeName(error.code),
            error.message);
        libraryRepository_.reset();
        database_->close();
        database_.reset();
        return;
    }
    trackRepository_ = std::make_unique<metadata::TrackRepository>(*database_);
    artworkStore_ = std::make_unique<metadata::ArtworkStore>(artworkDirectory_);
    metadataExtractor_ = std::make_unique<metadata::MetadataExtractor>();
    watcher_ = new QFileSystemWatcher(this);
    debounceTimer_ = new QTimer(this);
    debounceTimer_->setSingleShot(true);
    debounceTimer_->setInterval(debounceIntervalMs);
    reconciliationTimer_ = new QTimer(this);
    reconciliationTimer_->setInterval(reconciliationIntervalMs);
    connect(watcher_, &QFileSystemWatcher::directoryChanged,
        this, &LibraryWorker::directoryChanged);
    connect(debounceTimer_, &QTimer::timeout,
        this, &LibraryWorker::schedulePendingScans);
    connect(reconciliationTimer_, &QTimer::timeout,
        this, [this] { scanConfiguredRoots({}); });
    reconciliationTimer_->start();

    QList<library::LibraryRoot> roots;
    if (!libraryRepository_->listRoots(roots, error)) {
        emit initialized(
            false,
            metadata::databaseErrorCodeName(error.code),
            error.message);
        shutdown();
        return;
    }
    for (const library::LibraryRoot& root : roots) {
        if (root.enabled) {
            addWatch(root.path, root.id);
        }
    }
    initialized_ = true;
    emit initialized(true, {}, QStringLiteral("Music library is ready."));
    QTimer::singleShot(0, this, [this] { scanConfiguredRoots({}); });
}

void LibraryWorker::shutdown()
{
    if (shuttingDown_) {
        return;
    }
    shuttingDown_ = true;
    cancelRootId_.store(-1, std::memory_order_release);
    if (debounceTimer_) {
        debounceTimer_->stop();
    }
    if (reconciliationTimer_) {
        reconciliationTimer_->stop();
    }
    if (watcher_) {
        watcher_->removePaths(watcher_->directories());
    }
    metadataExtractor_.reset();
    artworkStore_.reset();
    trackRepository_.reset();
    libraryRepository_.reset();
    if (database_) {
        database_->close();
        database_.reset();
    }
    initialized_ = false;
}

void LibraryWorker::recordScanFailure(
    qint64 rootId,
    library::ScanState state,
    const QString& message)
{
    metadata::DatabaseError error;
    if (!libraryRepository_
        || !libraryRepository_->failScan(rootId, state, message, error)) {
        spdlog::error(
            "Could not record library scan state for root {}: {}",
            rootId,
            error.diagnostic.toStdString());
    }
}

void LibraryWorker::listRoots(const QString& requestId)
{
    if (!libraryRepository_) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), QStringLiteral("DATABASE_NOT_READY")},
            {QStringLiteral("message"), QStringLiteral("The music library is not ready.")}
        });
        return;
    }
    QList<library::LibraryRoot> roots;
    metadata::DatabaseError error;
    if (!libraryRepository_->listRoots(roots, error)) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), metadata::databaseErrorCodeName(error.code)},
            {QStringLiteral("message"), error.message}
        });
        return;
    }
    QJsonArray values;
    for (const library::LibraryRoot& root : roots) {
        values.append(rootJson(root, degradedMonitoringRoots_.contains(root.id)));
    }
    emit eventPublished(QStringLiteral("library.roots"), {
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("roots"), values}
    });
}

void LibraryWorker::addRoot(const QString& requestId, const QString& selectedPath)
{
    if (!libraryRepository_) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), QStringLiteral("DATABASE_NOT_READY")},
            {QStringLiteral("message"), QStringLiteral("The music library is not ready.")}
        });
        return;
    }
    const QFileInfo info(selectedPath);
    const QString canonicalPath = info.canonicalFilePath();
    if (!info.exists() || !info.isDir() || canonicalPath.isEmpty() || !info.isReadable()) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), QStringLiteral("INVALID_LIBRARY_ROOT")},
            {QStringLiteral("message"),
                QStringLiteral("The selected directory is unavailable or cannot be read.")}
        });
        return;
    }
    QString displayName = QFileInfo(canonicalPath).fileName();
    if (displayName.isEmpty()) {
        displayName = canonicalPath;
    }
    qint64 rootId = 0;
    bool created = false;
    metadata::DatabaseError error;
    if (!libraryRepository_->addRoot(canonicalPath, displayName, rootId, created, error)) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), metadata::databaseErrorCodeName(error.code)},
            {QStringLiteral("message"), error.message}
        });
        return;
    }
    addWatch(canonicalPath, rootId);
    emit eventPublished(QStringLiteral("library.rootAdded"), {
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("rootId"), rootId},
        {QStringLiteral("path"), canonicalPath},
        {QStringLiteral("created"), created}
    });
    QTimer::singleShot(0, this, [this, rootId] { scanRoot({}, rootId); });
}

void LibraryWorker::removeRoot(const QString& requestId, qint64 rootId)
{
    if (!libraryRepository_) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), QStringLiteral("DATABASE_NOT_READY")},
            {QStringLiteral("message"), QStringLiteral("The music library is not ready.")}
        });
        return;
    }
    pendingRoots_.remove(rootId);
    QList<qint64> removedTrackIds;
    metadata::DatabaseError error;
    if (!libraryRepository_->removeRoot(rootId, removedTrackIds, error)) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), metadata::databaseErrorCodeName(error.code)},
            {QStringLiteral("message"), error.message}
        });
        return;
    }
    removeRootWatches(rootId);
    emit eventPublished(QStringLiteral("library.rootRemoved"), {
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("rootId"), rootId},
        {QStringLiteral("removedTracks"), static_cast<qint64>(removedTrackIds.size())}
    });
}

void LibraryWorker::search(
    const QString& requestId,
    const QString& text,
    qint64 offset,
    int limit,
    const QString& sortFieldName,
    const QString& sortOrderName)
{
    if (!libraryRepository_) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), QStringLiteral("DATABASE_NOT_READY")},
            {QStringLiteral("message"), QStringLiteral("The music library is not ready.")}
        });
        return;
    }
    library::SortField sortField;
    library::SortOrder sortOrder;
    if (!library::parseSortField(sortFieldName, sortField)
        || !library::parseSortOrder(sortOrderName, sortOrder)) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), QStringLiteral("INVALID_ARGUMENT")},
            {QStringLiteral("message"), QStringLiteral("The requested sort order is invalid.")}
        });
        return;
    }
    library::SearchPage page;
    metadata::DatabaseError error;
    if (!libraryRepository_->listTracks(
            text, offset, limit, sortField, sortOrder, page, error)) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), metadata::databaseErrorCodeName(error.code)},
            {QStringLiteral("message"), error.message}
        });
        return;
    }
    QJsonArray tracks;
    for (const library::LibraryTrack& track : page.tracks) {
        tracks.append(trackJson(track));
    }
    emit eventPublished(QStringLiteral("library.searchResults"), {
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("query"), text},
        {QStringLiteral("tracks"), tracks},
        {QStringLiteral("totalCount"), page.totalCount},
        {QStringLiteral("offset"), page.offset},
        {QStringLiteral("limit"), page.limit},
        {QStringLiteral("fts5"), page.fts5}
    });
}

void LibraryWorker::statistics(const QString& requestId)
{
    if (!libraryRepository_) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), QStringLiteral("DATABASE_NOT_READY")},
            {QStringLiteral("message"), QStringLiteral("The music library is not ready.")}
        });
        return;
    }
    library::LibraryStatistics value;
    metadata::DatabaseError error;
    if (!libraryRepository_->statistics(value, error)) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), metadata::databaseErrorCodeName(error.code)},
            {QStringLiteral("message"), error.message}
        });
        return;
    }
    emit eventPublished(QStringLiteral("library.statistics"), {
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("trackCount"), value.trackCount},
        {QStringLiteral("artistCount"), value.artistCount},
        {QStringLiteral("albumCount"), value.albumCount},
        {QStringLiteral("rootCount"), value.rootCount}
    });
}

void LibraryWorker::scan(const QString& requestId, qint64 rootId)
{
    if (rootId == 0) {
        scanConfiguredRoots(requestId);
    } else {
        scanRoot(requestId, rootId);
    }
}

void LibraryWorker::scanConfiguredRoots(const QString& requestId)
{
    if (!libraryRepository_ || shuttingDown_) {
        return;
    }
    QList<library::LibraryRoot> roots;
    metadata::DatabaseError error;
    if (!libraryRepository_->listRoots(roots, error)) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), metadata::databaseErrorCodeName(error.code)},
            {QStringLiteral("message"), error.message}
        });
        return;
    }
    for (const library::LibraryRoot& root : roots) {
        if (!root.enabled || shuttingDown_
            || cancelRootId_.load(std::memory_order_acquire) == -1) {
            break;
        }
        scanRoot(requestId, root.id);
    }
    const bool cancelled = cancelRootId_.load(std::memory_order_acquire) == -1;
    if (cancelled) {
        cancelRootId_.store(0, std::memory_order_release);
    }
    emit eventPublished(QStringLiteral("library.scanBatchCompleted"), {
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("cancelled"), cancelled}
    });
}

void LibraryWorker::scanRoot(const QString& requestId, qint64 rootId)
{
    if (!libraryRepository_ || !trackRepository_ || shuttingDown_) {
        return;
    }
    QList<library::LibraryRoot> roots;
    metadata::DatabaseError error;
    if (!libraryRepository_->listRoots(roots, error)) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), metadata::databaseErrorCodeName(error.code)},
            {QStringLiteral("message"), error.message}
        });
        return;
    }
    const auto rootIt = std::find_if(
        roots.cbegin(), roots.cend(), [rootId](const library::LibraryRoot& root) {
            return root.id == rootId && root.enabled;
        });
    if (rootIt == roots.cend()) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), QStringLiteral("ROOT_NOT_FOUND")},
            {QStringLiteral("message"), QStringLiteral("The music-library directory no longer exists.")}
        });
        return;
    }
    const library::LibraryRoot root = *rootIt;
    library::ScanProgress progress;
    progress.rootId = root.id;
    progress.rootPath = root.path;
    progress.state = library::ScanState::Running;
    progress.startedAt = QDateTime::currentDateTimeUtc();

    const QFileInfo rootInfo(root.path);
    if (!rootInfo.exists() || !rootInfo.isDir() || !rootInfo.isReadable()
        || rootInfo.canonicalFilePath() != root.path) {
        const QString message = QStringLiteral(
            "The library directory is unavailable; existing tracks were preserved.");
        recordScanFailure(root.id, library::ScanState::Failed, message);
        progress.state = library::ScanState::Failed;
        progress.errors = 1;
        emitProgress(progress);
        emit eventPublished(QStringLiteral("library.scanCompleted"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("progress"), progressJson(progress)},
            {QStringLiteral("reconciled"), false}
        });
        return;
    }
    qint64 generation = 0;
    if (!libraryRepository_->beginScan(root.id, generation, error)) {
        emit eventPublished(QStringLiteral("library.error"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("code"), metadata::databaseErrorCodeName(error.code)},
            {QStringLiteral("message"), error.message}
        });
        return;
    }
    degradedMonitoringRoots_.remove(root.id);
    emitProgress(progress);

    bool enumerationComplete = true;
    QString incompleteReason;
    QSet<QString> encounteredDirectories;
    QVector<QString> directories{root.path};
    const auto flags = QDirListing::IteratorFlag::IncludeHidden
        | QDirListing::IteratorFlag::ExcludeOther;
    static const QSet<QString> excludedSystemDirectories = [] {
        const QStringList names = rootSystemDirectories();
        return QSet<QString>(names.cbegin(), names.cend());
    }();

    while (!directories.isEmpty()) {
        if (shuttingDown_
            || cancelRootId_.load(std::memory_order_acquire) == -1
            || cancelRootId_.load(std::memory_order_acquire) == root.id) {
            progress.state = library::ScanState::Cancelled;
            recordScanFailure(
                root.id,
                library::ScanState::Cancelled,
                QStringLiteral("The scan was cancelled before reconciliation completed."));
            emitProgress(progress);
            emit eventPublished(QStringLiteral("library.scanCompleted"), {
                {QStringLiteral("requestId"), requestId},
                {QStringLiteral("progress"), progressJson(progress)},
                {QStringLiteral("reconciled"), false}
            });
            cancelRootId_.store(0, std::memory_order_release);
            return;
        }

        const QString directoryPath = directories.takeLast();
        QFileInfo directoryInfo(directoryPath);
        directoryInfo.refresh();
        if (!directoryInfo.exists() || !directoryInfo.isDir()
            || directoryInfo.isSymLink() || directoryInfo.isJunction()
            || !directoryInfo.isReadable()) {
            enumerationComplete = false;
            ++progress.errors;
            incompleteReason = QStringLiteral(
                "One or more directories could not be enumerated; no missing tracks were removed.");
            continue;
        }
        const QString canonicalDirectory = directoryInfo.canonicalFilePath();
        if (canonicalDirectory.isEmpty() || !isPathWithinRoot(canonicalDirectory, root.path)) {
            enumerationComplete = false;
            ++progress.errors;
            incompleteReason = QStringLiteral(
                "A directory could not be safely resolved; no missing tracks were removed.");
            continue;
        }
        encounteredDirectories.insert(canonicalDirectory);
        addWatch(canonicalDirectory, root.id);

        for (const QDirListing::DirEntry& entry : QDirListing(directoryPath, flags)) {
            if (shuttingDown_
                || cancelRootId_.load(std::memory_order_acquire) == -1
                || cancelRootId_.load(std::memory_order_acquire) == root.id) {
                break;
            }
            const QString entryPath = entry.filePath();
            const QFileInfo entryInfo = entry.fileInfo();
            if (entryInfo.isSymLink() || entryInfo.isJunction()) {
                ++progress.skippedFiles;
                ++progress.errors;
                continue;
            }
            if (entryInfo.isDir()) {
                const QString foldedName = entryInfo.fileName().toCaseFolded();
                if (!excludedSystemDirectories.contains(foldedName)) {
                    directories.append(entryPath);
                }
                continue;
            }
            if (!entryInfo.isFile()) {
                continue;
            }
            if (!hasSupportedExtension(entryPath) && !hasKnownAudioSignature(entryPath)) {
                continue;
            }
            ++progress.discoveredFiles;
            progress.currentPath = entryPath;

            FileSnapshot snapshot;
            if (!readSnapshot(entryPath, snapshot)) {
                enumerationComplete = false;
                ++progress.errors;
                ++progress.skippedFiles;
                incompleteReason = QStringLiteral(
                    "A file disappeared or became inaccessible during scanning; no missing tracks were removed.");
                ++progress.processedFiles;
                continue;
            }
            if (!isPathWithinRoot(snapshot.path, root.path)) {
                ++progress.skippedFiles;
                ++progress.errors;
                ++progress.processedFiles;
                continue;
            }

            metadata::TrackRecord existingTrack;
            bool existing = false;
            if (!trackRepository_->findByPath(
                    snapshot.path, existingTrack, existing, error)) {
                enumerationComplete = false;
                ++progress.errors;
                incompleteReason = error.message;
                ++progress.processedFiles;
                continue;
            }
            const bool unchanged = existing
                && existingTrack.metadata.fileSize == snapshot.size
                && existingTrack.metadata.fileModifiedMs == snapshot.modifiedMs;
            const auto preserveExistingAssociation = [&] {
                if (!existing) {
                    return;
                }
                metadata::DatabaseError associationError;
                if (!libraryRepository_->markObserved(
                        root.id, generation, existingTrack.id, associationError)) {
                    enumerationComplete = false;
                    ++progress.errors;
                    incompleteReason = associationError.message;
                }
            };
            if (unchanged) {
                if (!libraryRepository_->markObserved(
                        root.id, generation, existingTrack.id, error)) {
                    enumerationComplete = false;
                    ++progress.errors;
                    incompleteReason = error.message;
                } else {
                    ++progress.unchangedTracks;
                }
                ++progress.processedFiles;
                if (progress.processedFiles % 32 == 0) {
                    emitProgress(progress);
                }
                continue;
            }

            if (!waitForStableFile(entryPath, snapshot, cancelRootId_, root.id)) {
                if (cancelRootId_.load(std::memory_order_acquire) == root.id
                    || cancelRootId_.load(std::memory_order_acquire) == -1) {
                    continue;
                }
                enumerationComplete = false;
                ++progress.errors;
                ++progress.skippedFiles;
                incompleteReason = QStringLiteral(
                    "A file remained active while being copied; no missing tracks were removed.");
                ++progress.processedFiles;
                continue;
            }

            audio::AudioDecoder decoder;
            audio::AudioInfo audioInfo;
            audio::AudioError audioError;
            if (!decoder.open(snapshot.path, probeFormat(), audioInfo, audioError)) {
                if (audioError.code == audio::AudioErrorCode::FileNotFound) {
                    enumerationComplete = false;
                    incompleteReason = QStringLiteral(
                        "A file disappeared during media probing; no missing tracks were removed.");
                } else {
                    preserveExistingAssociation();
                }
                ++progress.skippedFiles;
                ++progress.errors;
                ++progress.processedFiles;
                continue;
            }

            metadata::TrackMetadata metadata;
            metadata::MetadataError extractionError;
            if (!metadataExtractor_->extract(snapshot.path, metadata, extractionError)) {
                if (extractionError.code == metadata::MetadataErrorCode::FileNotFound) {
                    enumerationComplete = false;
                    incompleteReason = QStringLiteral(
                        "A file disappeared during metadata extraction; no missing tracks were removed.");
                }
                preserveExistingAssociation();
                ++progress.skippedFiles;
                ++progress.errors;
                ++progress.processedFiles;
                continue;
            }
            FileSnapshot afterExtraction;
            if (!readSnapshot(snapshot.path, afterExtraction)
                || !sameSnapshot(snapshot, afterExtraction)) {
                enumerationComplete = false;
                incompleteReason = QStringLiteral(
                    "A file changed during metadata extraction; no missing tracks were removed.");
                preserveExistingAssociation();
                ++progress.skippedFiles;
                ++progress.errors;
                ++progress.processedFiles;
                continue;
            }

            QList<metadata::StoredArtwork> storedArtwork;
            for (const metadata::ArtworkPicture& picture : metadata.artwork) {
                metadata::StoredArtwork stored;
                metadata::ArtworkError artworkError;
                if (artworkStore_->store(picture, stored, artworkError)) {
                    storedArtwork.append(std::move(stored));
                } else {
                    ++metadata.artworkWarnings;
                    ++progress.errors;
                }
            }
            qint64 trackId = 0;
            if (!trackRepository_->upsert(
                    metadata,
                    storedArtwork,
                    trackId,
                    error,
                    metadata::MetadataMergePolicy::ReplaceMissing)) {
                preserveExistingAssociation();
                ++progress.skippedFiles;
                ++progress.errors;
                ++progress.processedFiles;
                continue;
            }
            if (!libraryRepository_->markObserved(
                    root.id, generation, trackId, error)) {
                enumerationComplete = false;
                ++progress.errors;
                incompleteReason = error.message;
            } else if (existing) {
                ++progress.updatedTracks;
            } else {
                ++progress.addedTracks;
            }
            ++progress.processedFiles;
            if (progress.processedFiles % 32 == 0) {
                emitProgress(progress);
            }
        }

        QFileInfo afterListing(directoryPath);
        afterListing.refresh();
        if (!afterListing.exists() || !afterListing.isDir()
            || afterListing.canonicalFilePath() != canonicalDirectory) {
            enumerationComplete = false;
            ++progress.errors;
            incompleteReason = QStringLiteral(
                "A directory changed during scanning; no missing tracks were removed.");
        }
    }

    if (cancelRootId_.load(std::memory_order_acquire) == -1
        || cancelRootId_.load(std::memory_order_acquire) == root.id) {
        progress.state = library::ScanState::Cancelled;
        recordScanFailure(
            root.id,
            library::ScanState::Cancelled,
            QStringLiteral("The scan was cancelled before reconciliation completed."));
        emitProgress(progress);
        emit eventPublished(QStringLiteral("library.scanCompleted"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("progress"), progressJson(progress)},
            {QStringLiteral("reconciled"), false}
        });
        cancelRootId_.store(0, std::memory_order_release);
        return;
    }
    if (!enumerationComplete) {
        progress.state = library::ScanState::Failed;
        recordScanFailure(root.id, library::ScanState::Failed, incompleteReason);
        emitProgress(progress);
        emit eventPublished(QStringLiteral("library.scanCompleted"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("progress"), progressJson(progress)},
            {QStringLiteral("reconciled"), false}
        });
        return;
    }

    for (auto it = watchedDirectories_.begin(); it != watchedDirectories_.end();) {
        if (it.value().contains(root.id) && !encounteredDirectories.contains(it.key())) {
            it.value().remove(root.id);
            --watchCounts_[root.id];
            if (it.value().isEmpty()) {
                watcher_->removePath(it.key());
                it = watchedDirectories_.erase(it);
                continue;
            }
        }
        ++it;
    }
    progress.state = progress.errors == 0
        ? library::ScanState::Completed
        : library::ScanState::CompletedWithWarnings;
    if (!libraryRepository_->finishScan(
            root.id,
            generation,
            progress.state == library::ScanState::CompletedWithWarnings,
            progress.removedTracks,
            error)) {
        progress.state = library::ScanState::Failed;
        progress.errors++;
        recordScanFailure(root.id, library::ScanState::Failed, error.message);
        emitProgress(progress);
        emit eventPublished(QStringLiteral("library.scanCompleted"), {
            {QStringLiteral("requestId"), requestId},
            {QStringLiteral("progress"), progressJson(progress)},
            {QStringLiteral("reconciled"), false}
        });
        return;
    }
    emitProgress(progress);
    emit eventPublished(QStringLiteral("library.scanCompleted"), {
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("progress"), progressJson(progress)},
        {QStringLiteral("reconciled"), true}
    });
}

void LibraryWorker::schedulePendingScans()
{
    const QSet<qint64> roots = pendingRoots_;
    pendingRoots_.clear();
    for (qint64 rootId : roots) {
        scanRoot({}, rootId);
    }
}

void LibraryWorker::directoryChanged(const QString& path)
{
    const auto it = watchedDirectories_.constFind(path);
    if (it == watchedDirectories_.cend()) {
        return;
    }
    for (qint64 rootId : it.value()) {
        pendingRoots_.insert(rootId);
    }
    debounceTimer_->start();
}

void LibraryWorker::addWatch(const QString& path, qint64 rootId)
{
    if (!watcher_ || shuttingDown_) {
        return;
    }
    auto existing = watchedDirectories_.find(path);
    if (existing != watchedDirectories_.end()) {
        if (!existing.value().contains(rootId)) {
            existing.value().insert(rootId);
            ++watchCounts_[rootId];
        }
        return;
    }
    if (watchCounts_.value(rootId) >= maxWatchCountPerRoot) {
        degradedMonitoringRoots_.insert(rootId);
        return;
    }
    if (!watcher_->addPath(path)) {
        degradedMonitoringRoots_.insert(rootId);
        spdlog::warn("Could not watch library directory path={}", path.toStdString());
        return;
    }
    watchedDirectories_.insert(path, QSet<qint64>{rootId});
    ++watchCounts_[rootId];
}

void LibraryWorker::removeRootWatches(qint64 rootId)
{
    for (auto it = watchedDirectories_.begin(); it != watchedDirectories_.end();) {
        if (!it.value().contains(rootId)) {
            ++it;
            continue;
        }
        it.value().remove(rootId);
        if (it.value().isEmpty()) {
            watcher_->removePath(it.key());
            it = watchedDirectories_.erase(it);
        } else {
            ++it;
        }
    }
    watchCounts_.remove(rootId);
    degradedMonitoringRoots_.remove(rootId);
}

void LibraryWorker::emitProgress(const library::ScanProgress& progress)
{
    emit eventPublished(QStringLiteral("library.scanProgress"), {
        {QStringLiteral("progress"), progressJson(progress)}
    });
}

} // namespace donya::services
