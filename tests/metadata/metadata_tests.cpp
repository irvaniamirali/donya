#include "donya/metadata/artwork_store.h"
#include "donya/metadata/database_manager.h"
#include "donya/metadata/metadata_extractor.h"
#include "donya/metadata/track_repository.h"
#include "donya/services/metadata_service.h"

#include <QBuffer>
#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QEventLoop>
#include <QImage>
#include <QJsonObject>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimer>

#include <catch2/catch_test_macros.hpp>

using namespace donya::metadata;

namespace {

QByteArray pngImage()
{
    QImage image(32, 24, QImage::Format_RGB32);
    image.fill(QColor(48, 96, 144));
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
        return {};
    }
    return bytes;
}

bool execute(QSqlDatabase& database, const QString& sql)
{
    QSqlQuery query(database);
    return query.exec(sql);
}

qint64 scalar(QSqlDatabase& database, const QString& sql)
{
    QSqlQuery query(database);
    if (!query.exec(sql) || !query.next()) {
        return -1;
    }
    return query.value(0).toLongLong();
}

bool createTrackFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write("audio") == 5;
}

TrackMetadata sampleMetadata(const QString& path)
{
    TrackMetadata metadata;
    const QFileInfo fileInfo(path);
    metadata.filePath = fileInfo.canonicalFilePath();
    metadata.fileSize = fileInfo.size();
    metadata.fileModifiedMs = fileInfo.lastModified().toMSecsSinceEpoch();
    metadata.status = MetadataStatus::Complete;
    metadata.title = QStringLiteral("آزمون موسیقی");
    metadata.artists = {
        QStringLiteral("Artist A"),
        QStringLiteral("Artist B")
    };
    metadata.albumTitle = QStringLiteral("Synthetic Album");
    metadata.albumArtists = {QStringLiteral("Album Artist")};
    metadata.genres = {QStringLiteral("Ambient"), QStringLiteral("Electronic")};
    metadata.releaseDate = QStringLiteral("2024-09-10");
    metadata.trackNumber = 3;
    metadata.trackTotal = 12;
    metadata.discNumber = 2;
    metadata.discTotal = 2;
    metadata.durationMs = 401;
    metadata.sampleRate = 44100;
    metadata.channels = 2;
    metadata.extractedAt = QDateTime::currentDateTimeUtc();
    return metadata;
}

QString fixture(const QString& name)
{
    return QDir(QStringLiteral(DONYA_METADATA_FIXTURE_DIR)).filePath(name);
}

} // namespace

TEST_CASE("QSQLITE initializes an idempotent database and verifies runtime features")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    DatabaseManager database(QDir(directory.path()).filePath(QStringLiteral("library.sqlite3")));
    DatabaseError error;

    REQUIRE(database.initialize(error));
    CHECK(database.isInitialized());
    CHECK(database.info().schemaVersion == 1);
    CHECK(database.info().sqliteVersion.size() > 0);
    CHECK(QFileInfo(database.info().databasePath).isAbsolute());
    CHECK(database.info().foreignKeysEnabled);
    CHECK(database.info().writeAheadLoggingEnabled);
    CHECK(scalar(database.connection(), QStringLiteral("PRAGMA busy_timeout")) == 5000);
    CHECK(scalar(database.connection(), QStringLiteral("PRAGMA synchronous")) == 2);

    const QString firstConnection = database.connection().connectionName();
    REQUIRE(database.initialize(error));
    CHECK(database.connection().connectionName() == firstConnection);
    CHECK(scalar(database.connection(), QStringLiteral(
        "SELECT count(*) FROM schema_migrations")) == 1);

    CHECK_FALSE(execute(database.connection(), QStringLiteral(
        "INSERT INTO track_artists(track_id, artist_id, position) VALUES(99, 99, 0)"))
    );

    DatabaseManager relativePath(QStringLiteral("library.sqlite3"));
    CHECK_FALSE(relativePath.initialize(error));
    CHECK(error.code == DatabaseErrorCode::DirectoryUnavailable);

    DatabaseManager uninitialized(QDir(directory.path()).filePath(
        QStringLiteral("uninitialized.sqlite3")));
    TrackRepository unavailableTracks(uninitialized);
    QList<TrackRecord> tracks;
    CHECK_FALSE(unavailableTracks.list(0, 10, tracks, error));
    CHECK(error.code == DatabaseErrorCode::NotInitialized);
}

