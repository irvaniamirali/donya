#pragma once

#include "donya/bridge/protocol.h"
#include "donya/services/service_result.h"

namespace donya::services {

class SystemService final {
public:
    explicit SystemService(bool developmentMode);

    [[nodiscard]] ServiceResult handle(const bridge::Request& request) const;

private:
    bool developmentMode_;
};

} // namespace donya::services
