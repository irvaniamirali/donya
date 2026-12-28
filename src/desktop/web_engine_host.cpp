#include "donya/desktop/web_engine_host.h"

#include "donya/bridge/web_channel_bridge.h"
#include "donya/desktop/application_page.h"

#include <QFile>
#include <QLabel>
#include <QElapsedTimer>
#include <QStackedWidget>
#include <QTimer>
#include <QUrl>
#include <QWebChannel>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineView>
#include <QVBoxLayout>

#include <spdlog/spdlog.h>

namespace donya::desktop {
namespace {

class ApplicationRequestInterceptor final : public QWebEngineUrlRequestInterceptor {
public:
    ApplicationRequestInterceptor(bool developmentMode, QObject* parent)
        : QWebEngineUrlRequestInterceptor(parent)
        , developmentMode_(developmentMode)
    {
    }

    void interceptRequest(QWebEngineUrlRequestInfo& request) override
    {
        const QUrl url = request.requestUrl();
        if (url.scheme() == QStringLiteral("qrc")
            || url.scheme() == QStringLiteral("data")
            || url.scheme() == QStringLiteral("blob")) {
            return;
        }

        const bool developmentRequest = developmentMode_
            && (url.scheme() == QStringLiteral("http") || url.scheme() == QStringLiteral("ws"))
            && url.host() == QStringLiteral("127.0.0.1")
            && url.port() == 5173;
        if (!developmentRequest) {
            request.block(true);
        }
    }

private:
    bool developmentMode_;
};

} // namespace

WebEngineHost::WebEngineHost(bool developmentMode, QWidget* parent)
    : QWidget(parent)
    , developmentMode_(developmentMode)
{
    stack_ = new QStackedWidget(this);
    view_ = new QWebEngineView(stack_);
    errorLabel_ = new QLabel(this);
    errorLabel_->setAlignment(Qt::AlignCenter);
    errorLabel_->setWordWrap(true);
    errorLabel_->setMargin(32);
    errorLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    errorLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color: #b91c1c; background: #fff7f7; font-size: 15px; }"));
    stack_->addWidget(view_);
    stack_->addWidget(errorLabel_);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(stack_);

    profile_ = new QWebEngineProfile(this);
    profile_->setHttpCacheType(QWebEngineProfile::MemoryHttpCache);
    profile_->setPersistentCookiesPolicy(QWebEngineProfile::NoPersistentCookies);
    profile_->setUrlRequestInterceptor(
        new ApplicationRequestInterceptor(developmentMode_, profile_));

    page_ = new ApplicationPage(profile_, developmentMode_, view_);
    view_->setPage(page_);
    page_->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, false);
    page_->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    page_->settings()->setAttribute(QWebEngineSettings::PluginsEnabled, false);
    page_->settings()->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, false);
    page_->settings()->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, false);
    page_->settings()->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, false);

    if (developmentMode_) {
        QFile qtWebChannelScript(QStringLiteral(":/qtwebchannel/qwebchannel.js"));
        if (!qtWebChannelScript.open(QIODevice::ReadOnly)) {
            const QString message = QStringLiteral(
                "The Qt WebChannel JavaScript client is unavailable in this Qt installation.");
            spdlog::error("{}", message.toStdString());
            showLoadError(message);
            return;
        }

        QWebEngineScript script;
        script.setName(QStringLiteral("donya-qt-webchannel"));
        script.setInjectionPoint(QWebEngineScript::DocumentCreation);
        script.setWorldId(QWebEngineScript::MainWorld);
        script.setRunsOnSubFrames(false);
        script.setSourceCode(QString::fromUtf8(qtWebChannelScript.readAll()));
        page_->scripts().insert(script);
    }

    auto* channel = new QWebChannel(page_);
    auto* bridge = new bridge::WebChannelBridge(developmentMode_, channel);
    channel->registerObject(QStringLiteral("donyaBridge"), bridge);
    page_->setWebChannel(channel);

    connect(view_, &QWebEngineView::loadStarted, bridge, &bridge::WebChannelBridge::resetFrontendSession);
    connect(view_, &QWebEngineView::loadStarted, this, [this] {
        stack_->setCurrentWidget(view_);
    });
    connect(view_, &QWebEngineView::loadFinished, this, [this](bool success) {
        if (success) {
            spdlog::info("Frontend loaded in Qt WebEngine");
            stack_->setCurrentWidget(view_);
        } else {
            const QString mode = developmentMode_
                ? QStringLiteral("development frontend at http://127.0.0.1:5173")
                : QStringLiteral("packaged frontend resources");
            const QString message = QStringLiteral(
                "Donya could not load the %1. Check the build output and restart the application.")
                .arg(mode);
            spdlog::error("{}", message.toStdString());
            showLoadError(message);
            if (smokeTestActive_) {
                smokeTestActive_ = false;
                emit integrationSmokeTestFinished(false, message);
            }
        }
    });
    connect(page_, &QWebEnginePage::renderProcessTerminated, this,
        [this](QWebEnginePage::RenderProcessTerminationStatus status, int exitCode) {
            Q_UNUSED(status);
            const QString message = QStringLiteral(
                "The frontend renderer stopped unexpectedly (exit code %1). Restart Donya to try again.")
                .arg(exitCode);
            spdlog::error("{}", message.toStdString());
            showLoadError(message);
        });
    connect(page_, &QWebEnginePage::permissionRequested, page_,
        [](QWebEnginePermission permission) {
            permission.deny();
        });

    if (developmentMode_) {
        const QUrl developmentUrl(QStringLiteral("http://127.0.0.1:5173/"));
        spdlog::info("Loading development frontend from {}", developmentUrl.toString().toStdString());
        view_->load(developmentUrl);
    } else {
        view_->load(QUrl(QStringLiteral("qrc:/index.html")));
    }
}

