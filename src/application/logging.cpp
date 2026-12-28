#include "donya/application/logging.h"

#include <QMessageLogContext>
#include <QString>
#include <QtGlobal>

#include <spdlog/spdlog.h>

#include <cstdlib>

namespace donya::application {
namespace {

void qtMessageHandler(QtMsgType type, const QMessageLogContext&, const QString& message)
{
    spdlog::level::level_enum level = spdlog::level::info;
    switch (type) {
    case QtDebugMsg:
        level = spdlog::level::debug;
        break;
    case QtInfoMsg:
        level = spdlog::level::info;
        break;
    case QtWarningMsg:
        level = spdlog::level::warn;
        break;
    case QtCriticalMsg:
        level = spdlog::level::err;
        break;
    case QtFatalMsg:
        level = spdlog::level::critical;
        break;
    }

    spdlog::log(level, "{}", message.toStdString());
    if (type == QtFatalMsg) {
        std::abort();
    }
}

} // namespace

void initializeLogging()
{
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");
    spdlog::set_level(spdlog::level::info);
    spdlog::flush_on(spdlog::level::err);
    qInstallMessageHandler(qtMessageHandler);
    spdlog::info("Logging initialized");
}

void shutdownLogging()
{
    spdlog::info("Application shutdown");
    qInstallMessageHandler(nullptr);
    spdlog::shutdown();
}

} // namespace donya::application
