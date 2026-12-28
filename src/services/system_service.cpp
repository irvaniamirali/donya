#include "donya/services/system_service.h"

#include <QDateTime>
#include <QJsonArray>

#ifndef DONYA_APP_VERSION
#define DONYA_APP_VERSION "2.0.0"
#endif

#ifndef DONYA_BUILD_VERSION
#define DONYA_BUILD_VERSION DONYA_APP_VERSION
#endif

namespace donya::services {

SystemService::SystemService(bool developmentMode)
    : developmentMode_(developmentMode)
{
}

ServiceResult SystemService::handle(const bridge::Request& request) const
{
    if (request.method == QStringLiteral("system.ping")) {
        return {
            {
                {QStringLiteral("pong"), true},
                {QStringLiteral("timestamp"),
                    QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}
            },
            std::nullopt
        };
    }

    if (request.method == QStringLiteral("system.getInfo")) {
        return {
            {
                {QStringLiteral("applicationName"), QStringLiteral("Donya")},
                {QStringLiteral("applicationVersion"), QStringLiteral(DONYA_APP_VERSION)},
                {QStringLiteral("nativeBuildVersion"), QStringLiteral(DONYA_BUILD_VERSION)},
                {QStringLiteral("protocolVersion"), bridge::protocolVersion},
                {QStringLiteral("qtVersion"), QString::fromLatin1(qVersion())},
                {QStringLiteral("developmentMode"), developmentMode_}
            },
            std::nullopt
        };
    }

    if (request.method == QStringLiteral("system.getCapabilities")) {
        return {
            {
                {QStringLiteral("methods"), QJsonArray{
                    QStringLiteral("system.ping"),
                    QStringLiteral("system.getInfo"),
                    QStringLiteral("system.getCapabilities"),
                    QStringLiteral("audio.load"),
                    QStringLiteral("audio.play"),
                    QStringLiteral("audio.pause"),
                    QStringLiteral("audio.resume"),
                    QStringLiteral("audio.stop"),
                    QStringLiteral("audio.seek"),
                    QStringLiteral("audio.setVolume"),
                    QStringLiteral("audio.getState"),
                    QStringLiteral("metadata.extract"),
                    QStringLiteral("library.addRoot"),
                    QStringLiteral("library.listRoots"),
                    QStringLiteral("library.removeRoot"),
                    QStringLiteral("library.scan"),
                    QStringLiteral("library.cancelScan"),
                    QStringLiteral("library.search"),
                    QStringLiteral("library.getStatistics")
                }},
                {QStringLiteral("events"), QJsonArray{
                    QStringLiteral("system.statusChanged"),
                    QStringLiteral("system.notification"),
                    QStringLiteral("audio.stateChanged"),
                    QStringLiteral("audio.positionChanged"),
                    QStringLiteral("audio.durationChanged"),
                    QStringLiteral("audio.error"),
                    QStringLiteral("metadata.databaseStatus"),
                    QStringLiteral("metadata.completed"),
                    QStringLiteral("metadata.error"),
                    QStringLiteral("library.databaseStatus"),
                    QStringLiteral("library.roots"),
                    QStringLiteral("library.rootAdded"),
                    QStringLiteral("library.rootRemoved"),
                    QStringLiteral("library.scanProgress"),
                    QStringLiteral("library.scanCompleted"),
                    QStringLiteral("library.scanBatchCompleted"),
                    QStringLiteral("library.searchResults"),
                    QStringLiteral("library.statistics"),
                    QStringLiteral("library.scanCancellationRequested"),
                    QStringLiteral("library.operationCancelled"),
                    QStringLiteral("library.error")
                }}
            },
            std::nullopt
        };
    }

    return {
        {},
        bridge::ProtocolError{
            QStringLiteral("UNSUPPORTED_METHOD"),
            QStringLiteral("The requested method is not supported.")
        }
    };
}

} // namespace donya::services
