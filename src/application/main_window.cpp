#include "donya/application/main_window.h"

#include "donya/desktop/web_engine_host.h"

#include <QSize>

namespace donya::application {

MainWindow::MainWindow(bool developmentMode, QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("Donya"));
    resize(QSize(1100, 760));
    setMinimumSize(QSize(760, 520));

    webEngineHost_ = new desktop::WebEngineHost(developmentMode, this);
    connect(webEngineHost_, &desktop::WebEngineHost::integrationSmokeTestFinished,
        this, &MainWindow::integrationSmokeTestFinished);
    setCentralWidget(webEngineHost_);
}

MainWindow::~MainWindow()
{
    if (webEngineHost_) {
        webEngineHost_->shutdown();
    }
}

void MainWindow::startIntegrationSmokeTest()
{
    webEngineHost_->startIntegrationSmokeTest();
}

} // namespace donya::application
