#include "donya/bridge/web_channel_bridge.h"

#include "donya/metadata/metadata_types.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QTimer>

#include <spdlog/spdlog.h>

namespace donya::bridge {
namespace {

ProtocolError invalidArgument(const QString& message)
{
    return {QStringLiteral("INVALID_ARGUMENT"), message};
}

} // namespace

WebChannelBridge::WebChannelBridge(bool developmentMode, QObject* parent)
    : QObject(parent)
    , systemService_(developmentMode)
{
    connect(&audioService_, &services::AudioService::eventPublished,
        this, &WebChannelBridge::publishEvent);
    connect(&metadataService_, &services::MetadataService::eventPublished,
        this, &WebChannelBridge::publishEvent);
    metadataService_.start();
}

void WebChannelBridge::resetFrontendSession()
{
    frontendSessionId_.clear();
}

void WebChannelBridge::sendMessage(const QString& serializedRequest)
{
    const ParseResult parsed = parseRequest(serializedRequest);
    if (!parsed.request) {
        const ProtocolError error = parsed.error.value_or(ProtocolError{
            QStringLiteral("INTERNAL_ERROR"),
            QStringLiteral("The request could not be processed.")
        });
        spdlog::warn("Rejected WebChannel message code={}", error.code.toStdString());
        emit messageToFrontend(errorResponse(
            parsed.requestId,
            error));
        return;
    }

    const Request& request = *parsed.request;
    if (request.method == QStringLiteral("system.frontendReady")) {
        const QJsonValue sessionValue = request.payload.value(QStringLiteral("sessionId"));
        if (!sessionValue.isString() || sessionValue.toString().trimmed().isEmpty()
            || sessionValue.toString().size() > 128) {
            emit messageToFrontend(errorResponse(request.requestId, invalidArgument(
                QStringLiteral("A valid frontend sessionId is required."))));
            return;
        }
        frontendSessionId_ = sessionValue.toString();
        emit messageToFrontend(successResponse(request.requestId, QJsonObject{
            {QStringLiteral("ready"), true},
            {QStringLiteral("sessionId"), frontendSessionId_}
        }));

        const QString sessionId = frontendSessionId_;
        QTimer::singleShot(0, this, [this, sessionId] {
            if (sessionId != frontendSessionId_) {
                return;
            }
            publishEvent(QStringLiteral("system.statusChanged"), QJsonObject{
                {QStringLiteral("status"), QStringLiteral("ready")},
                {QStringLiteral("sessionId"), sessionId}
            });
            publishEvent(QStringLiteral("system.notification"), QJsonObject{
                {QStringLiteral("level"), QStringLiteral("info")},
                {QStringLiteral("message"), QStringLiteral("The native bridge is ready.")},
                {QStringLiteral("sessionId"), sessionId}
            });
        });
        return;
    }

    if (request.method == QStringLiteral("metadata.extract")) {
        const QJsonValue pathValue = request.payload.value(QStringLiteral("filePath"));
        if (!pathValue.isString()) {
            emit messageToFrontend(errorResponse(request.requestId, invalidArgument(
                QStringLiteral("filePath must be an absolute local path."))));
            return;
        }
        if (const auto error = metadataService_.extract(
                request.requestId, pathValue.toString())) {
            emit messageToFrontend(errorResponse(request.requestId, {
                donya::metadata::metadataErrorCodeName(error->code),
                error->message
            }));
            return;
        }
        emit messageToFrontend(successResponse(request.requestId, {
            {QStringLiteral("accepted"), true}
        }));
        return;
    }

    const services::ServiceResult result = request.method.startsWith(QStringLiteral("audio."))
        ? audioService_.handle(request)
        : systemService_.handle(request);
    if (result.error) {
        spdlog::warn("Rejected WebChannel method code={}", result.error->code.toStdString());
        emit messageToFrontend(errorResponse(request.requestId, *result.error));
        return;
    }

    emit messageToFrontend(successResponse(request.requestId, result.payload));
}

void WebChannelBridge::publishEvent(const QString& event, QJsonObject payload)
{
    emit messageToFrontend(eventMessage(event, payload));
}

} // namespace donya::bridge
