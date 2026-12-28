#include "donya/bridge/web_channel_bridge.h"

#include "donya/metadata/metadata_types.h"

#include <QApplication>
#include <QFileDialog>
#include <QJsonObject>
#include <QJsonValue>
#include <QTimer>

#include <algorithm>
#include <cmath>

#include <spdlog/spdlog.h>

namespace donya::bridge {
namespace {

ProtocolError invalidArgument(const QString& message)
{
    return {QStringLiteral("INVALID_ARGUMENT"), message};
}

bool integerValue(const QJsonValue& value, qint64& result)
{
    if (!value.isDouble()) {
        return false;
    }
    const double number = value.toDouble();
    if (!std::isfinite(number) || std::floor(number) != number
        || number < 0
        || number > 9007199254740991.0) {
        return false;
    }
    result = static_cast<qint64>(number);
    return true;
}

QJsonObject acceptedPayload(bool alreadyQueued = false)
{
    return {
        {QStringLiteral("accepted"), true},
        {QStringLiteral("alreadyQueued"), alreadyQueued}
    };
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
    connect(&musicLibraryService_, &services::MusicLibraryService::eventPublished,
        this, &WebChannelBridge::publishEvent);
    metadataService_.start();
    musicLibraryService_.start();
}

WebChannelBridge::~WebChannelBridge()
{
    if (directoryDialog_) {
        directoryDialog_->close();
    }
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

    if (request.method.startsWith(QStringLiteral("library."))) {
        const auto respond = [this, &request](const services::ServiceResult& result) {
            if (result.error) {
                emit messageToFrontend(errorResponse(request.requestId, *result.error));
            } else {
                emit messageToFrontend(successResponse(request.requestId, result.payload));
            }
        };
        if (request.method == QStringLiteral("library.addRoot")) {
            if (directoryDialog_) {
                emit messageToFrontend(errorResponse(request.requestId, {
                    QStringLiteral("OPERATION_IN_PROGRESS"),
                    QStringLiteral("A music-directory picker is already open.")
                }));
                return;
            }
            auto* dialog = new QFileDialog(
                QApplication::activeWindow(), QStringLiteral("Add Music Directory"));
            dialog->setFileMode(QFileDialog::Directory);
            dialog->setOption(QFileDialog::ShowDirsOnly, true);
            dialog->setWindowModality(Qt::WindowModal);
            directoryDialog_ = dialog;
            const QString requestId = request.requestId;
            connect(dialog, &QFileDialog::accepted, this, [this, dialog, requestId] {
                const QStringList selected = dialog->selectedFiles();
                directoryDialog_.clear();
                dialog->deleteLater();
                if (selected.isEmpty()) {
                    publishEvent(QStringLiteral("library.operationCancelled"), {
                        {QStringLiteral("requestId"), requestId}
                    });
                    return;
                }
                const services::ServiceResult result =
                    musicLibraryService_.addRoot(requestId, selected.constFirst());
                if (result.error) {
                    publishEvent(QStringLiteral("library.error"), {
                        {QStringLiteral("requestId"), requestId},
                        {QStringLiteral("code"), result.error->code},
                        {QStringLiteral("message"), result.error->message}
                    });
                }
            });
            connect(dialog, &QFileDialog::rejected, this, [this, dialog, requestId] {
                directoryDialog_.clear();
                dialog->deleteLater();
                publishEvent(QStringLiteral("library.operationCancelled"), {
                    {QStringLiteral("requestId"), requestId}
                });
            });
            dialog->open();
            emit messageToFrontend(successResponse(request.requestId, acceptedPayload()));
            return;
        }
        if (request.method == QStringLiteral("library.listRoots")) {
            respond(musicLibraryService_.listRoots(request.requestId));
            return;
        }
        if (request.method == QStringLiteral("library.removeRoot")) {
            qint64 rootId = 0;
            if (!integerValue(request.payload.value(QStringLiteral("rootId")), rootId)
                || rootId <= 0) {
                emit messageToFrontend(errorResponse(request.requestId, invalidArgument(
                    QStringLiteral("rootId must be a positive integer."))));
                return;
            }
            respond(musicLibraryService_.removeRoot(request.requestId, rootId));
            return;
        }
        if (request.method == QStringLiteral("library.scan")
            || request.method == QStringLiteral("library.cancelScan")) {
            qint64 rootId = 0;
            const QJsonValue rootValue = request.payload.value(QStringLiteral("rootId"));
            if (!rootValue.isUndefined()
                && (!integerValue(rootValue, rootId) || rootId < 0)) {
                emit messageToFrontend(errorResponse(request.requestId, invalidArgument(
                    QStringLiteral("rootId must be zero or a positive integer."))));
                return;
            }
            respond(request.method == QStringLiteral("library.scan")
                    ? musicLibraryService_.scan(request.requestId, rootId)
                    : musicLibraryService_.cancelScan(request.requestId, rootId));
            return;
        }
        if (request.method == QStringLiteral("library.search")) {
            const QJsonValue textValue = request.payload.value(QStringLiteral("text"));
            if (!textValue.isUndefined() && !textValue.isString()) {
                emit messageToFrontend(errorResponse(request.requestId, invalidArgument(
                    QStringLiteral("text must be a string."))));
                return;
            }
            qint64 offset = 0;
            qint64 limitValue = 50;
            if (!request.payload.value(QStringLiteral("offset")).isUndefined()
                && !integerValue(request.payload.value(QStringLiteral("offset")), offset)) {
                emit messageToFrontend(errorResponse(request.requestId, invalidArgument(
                    QStringLiteral("offset must be a non-negative integer."))));
                return;
            }
            if (!request.payload.value(QStringLiteral("limit")).isUndefined()
                && !integerValue(request.payload.value(QStringLiteral("limit")), limitValue)) {
                emit messageToFrontend(errorResponse(request.requestId, invalidArgument(
                    QStringLiteral("limit must be an integer."))));
                return;
            }
            const QString sortField = request.payload.value(QStringLiteral("sortField"))
                .toString(QStringLiteral("title"));
            const QString sortOrder = request.payload.value(QStringLiteral("sortOrder"))
                .toString(QStringLiteral("asc"));
            library::SortField parsedSortField;
            library::SortOrder parsedSortOrder;
            if (!library::parseSortField(sortField, parsedSortField)
                || !library::parseSortOrder(sortOrder, parsedSortOrder)) {
                emit messageToFrontend(errorResponse(request.requestId, invalidArgument(
                    QStringLiteral("sortField or sortOrder is invalid."))));
                return;
            }
            respond(musicLibraryService_.search(
                request.requestId,
                textValue.toString(),
                offset,
                static_cast<int>(std::min<qint64>(limitValue, 101)),
                parsedSortField,
                parsedSortOrder));
            return;
        }
        if (request.method == QStringLiteral("library.getStatistics")) {
            respond(musicLibraryService_.statistics(request.requestId));
            return;
        }
        emit messageToFrontend(errorResponse(request.requestId, {
            QStringLiteral("UNSUPPORTED_METHOD"),
            QStringLiteral("The requested music-library method is not supported.")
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
    if (!payload.contains(QStringLiteral("sessionId"))) {
        payload.insert(QStringLiteral("sessionId"), frontendSessionId_);
    }
    emit messageToFrontend(eventMessage(event, payload));
}

} // namespace donya::bridge