TEST_CASE("migration failures roll back schema and migration history")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    DatabaseManager database(QDir(directory.path()).filePath(QStringLiteral("library.sqlite3")));
    DatabaseError error;
    REQUIRE(database.initialize(error));

    auto migrations = MigrationRunner::builtInMigrations();
    migrations.append({
        2,
        QStringLiteral("injected_failure"),
        {
            QStringLiteral("CREATE TABLE migration_probe(id INTEGER PRIMARY KEY)"),
            QStringLiteral("THIS IS NOT VALID SQL")
        }
    });
    MigrationRunner runner(database.connection());
    CHECK_FALSE(runner.apply(migrations, error));
    CHECK(error.code == DatabaseErrorCode::MigrationFailed);
    CHECK(error.migrationVersion == 2);
    CHECK(scalar(database.connection(), QStringLiteral("PRAGMA user_version")) == 1);
    CHECK(scalar(database.connection(), QStringLiteral(
        "SELECT count(*) FROM schema_migrations")) == 1);
    CHECK(scalar(database.connection(), QStringLiteral(
        "SELECT count(*) FROM sqlite_master WHERE type='table' "
        "AND name='migration_probe'")) == 0);

    migrations[1].statements = {
        QStringLiteral("CREATE TABLE migration_probe(id INTEGER PRIMARY KEY)")
    };
    REQUIRE(runner.apply(migrations, error));
    CHECK(scalar(database.connection(), QStringLiteral("PRAGMA user_version")) == 2);
    CHECK(scalar(database.connection(), QStringLiteral(
        "SELECT count(*) FROM schema_migrations")) == 2);
    REQUIRE(runner.apply(migrations, error));
    CHECK(scalar(database.connection(), QStringLiteral(
        "SELECT count(*) FROM sqlite_master WHERE type='table' "
        "AND name='migration_probe'")) == 1);
}

TEST_CASE("migration runner rejects databases newer than the application")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("library.sqlite3"));
    {
        DatabaseManager database(path);
        DatabaseError error;
        REQUIRE(database.initialize(error));
        database.close();
    }
    {
        const QString connectionName = QStringLiteral("future-schema-test");
        QSqlDatabase connection = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        connection.setDatabaseName(path);
        REQUIRE(connection.open());
        REQUIRE(execute(connection, QStringLiteral("PRAGMA user_version = 9")));
        connection.close();
        connection = QSqlDatabase();
        QSqlDatabase::removeDatabase(connectionName);
    }

    DatabaseManager database(path);
    DatabaseError error;
    CHECK_FALSE(database.initialize(error));
    CHECK(error.code == DatabaseErrorCode::UnsupportedSchema);
}

