#pragma once

#include "donya/bridge/protocol.h"

#include <optional>

namespace donya::services {

struct ServiceResult {
    QJsonObject payload;
    std::optional<bridge::ProtocolError> error;
};

} // namespace donya::services
