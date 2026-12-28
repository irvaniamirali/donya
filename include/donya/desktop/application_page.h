#pragma once

#include <QWebEnginePage>

namespace donya::desktop {

class ApplicationPage final : public QWebEnginePage {
    Q_OBJECT

public:
    ApplicationPage(QWebEngineProfile* profile, bool developmentMode, QObject* parent = nullptr);

protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool isMainFrame) override;
    QWebEnginePage* createWindow(WebWindowType type) override;
    void javaScriptConsoleMessage(
        JavaScriptConsoleMessageLevel level,
        const QString& message,
        int lineNumber,
        const QString& sourceId) override;

private:
    bool developmentMode_;
};

} // namespace donya::desktop
