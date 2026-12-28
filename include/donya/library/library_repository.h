#pragma once

#include "donya/library/library_types.h"
#include "donya/metadata/database_manager.h"

namespace donya::library {

class LibraryRepository final {
public:
    explicit LibraryRepository(metadata::DatabaseManager& database);

    [[nodiscard]] bool initialize(metadata::DatabaseError& error);
    [[nodiscard]] bool listRoots(QList<LibraryRoot>& roots, metadata::DatabaseError& error) const;
    [[nodiscard]] bool addRoot(
        const QString& path,
        const QString& displayName,
        qint64& rootId,
        bool& created,
        metadata::DatabaseError& error);
    [[nodiscard]] bool removeRoot(
        qint64 rootId,
        QList<qint64>& removedTrackIds,
        metadata::DatabaseError& error);
    [[nodiscard]] bool beginScan(
        qint64 rootId,
        qint64& generation,
        metadata::DatabaseError& error);
    [[nodiscard]] bool markObserved(
        qint64 rootId,
        qint64 generation,
        qint64 trackId,
        metadata::DatabaseError& error);
    [[nodiscard]] bool finishScan(
        qint64 rootId,
        qint64 generation,
        bool withWarnings,
        qint64& removedTracks,
        metadata::DatabaseError& error);
    [[nodiscard]] bool failScan(
        qint64 rootId,
        ScanState state,
        const QString& message,
        metadata::DatabaseError& error);
    [[nodiscard]] bool listTracks(
        const QString& text,
        qint64 offset,
        int limit,
        SortField sortField,
        SortOrder sortOrder,
        SearchPage& page,
        metadata::DatabaseError& error) const;
    [[nodiscard]] bool statistics(
        LibraryStatistics& statistics,
        metadata::DatabaseError& error) const;

private:
    [[nodiscard]] bool ensureSearchIndex(metadata::DatabaseError& error);
    metadata::DatabaseManager& database_;
    bool fts5Enabled_ = false;
};

} // namespace donya::library
