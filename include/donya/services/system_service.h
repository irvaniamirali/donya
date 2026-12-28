#pragma once

#include "donya/bridge/protocol.h"

namespace donya::services {

struct ServiceResult {
    QJsonObject payload;
    std::optional<bridge::ProtocolError> error;
};

class SystemService final {
public:
    explicit SystemService(bool developmentMode);

    [[nodiscard]] ServiceResult handle(const bridge::Request& request) const;

private:
    bool developmentMode_;
};

} // namespace donya::services
