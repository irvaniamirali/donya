#pragma once

#include <QMainWindow>

namespace donya::desktop {
class WebEngineHost;
}

namespace donya::application {

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(bool developmentMode, QWidget* parent = nullptr);
    ~MainWindow() override;

    void startIntegrationSmokeTest();

signals:
    void integrationSmokeTestFinished(bool success, const QString& message);

private:
    desktop::WebEngineHost* webEngineHost_ = nullptr;
};

} // namespace donya::application
