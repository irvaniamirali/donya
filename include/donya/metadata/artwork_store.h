#pragma once

#include "donya/metadata/metadata_types.h"

#include <QString>
#include <QStringList>

namespace donya::metadata {

enum class ArtworkErrorCode {
    InvalidArgument,
    InvalidImage,
    ImageTooLarge,
    MimeTypeMismatch,
    StorageUnavailable,
    WriteFailed,
    MissingAsset,
    UnsafeReference
};

struct ArtworkError {
    ArtworkErrorCode code = ArtworkErrorCode::InvalidImage;
    QString message;
    QString diagnostic;
};

class ArtworkStore final {
public:
    explicit ArtworkStore(QString rootDirectory);

    [[nodiscard]] bool store(
        const ArtworkPicture& picture,
        StoredArtwork& artwork,
        ArtworkError& error) const;
    [[nodiscard]] bool resolvePath(
        const QString& relativePath,
        QString& absolutePath,
        ArtworkError& error) const;
    [[nodiscard]] QStringList orphanedAssets(
        const QStringList& referencedRelativePaths,
        ArtworkError& error) const;
    [[nodiscard]] QStringList missingAssets(
        const QStringList& referencedRelativePaths,
        ArtworkError& error) const;
    [[nodiscard]] bool cleanStaleTemporaryFiles(
        qint64 olderThanMs,
        QStringList& removedPaths,
        ArtworkError& error) const;

    [[nodiscard]] QString rootDirectory() const;

private:
    QString rootDirectory_;
};

} // namespace donya::metadata
