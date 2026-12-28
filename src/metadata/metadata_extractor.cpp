#include "donya/metadata/metadata_extractor.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <limits>
#include <memory>
#include <string>

#include <flacfile.h>
#include <flacpicture.h>
#include <mpegfile.h>
#include <mp4file.h>
#include <tbytevector.h>
#include <tfile.h>
#include <tiostream.h>
#include <tpropertymap.h>
#include <tvariant.h>
#include <vorbisfile.h>
#include <wavfile.h>

namespace donya::metadata {
namespace {

constexpr qsizetype maxPictureBytes = 20 * 1024 * 1024;
constexpr qsizetype maxTotalPictureBytes = 40 * 1024 * 1024;
constexpr int maxPictures = 16;
constexpr qsizetype sniffBytes = 64 * 1024;

enum class Container {
    Flac,
    Mp3,
    Wav,
    Mp4,
    OggVorbis,
    Unknown
};

QString fromTagLib(const TagLib::String& value)
{
    const std::string utf8 = value.to8Bit(true);
    return QString::fromUtf8(utf8.data(), static_cast<qsizetype>(utf8.size()));
}

Container detectContainer(const QByteArray& header)
{
    if (header.startsWith("fLaC")) {
        return Container::Flac;
    }
    if (header.size() >= 12
        && (header.startsWith("RIFF") || header.startsWith("RF64"))
        && header.mid(8, 4) == "WAVE") {
        return Container::Wav;
    }
    if (header.size() >= 8 && header.mid(4, 4) == "ftyp") {
        return Container::Mp4;
    }
    if (header.startsWith("OggS") && header.indexOf(QByteArray("\x01vorbis", 7)) >= 0) {
        return Container::OggVorbis;
    }
    if (header.startsWith("ID3")) {
        return Container::Mp3;
    }
    const qsizetype scanLimit = std::min<qsizetype>(header.size() - 1, 4096);
    for (qsizetype i = 0; i < scanLimit; ++i) {
        const auto first = static_cast<unsigned char>(header.at(i));
        const auto second = static_cast<unsigned char>(header.at(i + 1));
        if (first != 0xff || (second & 0xe0) != 0xe0 || i + 3 >= header.size()) {
            continue;
        }
        const auto third = static_cast<unsigned char>(header.at(i + 2));
        const int version = (second >> 3) & 0x03;
        const int layer = (second >> 1) & 0x03;
        const int bitrateIndex = (third >> 4) & 0x0f;
        const int sampleRateIndex = (third >> 2) & 0x03;
        if (version != 0x01 && layer != 0 && bitrateIndex != 0x0f
            && sampleRateIndex != 0x03) {
            return Container::Mp3;
        }
    }
    return Container::Unknown;
}

std::unique_ptr<TagLib::File> openTagLibFile(
    Container container,
    const TagLib::FileName& fileName)
{
    switch (container) {
    case Container::Flac:
        return std::make_unique<TagLib::FLAC::File>(fileName, true,
            TagLib::AudioProperties::Accurate);
    case Container::Mp3:
        return std::make_unique<TagLib::MPEG::File>(fileName, true,
            TagLib::AudioProperties::Accurate);
    case Container::Wav:
        return std::make_unique<TagLib::RIFF::WAV::File>(fileName, true,
            TagLib::AudioProperties::Accurate);
    case Container::Mp4:
        return std::make_unique<TagLib::MP4::File>(fileName, true,
            TagLib::AudioProperties::Accurate);
    case Container::OggVorbis:
        return std::make_unique<TagLib::Ogg::Vorbis::File>(fileName, true,
            TagLib::AudioProperties::Accurate);
    case Container::Unknown:
        break;
    }
    return {};
}

QStringList propertyValues(const TagLib::PropertyMap& properties, const char* key)
{
    QStringList values;
    const TagLib::StringList& list = properties[TagLib::String(key, TagLib::String::UTF8)];
    for (const TagLib::String& value : list) {
        const QString converted = fromTagLib(value);
        if (!converted.trimmed().isEmpty()) {
            values.append(converted);
        }
    }
    return values;
}

std::optional<QString> firstProperty(const TagLib::PropertyMap& properties, const char* key)
{
    const QStringList values = propertyValues(properties, key);
    if (values.isEmpty()) {
        return std::nullopt;
    }
    return values.constFirst();
}

std::optional<int> positiveInteger(QString text)
{
    const QRegularExpression expression(
        QStringLiteral("^\\s*(\\d+)(?:\\s*/\\s*(\\d+))?\\s*$"));
    const auto match = expression.match(text);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    bool ok = false;
    const uint number = match.captured(1).toUInt(&ok);
    if (!ok || number == 0 || number > static_cast<uint>(std::numeric_limits<int>::max())) {
        return std::nullopt;
    }
    return static_cast<int>(number);
}

std::optional<int> pairTotal(QString text)
{
    const QRegularExpression expression(
        QStringLiteral("^\\s*\\d+\\s*/\\s*(\\d+)\\s*$"));
    const auto match = expression.match(text);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    bool ok = false;
    const uint number = match.captured(1).toUInt(&ok);
    if (!ok || number == 0 || number > static_cast<uint>(std::numeric_limits<int>::max())) {
        return std::nullopt;
    }
    return static_cast<int>(number);
}

int pictureTypeFromName(QString name)
{
    name = name.trimmed().toCaseFolded();
    if (name == QStringLiteral("front cover")) return 3;
    if (name == QStringLiteral("back cover")) return 4;
    if (name == QStringLiteral("leaflet page")) return 5;
    if (name == QStringLiteral("media")) return 6;
    if (name == QStringLiteral("lead artist/performer")) return 7;
    if (name == QStringLiteral("artist/performer") || name == QStringLiteral("artist")) return 8;
    if (name == QStringLiteral("composer")) return 11;
    if (name == QStringLiteral("band/orchestra")) return 10;
    if (name == QStringLiteral("publisher/studio logo")) return 19;
    bool ok = false;
    const int numeric = name.toInt(&ok);
    return ok && numeric >= 0 && numeric <= 20 ? numeric : 0;
}

bool appendPicture(
    const QByteArray& data,
    const QString& mimeType,
    const QString& description,
    int pictureType,
    qsizetype& totalBytes,
    TrackMetadata& metadata)
{
    if (data.isEmpty() || data.size() > maxPictureBytes
        || totalBytes + data.size() > maxTotalPictureBytes
        || metadata.artwork.size() >= maxPictures) {
        return false;
    }
    totalBytes += data.size();
    metadata.artwork.append({data, mimeType, description, pictureType});
    return true;
}

} // namespace

bool MetadataExtractor::extract(
    const QString& filePath,
    TrackMetadata& metadata,
    MetadataError& error) const
{
    metadata = {};
    error = {};
    if (filePath.trimmed().isEmpty() || !QFileInfo(filePath).isAbsolute()) {
        error = {
            MetadataErrorCode::InvalidPath,
            QStringLiteral("An absolute media file path is required."),
            {}
        };
        return false;
    }
    const QFileInfo fileInfo(filePath);
    if (!fileInfo.exists()) {
        error = {
            MetadataErrorCode::FileNotFound,
            QStringLiteral("The selected media file does not exist."),
            {}
        };
        return false;
    }
    if (!fileInfo.isFile()) {
        error = {
            MetadataErrorCode::InvalidPath,
            QStringLiteral("The selected path is not a regular file."),
            {}
        };
        return false;
    }
    if (!fileInfo.isReadable()) {
        error = {
            MetadataErrorCode::FileAccessDenied,
            QStringLiteral("The selected media file is not readable."),
            {}
        };
        return false;
    }

    QFile input(fileInfo.canonicalFilePath());
    if (!input.open(QIODevice::ReadOnly)) {
        error = {
            MetadataErrorCode::FileAccessDenied,
            QStringLiteral("The selected media file could not be opened."),
            input.errorString()
        };
        return false;
    }
    const QByteArray header = input.read(sniffBytes);
    input.close();
    if (header.isEmpty()) {
        error = {
            MetadataErrorCode::InvalidMedia,
            QStringLiteral("The selected media file is empty or unreadable."),
            {}
        };
        return false;
    }
    const Container container = detectContainer(header);
    if (container == Container::Unknown) {
        error = {
            MetadataErrorCode::UnsupportedFormat,
            QStringLiteral("The media container is not supported by the metadata extractor."),
            {}
        };
        return false;
    }

#ifdef _WIN32
    const std::wstring nativePathStorage = fileInfo.canonicalFilePath().toStdWString();
    const TagLib::FileName nativePath(nativePathStorage.c_str());
#else
    const QByteArray nativePathStorage = QFile::encodeName(fileInfo.canonicalFilePath());
    const TagLib::FileName nativePath(nativePathStorage.constData());
#endif
    std::unique_ptr<TagLib::File> tagFile = openTagLibFile(container, nativePath);
    if (!tagFile || !tagFile->isValid()) {
        error = {
            MetadataErrorCode::InvalidMedia,
            QStringLiteral("TagLib could not parse the recognized audio container."),
            {}
        };
        return false;
    }

    TrackMetadata extracted;
    extracted.filePath = fileInfo.canonicalFilePath();
    extracted.fileSize = fileInfo.size();
    extracted.fileModifiedMs = fileInfo.lastModified().toMSecsSinceEpoch();
    extracted.extractedAt = QDateTime::currentDateTimeUtc();

    const TagLib::PropertyMap properties = tagFile->properties();
    extracted.title = firstProperty(properties, "TITLE");
    extracted.artists = propertyValues(properties, "ARTIST");
    extracted.albumTitle = firstProperty(properties, "ALBUM");
    extracted.albumArtists = propertyValues(properties, "ALBUMARTIST");
    if (extracted.albumArtists.isEmpty()) {
        extracted.albumArtists = propertyValues(properties, "ALBUM ARTIST");
    }
    extracted.genres = propertyValues(properties, "GENRE");
    extracted.comment = firstProperty(properties, "COMMENT");
    extracted.releaseDate = firstProperty(properties, "DATE");
    if (!extracted.releaseDate) {
        extracted.releaseDate = firstProperty(properties, "YEAR");
    }

    const auto trackValues = propertyValues(properties, "TRACKNUMBER");
    if (!trackValues.isEmpty()) {
        extracted.trackNumber = positiveInteger(trackValues.constFirst());
        extracted.trackTotal = pairTotal(trackValues.constFirst());
    }
    if (const auto total = firstProperty(properties, "TRACKTOTAL")) {
        extracted.trackTotal = positiveInteger(*total);
    } else if (const auto total = firstProperty(properties, "TOTALTRACKS")) {
        extracted.trackTotal = positiveInteger(*total);
    }
    const auto discValues = propertyValues(properties, "DISCNUMBER");
    if (!discValues.isEmpty()) {
        extracted.discNumber = positiveInteger(discValues.constFirst());
        extracted.discTotal = pairTotal(discValues.constFirst());
    }
    if (const auto total = firstProperty(properties, "DISCTOTAL")) {
        extracted.discTotal = positiveInteger(*total);
    } else if (const auto total = firstProperty(properties, "TOTALDISCS")) {
        extracted.discTotal = positiveInteger(*total);
    }

    TagLib::AudioProperties* audio = tagFile->audioProperties();
    if (!audio) {
        error = {
            MetadataErrorCode::InvalidMedia,
            QStringLiteral("The recognized container does not contain usable audio properties."),
            {}
        };
        return false;
    }
    const int lengthMs = audio->lengthInMilliseconds();
    if (lengthMs > 0) extracted.durationMs = lengthMs;
    if (audio->bitrate() > 0) extracted.bitrateKbps = audio->bitrate();
    if (audio->sampleRate() > 0) extracted.sampleRate = audio->sampleRate();
    if (audio->channels() > 0) extracted.channels = audio->channels();
    if (const auto codec = firstProperty(properties, "CODEC")) {
        extracted.codec = codec;
    }

    qsizetype totalPictureBytes = 0;
    const auto complexPictures = tagFile->complexProperties(TagLib::String("PICTURE"));
    for (const TagLib::VariantMap& fields : complexPictures) {
        bool validData = false;
        const TagLib::ByteVector bytes =
            fields[TagLib::String("data")].toByteVector(&validData);
        if (!validData || bytes.isEmpty()) {
            ++extracted.artworkWarnings;
            continue;
        }
        bool validMime = false;
        bool validDescription = false;
        bool validType = false;
        const QString mime = fromTagLib(
            fields[TagLib::String("mimeType")].toString(&validMime));
        const QString description = fromTagLib(
            fields[TagLib::String("description")].toString(&validDescription));
        const QString type = fromTagLib(
            fields[TagLib::String("pictureType")].toString(&validType));
        if (!appendPicture(
            QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size())),
            validMime ? mime : QString{},
            validDescription ? description : QString{},
            validType ? pictureTypeFromName(type) : 0,
            totalPictureBytes,
            extracted)) {
            ++extracted.artworkWarnings;
        }
    }
    if (extracted.artwork.isEmpty()) {
        if (auto* flac = dynamic_cast<TagLib::FLAC::File*>(tagFile.get())) {
            for (TagLib::FLAC::Picture* picture : flac->pictureList()) {
                if (!picture) {
                    ++extracted.artworkWarnings;
                    continue;
                }
                const TagLib::ByteVector bytes = picture->data();
                if (!appendPicture(
                    QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size())),
                    fromTagLib(picture->mimeType()),
                    fromTagLib(picture->description()),
                    static_cast<int>(picture->type()),
                    totalPictureBytes,
                    extracted)) {
                    ++extracted.artworkWarnings;
                }
            }
        }
    }

    const bool hasTags = extracted.title.has_value()
        || !extracted.artists.isEmpty()
        || extracted.albumTitle.has_value()
        || !extracted.albumArtists.isEmpty()
        || !extracted.genres.isEmpty()
        || extracted.comment.has_value()
        || extracted.releaseDate.has_value()
        || !extracted.artwork.isEmpty();
    if (!hasTags) {
        extracted.status = MetadataStatus::NoEmbeddedMetadata;
    } else if (extracted.title && !extracted.artists.isEmpty()
        && extracted.albumTitle) {
        extracted.status = MetadataStatus::Complete;
    } else {
        extracted.status = MetadataStatus::Partial;
    }

    metadata = std::move(extracted);
    return true;
}

} // namespace donya::metadata
