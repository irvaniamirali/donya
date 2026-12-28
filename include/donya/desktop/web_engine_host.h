#pragma once

#include <QWidget>
#include <QElapsedTimer>

class QLabel;
class QStackedWidget;
class QWebEnginePage;
class QWebEngineProfile;
class QWebEngineView;

namespace donya::desktop {

class WebEngineHost final : public QWidget {
    Q_OBJECT

public:
    explicit WebEngineHost(bool developmentMode, QWidget* parent = nullptr);
    ~WebEngineHost() override;

    void shutdown();
    void startIntegrationSmokeTest();

signals:
    void integrationSmokeTestFinished(bool success, const QString& message);

private:
    void showLoadError(const QString& message);
    void checkIntegrationSmokeTest();

    bool developmentMode_;
    bool isShutdown_ = false;
    QWebEngineProfile* profile_ = nullptr;
    QWebEngineView* view_ = nullptr;
    QWebEnginePage* page_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    QElapsedTimer smokeTestTimer_;
    bool smokeTestActive_ = false;
    bool smokeTestReloaded_ = false;
    bool smokeTestCheckPending_ = false;
};

} // namespace donya::desktop
