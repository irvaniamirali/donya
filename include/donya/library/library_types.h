#pragma once

#include <QDateTime>
#include <QStringList>

namespace donya::library {

enum class ScanState {
    Idle,
    Queued,
    Running,
    Cancelling,
    Completed,
    CompletedWithWarnings,
    Failed,
    Cancelled,
    Interrupted
};

enum class SortField {
    Title,
    Artist,
    Album,
    Path
};

enum class SortOrder {
    Ascending,
    Descending
};

struct LibraryRoot {
    qint64 id = 0;
    QString path;
    QString displayName;
    bool enabled = true;
    QDateTime createdAt;
    QDateTime lastSuccessfulScan;
    qint64 scanGeneration = 0;
    ScanState scanState = ScanState::Idle;
    QString lastScanError;
};

struct ScanProgress {
    qint64 rootId = 0;
    QString rootPath;
    ScanState state = ScanState::Idle;
    qint64 discoveredFiles = 0;
    qint64 processedFiles = 0;
    qint64 addedTracks = 0;
    qint64 updatedTracks = 0;
    qint64 unchangedTracks = 0;
    qint64 removedTracks = 0;
    qint64 skippedFiles = 0;
    qint64 errors = 0;
    QString currentPath;
    QDateTime startedAt;
    bool totalKnown = false;
};

struct LibraryTrack {
    qint64 id = 0;
    QString path;
    QString title;
    QStringList artists;
    QString album;
    QStringList genres;
    qint64 durationMs = -1;
    qint64 fileSize = 0;
    qint64 fileModifiedMs = 0;
};

struct SearchPage {
    QList<LibraryTrack> tracks;
    qint64 totalCount = 0;
    qint64 offset = 0;
    int limit = 0;
    bool fts5 = false;
};

struct LibraryStatistics {
    qint64 trackCount = 0;
    qint64 artistCount = 0;
    qint64 albumCount = 0;
    qint64 rootCount = 0;
};

[[nodiscard]] QString scanStateName(ScanState state);
[[nodiscard]] ScanState scanStateFromName(const QString& name);
[[nodiscard]] QString sortFieldName(SortField field);
[[nodiscard]] bool parseSortField(const QString& value, SortField& field);
[[nodiscard]] bool parseSortOrder(const QString& value, SortOrder& order);

} // namespace donya::library
