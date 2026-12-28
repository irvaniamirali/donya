#pragma once

#include "donya/library/library_types.h"
#include "donya/services/service_result.h"

#include <QPointer>
#include <QHash>
#include <QSet>
#include <QThread>

namespace donya::services {

class LibraryWorker;

class MusicLibraryService final : public QObject {
    Q_OBJECT

public:
    explicit MusicLibraryService(
        QString databasePath = {},
        QString artworkDirectory = {},
        QObject* parent = nullptr);
    ~MusicLibraryService() override;

    void start();
    [[nodiscard]] ServiceResult listRoots(const QString& requestId);
    [[nodiscard]] ServiceResult addRoot(
        const QString& requestId,
        const QString& selectedPath);
    [[nodiscard]] ServiceResult removeRoot(const QString& requestId, qint64 rootId);
    [[nodiscard]] ServiceResult search(
        const QString& requestId,
        const QString& text,
        qint64 offset,
        int limit,
        library::SortField sortField,
        library::SortOrder sortOrder);
    [[nodiscard]] ServiceResult statistics(const QString& requestId);
    [[nodiscard]] ServiceResult scan(const QString& requestId, qint64 rootId = 0);
    [[nodiscard]] ServiceResult cancelScan(const QString& requestId, qint64 rootId = 0);

signals:
    void eventPublished(const QString& event, QJsonObject payload);

private:
    QThread workerThread_;
    QPointer<LibraryWorker> worker_;
    QSet<qint64> pendingScans_;
    QHash<QString, qint64> pendingScanRequests_;
    bool started_ = false;
};

} // namespace donya::services
