#include "donya/bridge/protocol.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>

namespace donya::bridge {
namespace {

ParseResult failure(QString requestId, QString code, QString message)
{
    return {
        std::nullopt,
        ProtocolError{std::move(code), std::move(message)},
        std::move(requestId)
    };
}

QString stringField(const QJsonObject& object, const QString& name)
{
    const QJsonValue value = object.value(name);
    return value.isString() ? value.toString() : QString{};
}

} // namespace

ParseResult parseRequest(const QString& json)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        return failure({}, QStringLiteral("INVALID_JSON"),
            QStringLiteral("The request must be a JSON object."));
    }

    const QJsonObject object = document.object();
    const QString requestId = stringField(object, QStringLiteral("requestId"));

    const QJsonValue version = object.value(QStringLiteral("protocolVersion"));
    if (!version.isDouble() || version.toInt(-1) != protocolVersion) {
        return failure(requestId, QStringLiteral("UNSUPPORTED_PROTOCOL_VERSION"),
            QStringLiteral("The requested bridge protocol version is not supported."));
    }

    if (stringField(object, QStringLiteral("type")) != QStringLiteral("request")) {
        return failure(requestId, QStringLiteral("INVALID_REQUEST"),
            QStringLiteral("The message type must be 'request'."));
    }

    if (requestId.trimmed().isEmpty() || requestId.size() > 128) {
        return failure(requestId, QStringLiteral("INVALID_REQUEST"),
            QStringLiteral("A non-empty requestId of at most 128 characters is required."));
    }

    const QString method = stringField(object, QStringLiteral("method"));
    if (method.trimmed().isEmpty() || method.size() > 128) {
        return failure(requestId, QStringLiteral("INVALID_REQUEST"),
            QStringLiteral("A non-empty method of at most 128 characters is required."));
    }

    const QJsonValue payload = object.value(QStringLiteral("payload"));
    if (!payload.isObject()) {
        return failure(requestId, QStringLiteral("INVALID_ARGUMENT"),
            QStringLiteral("The request payload must be a JSON object."));
    }

    return {
        Request{requestId, method, payload.toObject()},
        std::nullopt,
        requestId
    };
}

QString successResponse(const QString& requestId, const QJsonObject& payload)
{
    const QJsonObject response{
        {QStringLiteral("protocolVersion"), protocolVersion},
        {QStringLiteral("type"), QStringLiteral("response")},
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("success"), true},
        {QStringLiteral("payload"), payload}
    };
    return QString::fromUtf8(QJsonDocument(response).toJson(QJsonDocument::Compact));
}

QString errorResponse(const QString& requestId, const ProtocolError& error)
{
    const QJsonObject response{
        {QStringLiteral("protocolVersion"), protocolVersion},
        {QStringLiteral("type"), QStringLiteral("response")},
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("success"), false},
        {QStringLiteral("error"), QJsonObject{
            {QStringLiteral("code"), error.code},
            {QStringLiteral("message"), error.message}
        }}
    };
    return QString::fromUtf8(QJsonDocument(response).toJson(QJsonDocument::Compact));
}

QString eventMessage(const QString& event, const QJsonObject& payload)
{
    const QJsonObject message{
        {QStringLiteral("protocolVersion"), protocolVersion},
        {QStringLiteral("type"), QStringLiteral("event")},
        {QStringLiteral("event"), event},
        {QStringLiteral("payload"), payload}
    };
    return QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact));
}

} // namespace donya::bridge
