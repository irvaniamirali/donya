#pragma once

#include "donya/metadata/metadata_types.h"

namespace donya::metadata {

class MetadataExtractor final {
public:
    [[nodiscard]] bool extract(
        const QString& filePath,
        TrackMetadata& metadata,
        MetadataError& error) const;
};

} // namespace donya::metadata
