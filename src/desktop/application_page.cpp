#include "donya/desktop/application_page.h"

#include <QUrl>

#include <spdlog/spdlog.h>

#include <string>

namespace donya::desktop {
namespace {

bool isDevelopmentOrigin(const QUrl& url)
{
    return url.scheme() == QStringLiteral("http")
        && url.host() == QStringLiteral("127.0.0.1")
        && url.port() == 5173;
}

} // namespace

ApplicationPage::ApplicationPage(
    QWebEngineProfile* profile,
    bool developmentMode,
    QObject* parent)
    : QWebEnginePage(profile, parent)
    , developmentMode_(developmentMode)
{
}

bool ApplicationPage::acceptNavigationRequest(
    const QUrl& url,
    NavigationType type,
    bool isMainFrame)
{
    Q_UNUSED(type);
    if (developmentMode_ && isDevelopmentOrigin(url)) {
        return true;
    }
    return isMainFrame
        && url.scheme() == QStringLiteral("qrc")
        && (url.path() == QStringLiteral("/index.html")
            || url.path().startsWith(QStringLiteral("/assets/")));
}

QWebEnginePage* ApplicationPage::createWindow(WebWindowType type)
{
    Q_UNUSED(type);
    return nullptr;
}

void ApplicationPage::javaScriptConsoleMessage(
    JavaScriptConsoleMessageLevel level,
    const QString& message,
    int lineNumber,
    const QString& sourceId)
{
    const std::string source = sourceId.toStdString();
    const std::string text = message.toStdString();
    switch (level) {
    case JavaScriptConsoleMessageLevel::ErrorMessageLevel:
        spdlog::error("WebEngine JavaScript {}:{}: {}", source, lineNumber, text);
        break;
    case JavaScriptConsoleMessageLevel::WarningMessageLevel:
        spdlog::warn("WebEngine JavaScript {}:{}: {}", source, lineNumber, text);
        break;
    case JavaScriptConsoleMessageLevel::InfoMessageLevel:
        spdlog::info("WebEngine JavaScript {}:{}: {}", source, lineNumber, text);
        break;
    default:
        spdlog::debug("WebEngine JavaScript {}:{}: {}", source, lineNumber, text);
        break;
    }
}

} // namespace donya::desktop
