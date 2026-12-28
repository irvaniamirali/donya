#include "donya/library/library_repository.h"
#include "donya/metadata/database_manager.h"
#include "donya/metadata/track_repository.h"
#include "donya/services/music_library_service.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimer>

#include <catch2/catch_test_macros.hpp>

#include <functional>

using namespace donya;

namespace {

bool createTrackFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write("audio") == 5;
}

metadata::TrackMetadata sampleMetadata(const QString& path)
{
    metadata::TrackMetadata track;
    track.filePath = QFileInfo(path).canonicalFilePath();
    track.fileSize = QFileInfo(path).size();
    track.fileModifiedMs = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    track.status = metadata::MetadataStatus::Complete;
    track.title = QStringLiteral("Copper Moon");
    track.artists = {QStringLiteral("The Testers")};
    track.albumTitle = QStringLiteral("Night Songs");
    track.genres = {QStringLiteral("Ambient")};
    track.durationMs = 185000;
    return track;
}

QString fixture(const QString& name)
{
    return QDir(QStringLiteral(DONYA_METADATA_FIXTURE_DIR)).filePath(name);
}

QJsonObject waitForEvent(
    services::MusicLibraryService& service,
    const std::function<bool(const QString&, const QJsonObject&)>& predicate,
    const std::function<void()>& trigger)
{
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    bool matched = false;
    QJsonObject result;
    QObject::connect(&service, &services::MusicLibraryService::eventPublished,
        &loop, [&](const QString& event, const QJsonObject& payload) {
            if (predicate(event, payload)) {
                matched = true;
                result = payload;
                loop.quit();
            }
        });
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start(10000);
    trigger();
    if (!matched) {
        loop.exec();
    }
    return matched ? result : QJsonObject{};
}

bool hasEvent(
    const QString& expectedEvent,
    const QString& requestId,
    const QString& event,
    const QJsonObject& payload)
{
    return event == expectedEvent
        && payload.value(QStringLiteral("requestId")).toString() == requestId;
}

} // namespace

TEST_CASE("root ownership preserves overlapping tracks and removes only final owners")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString parent = QDir(directory.path()).filePath(QStringLiteral("Music"));
    const QString child = QDir(parent).filePath(QStringLiteral("Live"));
    REQUIRE(QDir().mkpath(child));
    const QString path = QDir(child).filePath(QStringLiteral("shared.flac"));
    REQUIRE(createTrackFile(path));

    metadata::DatabaseManager database(
        QDir(directory.path()).filePath(QStringLiteral("library.sqlite3")));
    metadata::DatabaseError error;
    REQUIRE(database.initialize(error));
    library::LibraryRepository libraryRepository(database);
    REQUIRE(libraryRepository.initialize(error));
    metadata::TrackRepository tracks(database);

    qint64 parentId = 0;
    qint64 childId = 0;
    bool created = false;
    REQUIRE(libraryRepository.addRoot(parent, QStringLiteral("Music"), parentId, created, error));
    CHECK(created);
    REQUIRE(libraryRepository.addRoot(child, QStringLiteral("Live"), childId, created, error));
    REQUIRE(created);

    qint64 trackId = 0;
    REQUIRE(tracks.upsert(sampleMetadata(path), {}, trackId, error));
    qint64 parentGeneration = 0;
    qint64 childGeneration = 0;
    REQUIRE(libraryRepository.beginScan(parentId, parentGeneration, error));
    REQUIRE(libraryRepository.beginScan(childId, childGeneration, error));
    REQUIRE(libraryRepository.markObserved(
        parentId, parentGeneration, trackId, error));
    REQUIRE(libraryRepository.markObserved(
        childId, childGeneration, trackId, error));
    qint64 removed = 0;
    REQUIRE(libraryRepository.finishScan(
        parentId, parentGeneration, false, removed, error));

    QList<qint64> removedTracks;
    REQUIRE(libraryRepository.removeRoot(parentId, removedTracks, error));
    CHECK(removedTracks.isEmpty());
    metadata::TrackRecord record;
    bool found = false;
    REQUIRE(tracks.findById(trackId, record, found, error));
    CHECK(found);

    REQUIRE(libraryRepository.removeRoot(childId, removedTracks, error));
    REQUIRE(removedTracks.size() == 1);
    CHECK(removedTracks.constFirst() == trackId);
    REQUIRE(tracks.findById(trackId, record, found, error));
    CHECK_FALSE(found);
    CHECK(QFileInfo::exists(path));
}

