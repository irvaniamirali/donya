#include "donya/application/logging.h"
#include "donya/application/main_window.h"

#include <QApplication>
#include <QCoreApplication>
#include <QSurfaceFormat>
#include <Qt>

#include <spdlog/spdlog.h>

#ifndef DONYA_APP_VERSION
#define DONYA_APP_VERSION "2.0.0"
#endif

#ifndef DONYA_ENABLE_DEV_SERVER
#define DONYA_ENABLE_DEV_SERVER 0
#endif

int main(int argc, char* argv[])
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    QApplication application(argc, argv);
    application.setApplicationName(QStringLiteral("Donya"));
    application.setApplicationVersion(QStringLiteral(DONYA_APP_VERSION));
    application.setOrganizationName(QStringLiteral("irvaniamirali"));
    application.setOrganizationDomain(QStringLiteral("github.com"));

    donya::application::initializeLogging();
    spdlog::info("Starting Donya {} with Qt {}", DONYA_APP_VERSION, qVersion());

    constexpr bool developmentMode = DONYA_ENABLE_DEV_SERVER != 0;
    int exitCode = 0;
    {
        donya::application::MainWindow window(developmentMode);
        window.show();

        QObject::connect(&application, &QCoreApplication::aboutToQuit, [] {
            spdlog::info("Application event loop is stopping");
        });
        if (application.arguments().contains(QStringLiteral("--smoke-test"))) {
            QObject::connect(&window, &donya::application::MainWindow::integrationSmokeTestFinished,
                &application, [&application](bool success, const QString& message) {
                    if (success) {
                        spdlog::info("WebChannel integration smoke test passed: {}", message.toStdString());
                    } else {
                        spdlog::error("WebChannel integration smoke test failed: {}", message.toStdString());
                    }
                    application.exit(success ? 0 : 1);
                });
            window.startIntegrationSmokeTest();
        }
        exitCode = application.exec();
    }
    donya::application::shutdownLogging();
    return exitCode;
}