TEST_CASE("repository upserts preserve ordered relationships and roll back atomically")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString audioPath = QDir(directory.path()).filePath(QStringLiteral("sample.audio"));
    REQUIRE(createTrackFile(audioPath));
    DatabaseManager database(QDir(directory.path()).filePath(QStringLiteral("library.sqlite3")));
    DatabaseError error;
    REQUIRE(database.initialize(error));

    ArtworkStore store(QDir(directory.path()).filePath(QStringLiteral("artwork")));
    ArtworkPicture picture{pngImage(), QStringLiteral("image/png"),
        QStringLiteral("front cover"), 3};
    StoredArtwork artwork;
    ArtworkError artworkError;
    REQUIRE(store.store(picture, artwork, artworkError));
    picture.description = QStringLiteral("back cover");
    picture.pictureType = 4;
    StoredArtwork backCover;
    REQUIRE(store.store(picture, backCover, artworkError));
    picture.description = QStringLiteral("front cover");
    picture.pictureType = 3;

    TrackRepository tracks(database);
    TrackMetadata metadata = sampleMetadata(audioPath);
    qint64 trackId = 0;
    REQUIRE(tracks.upsert(metadata, {backCover, artwork}, trackId, error));
    qint64 repeatedId = 0;
    REQUIRE(tracks.upsert(metadata, {backCover, artwork}, repeatedId, error));
    CHECK(repeatedId == trackId);
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM tracks")) == 1);
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM artists")) == 3);
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM albums")) == 1);
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM track_artists")) == 2);
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM track_genres")) == 2);
    CHECK(scalar(database.connection(), QStringLiteral(
        "SELECT picture_type FROM track_artworks WHERE is_primary=1")) == 3);
    CHECK(scalar(database.connection(), QStringLiteral(
        "SELECT count(*) FROM track_artworks WHERE is_primary=1")) == 1);

    TrackRecord track;
    bool found = false;
    REQUIRE(tracks.findByPath(
        QDir(directory.path()).filePath(QStringLiteral("./sample.audio")),
        track,
        found,
        error));
    REQUIRE(found);
    CHECK(track.metadata.title == metadata.title);
    CHECK(track.metadata.artists == metadata.artists);
    CHECK(track.metadata.genres == metadata.genres);
    CHECK(track.metadata.durationMs == 401);
    REQUIRE(track.artwork.size() == 2);
    CHECK(track.artwork.constFirst().pictureType == 3);
    CHECK(track.artwork.constFirst().isPrimary);

    AlbumRecord album;
    bool albumFound = false;
    const qint64 albumId = scalar(database.connection(), QStringLiteral(
        "SELECT album_id FROM tracks WHERE id=%1").arg(trackId));
    AlbumRepository albums(database);
    REQUIRE(albums.findById(albumId, album, albumFound, error));
    REQUIRE(albumFound);
    CHECK(album.artists == metadata.albumArtists);
    REQUIRE(album.artwork.size() == 2);
    CHECK(album.artwork.constFirst().isPrimary);
    CHECK(albums.findById(-1, album, albumFound, error));
    CHECK_FALSE(albumFound);

    ArtworkRepository artworks(database);
    StoredArtwork storedArtwork;
    bool artworkFound = false;
    REQUIRE(artworks.findByHash(artwork.sha256, storedArtwork, artworkFound, error));
    CHECK(artworkFound);
    CHECK(storedArtwork.relativePath == artwork.relativePath);

    TrackMetadata incomplete = metadata;
    incomplete.title.reset();
    incomplete.artists.clear();
    incomplete.albumTitle.reset();
    incomplete.albumArtists.clear();
    incomplete.genres.clear();
    incomplete.status = MetadataStatus::NoEmbeddedMetadata;
    qint64 incompleteId = 0;
    REQUIRE(tracks.upsert(incomplete, {}, incompleteId, error));
    REQUIRE(tracks.findById(trackId, track, found, error));
    REQUIRE(found);
    CHECK(track.metadata.title == metadata.title);
    CHECK(track.metadata.artists == metadata.artists);
    CHECK(track.metadata.albumTitle == metadata.albumTitle);
    CHECK(track.metadata.genres == metadata.genres);

    const QString failedPath = QDir(directory.path()).filePath(QStringLiteral("failed.audio"));
    REQUIRE(createTrackFile(failedPath));
    REQUIRE(execute(database.connection(), QStringLiteral(
        "CREATE TRIGGER reject_artist BEFORE INSERT ON track_artists "
        "BEGIN SELECT RAISE(FAIL, 'injected repository failure'); END")));
    const qint64 trackCountBefore = scalar(
        database.connection(), QStringLiteral("SELECT count(*) FROM tracks"));
    const qint64 artistCountBefore = scalar(
        database.connection(), QStringLiteral("SELECT count(*) FROM artists"));
    qint64 failedId = 0;
    CHECK_FALSE(tracks.upsert(sampleMetadata(failedPath), {}, failedId, error));
    CHECK(error.code == DatabaseErrorCode::SqlFailed);
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM tracks"))
        == trackCountBefore);
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM artists"))
        == artistCountBefore);

    REQUIRE(tracks.removeById(trackId, error));
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM tracks")) == 0);
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM artists")) == 3);
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM artworks")) == 1);
}