TEST_CASE("only successful scans reconcile missing tracks")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString root = QDir(directory.path()).filePath(QStringLiteral("Music"));
    REQUIRE(QDir().mkpath(root));
    const QString path = QDir(root).filePath(QStringLiteral("track.flac"));
    REQUIRE(createTrackFile(path));

    metadata::DatabaseManager database(
        QDir(directory.path()).filePath(QStringLiteral("library.sqlite3")));
    metadata::DatabaseError error;
    REQUIRE(database.initialize(error));
    library::LibraryRepository libraryRepository(database);
    REQUIRE(libraryRepository.initialize(error));
    metadata::TrackRepository tracks(database);

    qint64 rootId = 0;
    bool created = false;
    REQUIRE(libraryRepository.addRoot(root, QStringLiteral("Music"), rootId, created, error));
    qint64 trackId = 0;
    REQUIRE(tracks.upsert(sampleMetadata(path), {}, trackId, error));

    qint64 generation = 0;
    REQUIRE(libraryRepository.beginScan(rootId, generation, error));
    REQUIRE(libraryRepository.markObserved(rootId, generation, trackId, error));
    qint64 removed = 0;
    REQUIRE(libraryRepository.finishScan(rootId, generation, false, removed, error));

    REQUIRE(libraryRepository.beginScan(rootId, generation, error));
    REQUIRE(libraryRepository.failScan(
        rootId,
        library::ScanState::Failed,
        QStringLiteral("Injected inaccessible directory."),
        error));
    metadata::TrackRecord record;
    bool found = false;
    REQUIRE(tracks.findById(trackId, record, found, error));
    CHECK(found);

    REQUIRE(libraryRepository.beginScan(rootId, generation, error));
    REQUIRE(libraryRepository.finishScan(rootId, generation, false, removed, error));
    CHECK(removed == 1);
    REQUIRE(tracks.findById(trackId, record, found, error));
    CHECK_FALSE(found);
}

TEST_CASE("search index follows metadata replacement and supports pagination")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString root = QDir(directory.path()).filePath(QStringLiteral("Music"));
    REQUIRE(QDir().mkpath(root));
    const QString path = QDir(root).filePath(QStringLiteral("search.flac"));
    REQUIRE(createTrackFile(path));

    metadata::DatabaseManager database(
        QDir(directory.path()).filePath(QStringLiteral("library.sqlite3")));
    metadata::DatabaseError error;
    REQUIRE(database.initialize(error));
    library::LibraryRepository libraryRepository(database);
    REQUIRE(libraryRepository.initialize(error));
    metadata::TrackRepository tracks(database);
    qint64 trackId = 0;
    REQUIRE(tracks.upsert(sampleMetadata(path), {}, trackId, error));

    library::SearchPage page;
    REQUIRE(libraryRepository.listTracks(
        QStringLiteral("copper"), 0, 10, library::SortField::Title,
        library::SortOrder::Ascending, page, error));
    REQUIRE(page.totalCount == 1);
    REQUIRE(page.tracks.size() == 1);
    CHECK(page.tracks.constFirst().artists == QStringList{QStringLiteral("The Testers")});

    metadata::TrackMetadata changed = sampleMetadata(path);
    changed.title = QStringLiteral("Silver Sun");
    changed.artists.clear();
    changed.albumTitle.reset();
    changed.genres.clear();
    qint64 updatedId = 0;
    REQUIRE(tracks.upsert(
        changed, {}, updatedId, error, metadata::MetadataMergePolicy::ReplaceMissing));
    CHECK(updatedId == trackId);

    REQUIRE(libraryRepository.listTracks(
        QStringLiteral("copper"), 0, 10, library::SortField::Title,
        library::SortOrder::Ascending, page, error));
    CHECK(page.totalCount == 0);
    REQUIRE(libraryRepository.listTracks(
        QStringLiteral("silver"), 0, 1, library::SortField::Title,
        library::SortOrder::Ascending, page, error));
    REQUIRE(page.totalCount == 1);
    REQUIRE(page.tracks.size() == 1);
    CHECK(page.tracks.constFirst().title == QStringLiteral("Silver Sun"));
    CHECK(page.tracks.constFirst().artists.isEmpty());
}

