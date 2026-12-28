#pragma once

#include "donya/metadata/database_manager.h"
#include "donya/metadata/metadata_types.h"

#include <QList>

namespace donya::metadata {

struct TrackRecord {
    qint64 id = 0;
    TrackMetadata metadata;
    QList<StoredArtwork> artwork;
};

enum class MetadataMergePolicy {
    PreserveMissing,
    ReplaceMissing
};

struct ArtistRecord {
    qint64 id = 0;
    QString name;
};

struct AlbumRecord {
    qint64 id = 0;
    QString title;
    QStringList artists;
    std::optional<QString> releaseDate;
    QList<StoredArtwork> artwork;
};

class ArtistRepository final {
public:
    explicit ArtistRepository(DatabaseManager& database);
    [[nodiscard]] bool findById(
        qint64 id,
        ArtistRecord& artist,
        bool& found,
        DatabaseError& error) const;

private:
    friend class TrackRepository;
    friend class AlbumRepository;
    [[nodiscard]] bool findOrCreate(
        const QString& name,
        qint64& id,
        DatabaseError& error) const;
    DatabaseManager& database_;
};

class AlbumRepository final {
public:
    explicit AlbumRepository(DatabaseManager& database);
    [[nodiscard]] bool findById(
        qint64 id,
        AlbumRecord& album,
        bool& found,
        DatabaseError& error) const;

private:
    friend class TrackRepository;
    [[nodiscard]] bool findOrCreate(
        const QString& title,
        const QStringList& artists,
        const std::optional<QString>& releaseDate,
        qint64& id,
        DatabaseError& error) const;
    DatabaseManager& database_;
};

class ArtworkRepository final {
public:
    explicit ArtworkRepository(DatabaseManager& database);
    [[nodiscard]] bool findByHash(
        const QString& sha256,
        StoredArtwork& artwork,
        bool& found,
        DatabaseError& error) const;

private:
    friend class TrackRepository;
    [[nodiscard]] bool findOrCreate(
        const StoredArtwork& artwork,
        qint64& id,
        DatabaseError& error) const;
    DatabaseManager& database_;
};

class TrackRepository final {
public:
    explicit TrackRepository(DatabaseManager& database);

    [[nodiscard]] bool upsert(
        const TrackMetadata& metadata,
        const QList<StoredArtwork>& artwork,
        qint64& trackId,
        DatabaseError& error,
        MetadataMergePolicy mergePolicy = MetadataMergePolicy::PreserveMissing);
    [[nodiscard]] bool findByPath(
        const QString& filePath,
        TrackRecord& track,
        bool& found,
        DatabaseError& error) const;
    [[nodiscard]] bool findById(
        qint64 id,
        TrackRecord& track,
        bool& found,
        DatabaseError& error) const;
    [[nodiscard]] bool list(
        qint64 offset,
        int limit,
        QList<TrackRecord>& tracks,
        DatabaseError& error) const;
    [[nodiscard]] bool removeById(qint64 id, DatabaseError& error);
    [[nodiscard]] bool existsByPath(
        const QString& filePath,
        bool& exists,
        DatabaseError& error) const;
    [[nodiscard]] bool artworkReferences(
        QStringList& relativePaths,
        DatabaseError& error) const;

private:
    DatabaseManager& database_;
    ArtistRepository artists_;
    AlbumRepository albums_;
    ArtworkRepository artwork_;
};

} // namespace donya::metadata
