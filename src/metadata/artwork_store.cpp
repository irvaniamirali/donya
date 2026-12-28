#include "donya/metadata/artwork_store.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

namespace donya::metadata {
namespace {

constexpr qsizetype maxArtworkBytes = 20 * 1024 * 1024;
constexpr qint64 maxArtworkPixels = 16'000'000;
constexpr int maxArtworkDimension = 8'192;

struct ValidatedImage {
    QByteArray format;
    QString mimeType;
    QSize size;
};

bool validateImage(
    const ArtworkPicture& picture,
    ValidatedImage& image,
    ArtworkError& error)
{
    if (picture.data.isEmpty()) {
        error = {
            ArtworkErrorCode::InvalidImage,
            QStringLiteral("Embedded artwork contains no image data."),
            {}
        };
        return false;
    }
    if (picture.data.size() > maxArtworkBytes) {
        error = {
            ArtworkErrorCode::ImageTooLarge,
            QStringLiteral("Embedded artwork exceeds the 20 MiB size limit."),
            {}
        };
        return false;
    }
    if (picture.pictureType < 0 || picture.pictureType > 20) {
        error = {
            ArtworkErrorCode::InvalidImage,
            QStringLiteral("Embedded artwork has an invalid picture type."),
            QString::number(picture.pictureType)
        };
        return false;
    }

    QBuffer buffer;
    buffer.setData(picture.data);
    if (!buffer.open(QIODevice::ReadOnly)) {
        error = {
            ArtworkErrorCode::InvalidImage,
            QStringLiteral("Embedded artwork could not be read."),
            {}
        };
        return false;
    }
    QImageReader reader(&buffer);
    reader.setDecideFormatFromContent(true);
    if (!reader.canRead()) {
        error = {
            ArtworkErrorCode::InvalidImage,
            QStringLiteral("Embedded artwork is not a decodable image."),
            reader.errorString()
        };
        return false;
    }
    image.format = reader.format().toLower();
    if (image.format == "jpg") {
        image.format = "jpeg";
    }
    if (image.format == "jpeg") {
        image.mimeType = QStringLiteral("image/jpeg");
    } else if (image.format == "png") {
        image.mimeType = QStringLiteral("image/png");
    } else if (image.format == "webp") {
        image.mimeType = QStringLiteral("image/webp");
    } else {
        error = {
            ArtworkErrorCode::InvalidImage,
            QStringLiteral("The embedded image format is not supported."),
            QString::fromLatin1(image.format)
        };
        return false;
    }

    const QString declaredMime = picture.mimeType.trimmed().toLower()
        .replace(QStringLiteral("image/jpg"), QStringLiteral("image/jpeg"));
    if (!declaredMime.isEmpty() && declaredMime != image.mimeType) {
        error = {
            ArtworkErrorCode::MimeTypeMismatch,
            QStringLiteral("The declared image MIME type does not match the image data."),
            QStringLiteral("%1 != %2").arg(declaredMime, image.mimeType)
        };
        return false;
    }
    image.size = reader.size();
    if (!image.size.isValid()
        || image.size.width() > maxArtworkDimension
        || image.size.height() > maxArtworkDimension
        || static_cast<qint64>(image.size.width()) * image.size.height()
            > maxArtworkPixels) {
        error = {
            ArtworkErrorCode::ImageTooLarge,
            QStringLiteral("Embedded artwork dimensions exceed the supported limit."),
            {}
        };
        return false;
    }
    const QImage decoded = reader.read();
    if (decoded.isNull()
        || decoded.width() != image.size.width()
        || decoded.height() != image.size.height()) {
        error = {
            ArtworkErrorCode::InvalidImage,
            QStringLiteral("Embedded artwork could not be decoded safely."),
            reader.errorString()
        };
        return false;
    }
    return true;
}

QString extensionFor(const QByteArray& format)
{
    if (format == "jpeg") {
        return QStringLiteral("jpg");
    }
    return QString::fromLatin1(format);
}

bool ensureRoot(const QString& path, ArtworkError& error)
{
    if (QDir(path).exists() || QDir().mkpath(path)) {
        return true;
    }
    error = {
        ArtworkErrorCode::StorageUnavailable,
        QStringLiteral("The managed artwork directory could not be created."),
        path
    };
    return false;
}

} // namespace

ArtworkStore::ArtworkStore(QString rootDirectory)
    : rootDirectory_(QDir::cleanPath(std::move(rootDirectory)))
{
}

bool ArtworkStore::store(
    const ArtworkPicture& picture,
    StoredArtwork& artwork,
    ArtworkError& error) const
{
    error = {};
    artwork = {};
    ValidatedImage image;
    if (!validateImage(picture, image, error)) {
        return false;
    }
    if (!ensureRoot(rootDirectory_, error)) {
        return false;
    }

    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(picture.data, QCryptographicHash::Sha256).toHex());
    const QString relativePath = hash + QLatin1Char('.') + extensionFor(image.format);
    const QString destination = QDir(rootDirectory_).filePath(relativePath);
    QFile existing(destination);
    if (existing.exists() && !QFileInfo(destination).isSymLink()
        && existing.size() <= maxArtworkBytes
        && existing.open(QIODevice::ReadOnly)) {
        const QByteArray current = existing.readAll();
        if (QCryptographicHash::hash(current, QCryptographicHash::Sha256).toHex()
            == hash.toLatin1()) {
            artwork = {
                hash,
                relativePath,
                image.mimeType,
                picture.data.size(),
                image.size.width(),
                image.size.height(),
                picture.description,
                picture.pictureType
            };
            return true;
        }
    }

