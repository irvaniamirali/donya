#pragma once

#include <QJsonObject>
#include <QString>

#include <optional>

namespace donya::bridge {

inline constexpr int protocolVersion = 1;

struct Request {
    QString requestId;
    QString method;
    QJsonObject payload;
};

struct ProtocolError {
    QString code;
    QString message;
};

struct ParseResult {
    std::optional<Request> request;
    std::optional<ProtocolError> error;
    QString requestId;
};

[[nodiscard]] ParseResult parseRequest(const QString& json);
[[nodiscard]] QString successResponse(const QString& requestId, const QJsonObject& payload);
[[nodiscard]] QString errorResponse(
    const QString& requestId,
    const ProtocolError& error);
[[nodiscard]] QString eventMessage(const QString& event, const QJsonObject& payload);

} // namespace donya::bridge