TEST_CASE("background scans import supported files and reconcile removals")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString musicDirectory = QDir(directory.path()).filePath(QStringLiteral("Music"));
    REQUIRE(QDir().mkpath(musicDirectory));
    const QString audioPath = QDir(musicDirectory).filePath(QStringLiteral("metadata.flac"));
    REQUIRE(QFile::copy(fixture(QStringLiteral("metadata-flac.flac")), audioPath));

    services::MusicLibraryService service(
        QDir(directory.path()).filePath(QStringLiteral("library.sqlite3")),
        QDir(directory.path()).filePath(QStringLiteral("Artwork")));
    auto event = waitForEvent(
        service,
        [](const QString& name, const QJsonObject& payload) {
            return name == QStringLiteral("library.databaseStatus")
                && payload.value(QStringLiteral("ready")).toBool();
        },
        [&service] { service.start(); });
    REQUIRE_FALSE(event.isEmpty());

    event = waitForEvent(
        service,
        [](const QString& name, const QJsonObject& payload) {
            return hasEvent(QStringLiteral("library.rootAdded"), QStringLiteral("add-1"), name, payload);
        },
        [&service, &musicDirectory] {
            const auto result = service.addRoot(QStringLiteral("add-1"), musicDirectory);
            REQUIRE_FALSE(result.error.has_value());
        });
    REQUIRE_FALSE(event.isEmpty());
    const qint64 rootId = event.value(QStringLiteral("rootId")).toInteger();
    REQUIRE(rootId > 0);

    event = waitForEvent(
        service,
        [](const QString& name, const QJsonObject& payload) {
            return hasEvent(QStringLiteral("library.scanCompleted"), QString{}, name, payload)
                && payload.value(QStringLiteral("reconciled")).toBool();
        },
        [] {});
    REQUIRE_FALSE(event.isEmpty());
    CHECK(event.value(QStringLiteral("progress")).toObject()
        .value(QStringLiteral("addedTracks")).toInteger() == 1);

    event = waitForEvent(
        service,
        [](const QString& name, const QJsonObject& payload) {
            return hasEvent(QStringLiteral("library.searchResults"),
                QStringLiteral("search-1"), name, payload);
        },
        [&service] {
            const auto result = service.search(
                QStringLiteral("search-1"),
                QStringLiteral("موسیقی"),
                0,
                10,
                library::SortField::Title,
                library::SortOrder::Ascending);
            REQUIRE_FALSE(result.error.has_value());
        });
    REQUIRE_FALSE(event.isEmpty());
    CHECK(event.value(QStringLiteral("totalCount")).toInteger() == 1);

    REQUIRE(QFile::remove(audioPath));
    event = waitForEvent(
        service,
        [](const QString& name, const QJsonObject& payload) {
            return hasEvent(QStringLiteral("library.scanCompleted"),
                QStringLiteral("scan-2"), name, payload);
        },
        [&service, rootId] {
            const auto result = service.scan(QStringLiteral("scan-2"), rootId);
            REQUIRE_FALSE(result.error.has_value());
        });
    REQUIRE_FALSE(event.isEmpty());
    CHECK(event.value(QStringLiteral("reconciled")).toBool());
    event = waitForEvent(
        service,
        [](const QString& name, const QJsonObject& payload) {
            return hasEvent(QStringLiteral("library.searchResults"),
                QStringLiteral("search-2"), name, payload);
        },
        [&service] {
            const auto result = service.search(
                QStringLiteral("search-2"),
                QString{},
                0,
                10,
                library::SortField::Title,
                library::SortOrder::Ascending);
            REQUIRE_FALSE(result.error.has_value());
        });
    REQUIRE_FALSE(event.isEmpty());
    CHECK(event.value(QStringLiteral("totalCount")).toInteger() == 0);
}

