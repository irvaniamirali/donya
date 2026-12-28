#include "donya/services/music_library_service.h"

#include "donya/metadata/database_manager.h"
#include "library_worker.h"

#include <QMetaObject>
#include <QThread>

#include <spdlog/spdlog.h>

namespace donya::services {
namespace {

ServiceResult accepted(bool alreadyQueued = false)
{
    return {
        {
            {QStringLiteral("accepted"), true},
            {QStringLiteral("alreadyQueued"), alreadyQueued}
        },
        std::nullopt
    };
}

ServiceResult invalidArgument(const QString& message)
{
    return {
        {},
        bridge::ProtocolError{
            QStringLiteral("INVALID_ARGUMENT"),
            message
        }
    };
}

} // namespace

MusicLibraryService::MusicLibraryService(
    QString databasePath,
    QString artworkDirectory,
    QObject* parent)
    : QObject(parent)
{
    if (databasePath.isEmpty() || artworkDirectory.isEmpty()) {
        metadata::DatabaseError error;
        if (!metadata::DatabaseManager::applicationPaths(
                databasePath, artworkDirectory, error)) {
            spdlog::error(
                "Could not resolve music-library storage paths: {}",
                error.message.toStdString());
            databasePath.clear();
            artworkDirectory.clear();
        }
    }
    worker_ = new LibraryWorker(std::move(databasePath), std::move(artworkDirectory));
    worker_->moveToThread(&workerThread_);
    connect(&workerThread_, &QThread::started, worker_, &LibraryWorker::initialize);
    connect(&workerThread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(worker_, &LibraryWorker::eventPublished, this,
        [this](const QString& event, const QJsonObject& payload) {
            if (event == QStringLiteral("library.scanCompleted")) {
                const qint64 rootId = payload.value(QStringLiteral("progress"))
                    .toObject().value(QStringLiteral("rootId")).toInteger();
                pendingScans_.remove(rootId);
                pendingScanRequests_.remove(payload.value(QStringLiteral("requestId")).toString());
            } else if (event == QStringLiteral("library.scanBatchCompleted")) {
                pendingScans_.remove(0);
                pendingScanRequests_.remove(payload.value(QStringLiteral("requestId")).toString());
            } else if (event == QStringLiteral("library.error")) {
                const QString requestId = payload.value(QStringLiteral("requestId")).toString();
                const auto pending = pendingScanRequests_.find(requestId);
                if (pending != pendingScanRequests_.end()) {
                    pendingScans_.remove(pending.value());
                    pendingScanRequests_.erase(pending);
                }
            }
            emit eventPublished(event, payload);
        });
    connect(worker_, &LibraryWorker::initialized, this,
        [this](bool ready, const QString& code, const QString& message) {
            if (!ready) {
                spdlog::error(
                    "Music library initialization failed code={} message={}",
                    code.toStdString(),
                    message.toStdString());
            }
            emit eventPublished(QStringLiteral("library.databaseStatus"), {
                {QStringLiteral("ready"), ready},
                {QStringLiteral("code"), code},
                {QStringLiteral("message"), message}
            });
        });
}

MusicLibraryService::~MusicLibraryService()
{
    if (!started_) {
        delete worker_;
        worker_ = nullptr;
        return;
    }
    if (worker_) {
        worker_->requestCancel(0);
        QMetaObject::invokeMethod(
            worker_, "shutdown", Qt::BlockingQueuedConnection);
    }
    workerThread_.quit();
    workerThread_.wait();
    worker_ = nullptr;
}

void MusicLibraryService::start()
{
    if (started_) {
        return;
    }
    started_ = true;
    workerThread_.setObjectName(QStringLiteral("donya-library-worker"));
    workerThread_.start();
}

ServiceResult MusicLibraryService::listRoots(const QString& requestId)
{
    if (!worker_) {
        return invalidArgument(QStringLiteral("The music library is unavailable."));
    }
    QMetaObject::invokeMethod(
        worker_, "listRoots", Qt::QueuedConnection, Q_ARG(QString, requestId));
    return accepted();
}

ServiceResult MusicLibraryService::addRoot(
    const QString& requestId,
    const QString& selectedPath)
{
    if (selectedPath.trimmed().isEmpty()) {
        return invalidArgument(QStringLiteral("A selected directory is required."));
    }
    if (!worker_) {
        return invalidArgument(QStringLiteral("The music library is unavailable."));
    }
    QMetaObject::invokeMethod(
        worker_,
        "addRoot",
        Qt::QueuedConnection,
        Q_ARG(QString, requestId),
        Q_ARG(QString, selectedPath));
    return accepted();
}

ServiceResult MusicLibraryService::removeRoot(
    const QString& requestId,
    qint64 rootId)
{
    if (rootId <= 0) {
        return invalidArgument(QStringLiteral("A valid library directory id is required."));
    }
    if (!worker_) {
        return invalidArgument(QStringLiteral("The music library is unavailable."));
    }
    worker_->requestCancel(rootId);
    QMetaObject::invokeMethod(
        worker_,
        "removeRoot",
        Qt::QueuedConnection,
        Q_ARG(QString, requestId),
        Q_ARG(qint64, rootId));
    return accepted();
}

ServiceResult MusicLibraryService::search(
    const QString& requestId,
    const QString& text,
    qint64 offset,
    int limit,
    library::SortField sortField,
    library::SortOrder sortOrder)
{
    if (text.size() > 512 || offset < 0 || limit < 1 || limit > 100) {
        return invalidArgument(QStringLiteral(
            "Search text must be at most 512 characters; offset and page size are invalid."));
    }
    if (!worker_) {
        return invalidArgument(QStringLiteral("The music library is unavailable."));
    }
    QMetaObject::invokeMethod(
        worker_,
        "search",
        Qt::QueuedConnection,
        Q_ARG(QString, requestId),
        Q_ARG(QString, text),
        Q_ARG(qint64, offset),
        Q_ARG(int, limit),
        Q_ARG(QString, library::sortFieldName(sortField)),
        Q_ARG(QString, sortOrder == library::SortOrder::Ascending
                ? QStringLiteral("asc")
                : QStringLiteral("desc")));
    return accepted();
}

ServiceResult MusicLibraryService::statistics(const QString& requestId)
{
    if (!worker_) {
        return invalidArgument(QStringLiteral("The music library is unavailable."));
    }
    QMetaObject::invokeMethod(
        worker_, "statistics", Qt::QueuedConnection, Q_ARG(QString, requestId));
    return accepted();
}

ServiceResult MusicLibraryService::scan(const QString& requestId, qint64 rootId)
{
    if (rootId < 0) {
        return invalidArgument(QStringLiteral("The library directory id is invalid."));
    }
    if (!worker_) {
        return invalidArgument(QStringLiteral("The music library is unavailable."));
    }
    if (pendingScans_.contains(0) || pendingScans_.contains(rootId)) {
        return accepted(true);
    }
    if (rootId == 0 && !pendingScans_.isEmpty()) {
        return accepted(true);
    }
    pendingScans_.insert(rootId);
    pendingScanRequests_.insert(requestId, rootId);
    QMetaObject::invokeMethod(
        worker_,
        "scan",
        Qt::QueuedConnection,
        Q_ARG(QString, requestId),
        Q_ARG(qint64, rootId));
    return accepted();
}

ServiceResult MusicLibraryService::cancelScan(const QString& requestId, qint64 rootId)
{
    if (rootId < 0) {
        return invalidArgument(QStringLiteral("The library directory id is invalid."));
    }
    if (!worker_) {
        return invalidArgument(QStringLiteral("The music library is unavailable."));
    }
    worker_->requestCancel(rootId);
    emit eventPublished(QStringLiteral("library.scanCancellationRequested"), {
        {QStringLiteral("requestId"), requestId},
        {QStringLiteral("rootId"), rootId}
    });
    return accepted();
}

} // namespace donya::services
