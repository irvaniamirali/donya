#include "donya/metadata/metadata_types.h"

namespace donya::metadata {

QString metadataStatusName(MetadataStatus status)
{
    switch (status) {
    case MetadataStatus::Complete: return QStringLiteral("complete");
    case MetadataStatus::Partial: return QStringLiteral("partial");
    case MetadataStatus::NoEmbeddedMetadata: return QStringLiteral("no_embedded_metadata");
    }
    return QStringLiteral("partial");
}

QString metadataErrorCodeName(MetadataErrorCode code)
{
    switch (code) {
    case MetadataErrorCode::InvalidPath: return QStringLiteral("INVALID_FILE_PATH");
    case MetadataErrorCode::FileNotFound: return QStringLiteral("FILE_NOT_FOUND");
    case MetadataErrorCode::FileAccessDenied: return QStringLiteral("FILE_ACCESS_DENIED");
    case MetadataErrorCode::UnsupportedFormat: return QStringLiteral("UNSUPPORTED_FORMAT");
    case MetadataErrorCode::InvalidMedia: return QStringLiteral("INVALID_MEDIA");
    case MetadataErrorCode::ExtractionFailed: return QStringLiteral("METADATA_EXTRACTION_FAILED");
    }
    return QStringLiteral("METADATA_EXTRACTION_FAILED");
}

} // namespace donya::metadata