    QSaveFile file(destination);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        error = {
            ArtworkErrorCode::WriteFailed,
            QStringLiteral("The managed artwork file could not be opened for writing."),
            file.errorString()
        };
        return false;
    }
    if (file.write(picture.data) != picture.data.size()) {
        error = {
            ArtworkErrorCode::WriteFailed,
            QStringLiteral("The complete artwork image could not be written."),
            file.errorString()
        };
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        error = {
            ArtworkErrorCode::WriteFailed,
            QStringLiteral("The artwork file could not be atomically finalized."),
            file.errorString()
        };
        return false;
    }

    artwork = {
        hash,
        relativePath,
        image.mimeType,
        picture.data.size(),
        image.size.width(),
        image.size.height(),
        picture.description,
        picture.pictureType
    };
    return true;
}

bool ArtworkStore::resolvePath(
    const QString& relativePath,
    QString& absolutePath,
    ArtworkError& error) const
{
    error = {};
    absolutePath.clear();
    static const QRegularExpression safeName(
        QStringLiteral("^[0-9a-f]{64}\\.(jpg|png|webp)$"));
    if (!safeName.match(relativePath).hasMatch()) {
        error = {
            ArtworkErrorCode::UnsafeReference,
            QStringLiteral("The artwork reference is outside the managed asset namespace."),
            {}
        };
        return false;
    }
    absolutePath = QDir(rootDirectory_).filePath(relativePath);
    const QFileInfo asset(absolutePath);
    if (!asset.exists()) {
        error = {
            ArtworkErrorCode::MissingAsset,
            QStringLiteral("The referenced managed artwork file is missing."),
            relativePath
        };
        return false;
    }
    if (!asset.isFile() || asset.isSymLink()) {
        error = {
            ArtworkErrorCode::UnsafeReference,
            QStringLiteral("The referenced artwork is not a regular managed file."),
            relativePath
        };
        return false;
    }
    if (asset.size() <= 0 || asset.size() > maxArtworkBytes) {
        error = {
            ArtworkErrorCode::ImageTooLarge,
            QStringLiteral("The managed artwork file has an invalid or excessive size."),
            relativePath
        };
        return false;
    }
    QFile file(absolutePath);
    if (!file.open(QIODevice::ReadOnly)) {
        error = {
            ArtworkErrorCode::StorageUnavailable,
            QStringLiteral("The referenced managed artwork file could not be read."),
            file.errorString()
        };
        return false;
    }
    const QString expectedHash = relativePath.section(QLatin1Char('.'), 0, 0);
    const QString actualHash = QString::fromLatin1(
        QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex());
    if (actualHash != expectedHash) {
        error = {
            ArtworkErrorCode::InvalidImage,
            QStringLiteral("The managed artwork file does not match its content hash."),
            relativePath
        };
        return false;
    }
    return true;
}

QStringList ArtworkStore::orphanedAssets(const QStringList& references, ArtworkError& error) const
{
    error = {};
    if (!QDir(rootDirectory_).exists()) {
        return {};
    }
    const QSet<QString> referenced(references.cbegin(), references.cend());
    const QDir root(rootDirectory_);
    const QFileInfoList files = root.entryInfoList(
        QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    QStringList orphans;
    static const QRegularExpression assetName(
        QStringLiteral("^[0-9a-f]{64}\\.(jpg|png|webp)$"));
    for (const QFileInfo& file : files) {
        if (!assetName.match(file.fileName()).hasMatch()) {
            continue;
        }
        if (!referenced.contains(file.fileName())) {
            orphans.append(file.fileName());
        }
    }
    Q_UNUSED(error);
    return orphans;
}

QStringList ArtworkStore::missingAssets(const QStringList& references, ArtworkError& error) const
{
    error = {};
    QStringList missing;
    for (const QString& reference : references) {
        QString absolutePath;
        if (!resolvePath(reference, absolutePath, error)) {
            if (error.code == ArtworkErrorCode::MissingAsset) {
                missing.append(reference);
                error = {};
                continue;
            }
            return {};
        }
        if (!QFileInfo(absolutePath).exists()) {
            missing.append(reference);
        }
    }
    return missing;
}

bool ArtworkStore::cleanStaleTemporaryFiles(
    qint64 olderThanMs,
    QStringList& removedPaths,
    ArtworkError& error) const
{
    error = {};
    removedPaths.clear();
    if (olderThanMs < 0) {
        error = {
            ArtworkErrorCode::InvalidArgument,
            QStringLiteral("The temporary-file age threshold cannot be negative."),
            QString::number(olderThanMs)
        };
        return false;
    }
    if (!QDir(rootDirectory_).exists()) {
        return true;
    }
    static const QRegularExpression temporaryName(
        QStringLiteral("^\\.[0-9a-f]{64}\\.(jpg|png|webp)\\.[A-Za-z0-9_-]+$"));
    const QDir root(rootDirectory_);
    const QFileInfoList files = root.entryInfoList(
        QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo& file : files) {
        if (!temporaryName.match(file.fileName()).hasMatch()
            || file.lastModified().toMSecsSinceEpoch() >= olderThanMs) {
            continue;
        }
        if (!QFile::remove(file.absoluteFilePath())) {
            error = {
                ArtworkErrorCode::WriteFailed,
                QStringLiteral("A stale temporary artwork file could not be removed."),
                file.absoluteFilePath()
            };
            return false;
        }
        removedPaths.append(file.absoluteFilePath());
    }
    return true;
}

QString ArtworkStore::rootDirectory() const
{
    return rootDirectory_;
}

} // namespace donya::metadata
