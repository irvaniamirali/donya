#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QStringList>

#include <optional>

namespace donya::metadata {

enum class MetadataStatus {
    Complete,
    Partial,
    NoEmbeddedMetadata
};

enum class MetadataErrorCode {
    InvalidPath,
    FileNotFound,
    FileAccessDenied,
    UnsupportedFormat,
    InvalidMedia,
    ExtractionFailed
};

struct MetadataError {
    MetadataErrorCode code = MetadataErrorCode::ExtractionFailed;
    QString message;
    QString diagnostic;
};

struct ArtworkPicture {
    QByteArray data;
    QString mimeType;
    QString description;
    int pictureType = 0;
};

struct TrackMetadata {
    QString filePath;
    qint64 fileSize = 0;
    qint64 fileModifiedMs = 0;
    MetadataStatus status = MetadataStatus::NoEmbeddedMetadata;
    std::optional<QString> title;
    QStringList artists;
    std::optional<QString> albumTitle;
    QStringList albumArtists;
    QStringList genres;
    std::optional<QString> comment;
    std::optional<QString> releaseDate;
    std::optional<int> trackNumber;
    std::optional<int> trackTotal;
    std::optional<int> discNumber;
    std::optional<int> discTotal;
    std::optional<qint64> durationMs;
    std::optional<int> bitrateKbps;
    std::optional<int> sampleRate;
    std::optional<int> channels;
    std::optional<QString> codec;
    QDateTime extractedAt;
    QList<ArtworkPicture> artwork;
    int artworkWarnings = 0;
};

struct StoredArtwork {
    QString sha256;
    QString relativePath;
    QString mimeType;
    qint64 byteSize = 0;
    int width = 0;
    int height = 0;
    QString description;
    int pictureType = 0;
    bool isPrimary = false;
};

[[nodiscard]] QString metadataStatusName(MetadataStatus status);
[[nodiscard]] QString metadataErrorCodeName(MetadataErrorCode code);

} // namespace donya::metadata