TEST_CASE("artwork storage validates, deduplicates, resolves, and reports consistency")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    ArtworkStore store(QDir(directory.path()).filePath(QStringLiteral("artwork")));
    ArtworkPicture picture{pngImage(), QStringLiteral("image/png"),
        QStringLiteral("cover"), 3};
    ArtworkError error;
    StoredArtwork first;
    REQUIRE(store.store(picture, first, error));
    CHECK(first.sha256 == QString::fromLatin1(
        QCryptographicHash::hash(picture.data, QCryptographicHash::Sha256).toHex()));
    CHECK(first.width == 32);
    CHECK(first.height == 24);

    StoredArtwork second;
    REQUIRE(store.store(picture, second, error));
    CHECK(second.relativePath == first.relativePath);

    QString resolved;
    REQUIRE(store.resolvePath(first.relativePath, resolved, error));
    CHECK(QFileInfo::exists(resolved));
    CHECK_FALSE(store.resolvePath(QStringLiteral("../outside.png"), resolved, error));
    CHECK(error.code == ArtworkErrorCode::UnsafeReference);

    CHECK(store.orphanedAssets({}, error) == QStringList{first.relativePath});
    CHECK(store.orphanedAssets({first.relativePath}, error).isEmpty());
    const QString missingAsset = QString(64, QLatin1Char('a')) + QStringLiteral(".png");
    CHECK(store.missingAssets({missingAsset}, error) == QStringList{missingAsset});

    REQUIRE(store.resolvePath(first.relativePath, resolved, error));
    QFile corrupted(resolved);
    REQUIRE(corrupted.open(QIODevice::WriteOnly | QIODevice::Truncate));
    REQUIRE(corrupted.write("not a PNG") == 9);
    corrupted.close();
    CHECK_FALSE(store.resolvePath(first.relativePath, resolved, error));
    CHECK(error.code == ArtworkErrorCode::InvalidImage);

    QStringList removed;
    CHECK_FALSE(store.cleanStaleTemporaryFiles(-1, removed, error));
    CHECK(error.code == ArtworkErrorCode::InvalidArgument);
    const QString temporaryPath = QDir(store.rootDirectory()).filePath(
        QStringLiteral(".%1.png.deadbeef").arg(first.sha256));
    QFile temporary(temporaryPath);
    REQUIRE(temporary.open(QIODevice::WriteOnly));
    REQUIRE(temporary.write("temporary") == 9);
    temporary.close();
    REQUIRE(store.cleanStaleTemporaryFiles(
        QDateTime::currentMSecsSinceEpoch() + 1000, removed, error));
    CHECK(removed == QStringList{temporaryPath});

    picture.mimeType = QStringLiteral("image/jpeg");
    StoredArtwork invalid;
    CHECK_FALSE(store.store(picture, invalid, error));
    CHECK(error.code == ArtworkErrorCode::MimeTypeMismatch);
    picture.mimeType = QStringLiteral("image/png");
    picture.data = QByteArray(20 * 1024 * 1024 + 1, 'x');
    CHECK_FALSE(store.store(picture, invalid, error));
    CHECK(error.code == ArtworkErrorCode::ImageTooLarge);
}

TEST_CASE("TagLib extracts supported containers by content without modifying files")
{
    const QList<QString> files{
        QStringLiteral("metadata-flac.flac"),
        QStringLiteral("metadata-mp3.mp3"),
        QStringLiteral("metadata-wav.wav"),
        QStringLiteral("metadata-aac.m4a"),
        QStringLiteral("metadata-alac.m4a"),
        QStringLiteral("metadata-vorbis.ogg")
    };
    MetadataExtractor extractor;

    for (const QString& name : files) {
        const QString path = fixture(name);
        QFile input(path);
        REQUIRE(input.open(QIODevice::ReadOnly));
        const QByteArray before = QCryptographicHash::hash(
            input.readAll(), QCryptographicHash::Sha256);
        input.close();
        const qint64 size = QFileInfo(path).size();

        TrackMetadata metadata;
        MetadataError error;
        INFO(name.toStdString());
        REQUIRE(extractor.extract(path, metadata, error));
        CHECK(metadata.title == QStringLiteral("آزمون موسیقی"));
        CHECK(metadata.artists.contains(QStringLiteral("Primary Artist")));
        CHECK(metadata.albumTitle == QStringLiteral("Synthetic Metadata Album"));
        if (name != QStringLiteral("metadata-wav.wav")) {
            CHECK(metadata.albumArtists.contains(QStringLiteral("Album Artist")));
        }
        CHECK(metadata.genres.contains(QStringLiteral("Synthetic Genre")));
        CHECK(metadata.trackNumber == 3);
        CHECK(metadata.trackTotal == 12);
        if (name != QStringLiteral("metadata-wav.wav")) {
            CHECK(metadata.discNumber == 2);
            CHECK(metadata.discTotal == 2);
        }
        CHECK(metadata.durationMs.has_value());
        CHECK(metadata.sampleRate == 44100);
        CHECK(metadata.channels == 2);

        REQUIRE(input.open(QIODevice::ReadOnly));
        CHECK(QCryptographicHash::hash(input.readAll(), QCryptographicHash::Sha256) == before);
        CHECK(QFileInfo(path).size() == size);
    }
}