WebEngineHost::~WebEngineHost()
{
    shutdown();
    delete view_;
    view_ = nullptr;
    page_ = nullptr;
}

void WebEngineHost::shutdown()
{
    if (isShutdown_) {
        return;
    }
    isShutdown_ = true;
    if (view_) {
        view_->stop();
    }
    if (page_) {
        page_->setWebChannel(nullptr);
    }
}

void WebEngineHost::startIntegrationSmokeTest()
{
    smokeTestActive_ = true;
    smokeTestReloaded_ = false;
    smokeTestTimer_.start();
    QTimer::singleShot(250, this, &WebEngineHost::checkIntegrationSmokeTest);
    QTimer::singleShot(21'000, this, [this] {
        if (!smokeTestActive_) {
            return;
        }
        smokeTestActive_ = false;
        emit integrationSmokeTestFinished(
            false, QStringLiteral("Frontend did not complete the WebChannel smoke test in time."));
    });
}

void WebEngineHost::checkIntegrationSmokeTest()
{
    if (!smokeTestActive_ || smokeTestCheckPending_ || !page_) {
        return;
    }

    if (smokeTestTimer_.elapsed() > 20'000) {
        smokeTestActive_ = false;
        emit integrationSmokeTestFinished(
            false, QStringLiteral("Frontend did not complete the WebChannel smoke test in time."));
        return;
    }

    smokeTestCheckPending_ = true;
    page_->toPlainText([this](const QString& text) {
        smokeTestCheckPending_ = false;
        if (!smokeTestActive_) {
            return;
        }
        const bool bridgeReady = text.contains(QStringLiteral("connected"), Qt::CaseInsensitive)
            && text.contains(QStringLiteral("Native service responded at"))
            && text.contains(QStringLiteral("Native event (1): The native bridge is ready."))
            && text.contains(QStringLiteral("system.ping"))
            && text.contains(QStringLiteral("2.0.0"));
        if (bridgeReady) {
            if (!smokeTestReloaded_) {
                smokeTestReloaded_ = true;
                spdlog::info("WebChannel smoke test passed initial load; reloading frontend");
                view_->reload();
                QTimer::singleShot(250, this, &WebEngineHost::checkIntegrationSmokeTest);
                return;
            }

            smokeTestActive_ = false;
            emit integrationSmokeTestFinished(
                true, QStringLiteral("Frontend loaded, exchanged requests and events, and reconnected after reload."));
            return;
        }

        QTimer::singleShot(250, this, &WebEngineHost::checkIntegrationSmokeTest);
    });
}

void WebEngineHost::showLoadError(const QString& message)
{
    errorLabel_->setText(message);
    stack_->setCurrentWidget(errorLabel_);
}

} // namespace donya::desktop