TEST_CASE("TagLib accepts a renamed supported container and rejects unknown or corrupt media")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString copiedPath = QDir(directory.path()).filePath(QStringLiteral("renamed.bin"));
    REQUIRE(QFile::copy(fixture(QStringLiteral("metadata-flac.flac")), copiedPath));

    MetadataExtractor extractor;
    TrackMetadata metadata;
    MetadataError error;
    REQUIRE(extractor.extract(copiedPath, metadata, error));
    CHECK(metadata.title == QStringLiteral("آزمون موسیقی"));

    const QString unicodePath =
        QDir(directory.path()).filePath(QStringLiteral("موسیقی.flac"));
    REQUIRE(QFile::copy(fixture(QStringLiteral("metadata-flac.flac")), unicodePath));
    REQUIRE(extractor.extract(unicodePath, metadata, error));
    CHECK(metadata.filePath.endsWith(QStringLiteral("موسیقی.flac")));

    const QString unknownPath = QDir(directory.path()).filePath(QStringLiteral("unknown.data"));
    QFile unknown(unknownPath);
    REQUIRE(unknown.open(QIODevice::WriteOnly));
    REQUIRE(unknown.write("not an audio format") > 0);
    unknown.close();
    CHECK_FALSE(extractor.extract(unknownPath, metadata, error));
    CHECK(error.code == MetadataErrorCode::UnsupportedFormat);

    const QString rawAacPath = QDir(directory.path()).filePath(QStringLiteral("raw.aac"));
    QFile rawAac(rawAacPath);
    REQUIRE(rawAac.open(QIODevice::WriteOnly));
    const QByteArray adtsHeader = QByteArray::fromHex("fff1508000fffc");
    REQUIRE(rawAac.write(adtsHeader) == adtsHeader.size());
    rawAac.close();
    CHECK_FALSE(extractor.extract(rawAacPath, metadata, error));
    CHECK(error.code == MetadataErrorCode::UnsupportedFormat);

    const QString corruptPath = QDir(directory.path()).filePath(QStringLiteral("broken.flac"));
    QFile corrupt(corruptPath);
    REQUIRE(corrupt.open(QIODevice::WriteOnly));
    REQUIRE(corrupt.write("fLaC") == 4);
    corrupt.close();
    CHECK_FALSE(extractor.extract(corruptPath, metadata, error));
    CHECK(error.code == MetadataErrorCode::InvalidMedia);

    REQUIRE(extractor.extract(
        QDir(QStringLiteral(DONYA_METADATA_FIXTURE_DIR))
            .filePath(QStringLiteral("../../audio/fixtures/sample.wav")),
        metadata,
        error));
    CHECK(metadata.status == MetadataStatus::NoEmbeddedMetadata);
    CHECK_FALSE(metadata.title.has_value());
}

TEST_CASE("MetadataService performs extraction on its worker thread and persists the result")
{
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const QString databasePath =
        QDir(directory.path()).filePath(QStringLiteral("library.sqlite3"));
    const QString artworkPath =
        QDir(directory.path()).filePath(QStringLiteral("artwork"));
    {
        donya::services::MetadataService service(databasePath, artworkPath);
        const auto rejected = service.extract(
            QStringLiteral("before-start"),
            fixture(QStringLiteral("metadata-flac.flac")));
        REQUIRE(rejected.has_value());
        CHECK(rejected->code == MetadataErrorCode::ExtractionFailed);
    }
    {
        donya::services::MetadataService service(databasePath, artworkPath);
        service.start();
    }

    bool databaseReady = false;
    bool extractionCompleted = false;
    QString failureCode;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);

    {
        donya::services::MetadataService service(databasePath, artworkPath);
        QObject::connect(&service, &donya::services::MetadataService::eventPublished,
            &loop, [&](const QString& event, const QJsonObject& payload) {
                if (event == QStringLiteral("metadata.databaseStatus")) {
                    databaseReady = payload.value(QStringLiteral("ready")).toBool();
                } else if (event == QStringLiteral("metadata.completed")) {
                    extractionCompleted =
                        payload.value(QStringLiteral("requestId")).toString()
                        == QStringLiteral("metadata-worker-test");
                    loop.quit();
                } else if (event == QStringLiteral("metadata.error")) {
                    failureCode = payload.value(QStringLiteral("code")).toString();
                    loop.quit();
                }
            });
        service.start();
        const auto rejected = service.extract(
            QStringLiteral("invalid"), QStringLiteral("relative.mp3"));
        REQUIRE(rejected.has_value());
        CHECK(rejected->code == MetadataErrorCode::InvalidPath);
        CHECK_FALSE(service.extract(
            QStringLiteral("metadata-worker-test"),
            fixture(QStringLiteral("metadata-flac.flac"))).has_value());
        timeout.start(10000);
        loop.exec();
    }

    CHECK(databaseReady);
    CHECK(extractionCompleted);
    CHECK(failureCode.isEmpty());

    DatabaseManager database(databasePath);
    DatabaseError error;
    REQUIRE(database.initialize(error));
    TrackRepository tracks(database);
    TrackRecord track;
    bool found = false;
    REQUIRE(tracks.findByPath(
        QFileInfo(fixture(QStringLiteral("metadata-flac.flac"))).canonicalFilePath(),
        track,
        found,
        error));
    CHECK(found);
    CHECK(track.metadata.title == QStringLiteral("آزمون موسیقی"));
    CHECK(scalar(database.connection(), QStringLiteral("SELECT count(*) FROM artworks")) == 1);
}
