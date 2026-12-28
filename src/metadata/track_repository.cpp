#include "donya/metadata/track_repository.h"

#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QSet>
#include <QVariant>

#include <QFileInfo>

namespace donya::metadata {
namespace {

QString identityText(const QString& value)
{
    return value.normalized(QString::NormalizationForm_C).trimmed().toCaseFolded();
}

QString nowUtc()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

QString canonicalTrackPath(const QString& path, bool requireExistingFile = false)
{
    const QFileInfo file(path);
    if (!file.isAbsolute()) {
        return {};
    }
    if (file.isFile()) {
        return file.canonicalFilePath();
    }
    return requireExistingFile ? QString{} : QDir::cleanPath(file.absoluteFilePath());
}

DatabaseError queryError(const QSqlQuery& query)
{
    const QSqlError sqlError = query.lastError();
    const bool constraint = sqlError.nativeErrorCode() == QStringLiteral("19")
        || sqlError.text().contains(QStringLiteral("constraint"), Qt::CaseInsensitive);
    return {
        constraint ? DatabaseErrorCode::ConstraintViolation : DatabaseErrorCode::SqlFailed,
        QStringLiteral("A database query failed."),
        sqlError.text(),
        std::nullopt
    };
}

DatabaseError transactionError(const DatabaseManager& database)
{
    return {
        DatabaseErrorCode::TransactionFailed,
        QStringLiteral("A metadata transaction failed."),
        database.connection().lastError().text(),
        std::nullopt
    };
}

void rollbackAfterFailure(QSqlDatabase& connection, DatabaseError& error)
{
    if (!connection.rollback()) {
        const QString rollbackError = QStringLiteral("Rollback failed: %1")
            .arg(connection.lastError().text());
        error.diagnostic = error.diagnostic.isEmpty()
            ? rollbackError
            : error.diagnostic + QLatin1Char(' ') + rollbackError;
    }
}

bool requireInitialized(const DatabaseManager& database, DatabaseError& error)
{
    if (database.isInitialized()) {
        return true;
    }
    error = {
        DatabaseErrorCode::NotInitialized,
        QStringLiteral("The metadata database is not initialized."),
        {},
        std::nullopt
    };
    return false;
}

QVariant optionalValue(const std::optional<QString>& value)
{
    return value ? QVariant(*value) : QVariant{};
}

QVariant optionalValue(const std::optional<int>& value)
{
    return value ? QVariant(*value) : QVariant{};
}

QVariant optionalValue(const std::optional<qint64>& value)
{
    return value ? QVariant::fromValue(*value) : QVariant{};
}

std::optional<QString> optionalString(const QVariant& value)
{
    return value.isNull() ? std::nullopt : std::optional<QString>(value.toString());
}

std::optional<int> optionalInt(const QVariant& value)
{
    return value.isNull() ? std::nullopt : std::optional<int>(value.toInt());
}

std::optional<qint64> optionalInt64(const QVariant& value)
{
    return value.isNull() ? std::nullopt : std::optional<qint64>(value.toLongLong());
}

QStringList uniqueOrdered(const QStringList& values)
{
    QStringList result;
    QSet<QString> keys;
    for (const QString& value : values) {
        const QString key = identityText(value);
        if (key.isEmpty() || keys.contains(key)) {
            continue;
        }
        keys.insert(key);
        result.append(value);
    }
    return result;
}

std::optional<int> yearFromDate(const std::optional<QString>& date)
{
    if (!date) {
        return std::nullopt;
    }
    static const QRegularExpression yearPattern(QStringLiteral("^(\\d{4})(?:-|$)"));
    const auto match = yearPattern.match(*date);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    bool ok = false;
    const int year = match.captured(1).toInt(&ok);
    return ok && year > 0 ? std::optional<int>(year) : std::nullopt;
}

QString albumIdentity(
    const QString& title,
    const QStringList& artists,
    const std::optional<QString>& releaseDate)
{
    QJsonArray identity;
    identity.append(identityText(title));
    for (const QString& artist : artists) {
        identity.append(identityText(artist));
    }
    identity.append(yearFromDate(releaseDate).value_or(0));
    return QString::fromLatin1(
        QCryptographicHash::hash(
            QJsonDocument(identity).toJson(QJsonDocument::Compact),
            QCryptographicHash::Sha256)
            .toHex());
}

bool runInsert(
    QSqlDatabase& connection,
    const QString& sql,
    const QVariantList& values,
    DatabaseError& error)
{
    QSqlQuery query(connection);
    query.prepare(sql);
    for (qsizetype i = 0; i < values.size(); ++i) {
        query.bindValue(static_cast<int>(i), values.at(i));
    }
    if (query.exec()) {
        return true;
    }
    error = queryError(query);
    return false;
}

template<typename FindOrCreateArtist>
bool setOrderedArtists(
    DatabaseManager& database,
    FindOrCreateArtist&& findOrCreate,
    const QString& table,
    const QString& ownerColumn,
    qint64 ownerId,
    const QStringList& values,
    DatabaseError& error)
{
    const QString deleteSql = QStringLiteral("DELETE FROM %1 WHERE %2 = ?")
        .arg(table, ownerColumn);
    if (!runInsert(database.connection(), deleteSql, {ownerId}, error)) {
        return false;
    }
    const QString insertSql = QStringLiteral(
        "INSERT INTO %1(%2, artist_id, position) VALUES(?, ?, ?)")
        .arg(table, ownerColumn);
    int position = 0;
    for (const QString& name : uniqueOrdered(values)) {
        qint64 artistId = 0;
        if (!findOrCreate(name, artistId, error)
            || !runInsert(database.connection(), insertSql,
                {ownerId, artistId, position++}, error)) {
            return false;
        }
    }
    return true;
}

bool setOrderedGenres(
    DatabaseManager& database,
    qint64 trackId,
    const QStringList& values,
    DatabaseError& error)
{
    if (!runInsert(
            database.connection(),
            QStringLiteral("DELETE FROM track_genres WHERE track_id = ?"),
            {trackId},
            error)) {
        return false;
    }
    int position = 0;
    for (const QString& genre : uniqueOrdered(values)) {
        const QString key = identityText(genre);
        QSqlQuery insertGenre(database.connection());
        insertGenre.prepare(QStringLiteral(
            "INSERT INTO genres(name, name_key) VALUES(?, ?) "
            "ON CONFLICT(name_key) DO NOTHING"));
        insertGenre.addBindValue(genre);
        insertGenre.addBindValue(key);
        if (!insertGenre.exec()) {
            error = queryError(insertGenre);
            return false;
        }
        QSqlQuery findGenre(database.connection());
        findGenre.prepare(QStringLiteral("SELECT id FROM genres WHERE name_key = ?"));
        findGenre.addBindValue(key);
        if (!findGenre.exec() || !findGenre.next()) {
            error = queryError(findGenre);
            if (error.diagnostic.isEmpty()) {
                error = {
                    DatabaseErrorCode::SqlFailed,
                    QStringLiteral("A genre could not be retrieved after insertion."),
                    key,
                    std::nullopt
                };
            }
            return false;
        }
        const qint64 genreId = findGenre.value(0).toLongLong();
        findGenre.finish();
        if (!runInsert(
                database.connection(),
                QStringLiteral(
                    "INSERT INTO track_genres(track_id, genre_id, position) VALUES(?, ?, ?)"),
                {trackId, genreId, position++},
                error)) {
            return false;
        }
    }
    return true;
}

bool findTrackId(
    QSqlDatabase& connection,
    const QString& path,
    qint64& id,
    bool& found,
    DatabaseError& error)
{
    QSqlQuery query(connection);
    query.prepare(QStringLiteral("SELECT id FROM tracks WHERE path = ?"));
    query.addBindValue(path);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    found = query.next();
    if (found) {
        id = query.value(0).toLongLong();
    }
    return true;
}

bool appendRelatedStrings(
    QSqlDatabase& connection,
    const QString& sql,
    qint64 id,
    QStringList& values,
    DatabaseError& error)
{
    QSqlQuery query(connection);
    query.prepare(sql);
    query.addBindValue(id);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    while (query.next()) {
        values.append(query.value(0).toString());
    }
    return true;
}

bool appendArtworkReferences(
    QSqlDatabase& connection,
    const QString& sql,
    qint64 id,
    QList<StoredArtwork>& artwork,
    DatabaseError& error)
{
    QSqlQuery query(connection);
    query.prepare(sql);
    query.addBindValue(id);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    while (query.next()) {
        artwork.append({
            query.value(0).toString(),
            query.value(1).toString(),
            query.value(2).toString(),
            query.value(3).toLongLong(),
            query.value(4).toInt(),
            query.value(5).toInt(),
            query.value(6).toString(),
            query.value(7).toInt(),
            query.value(8).toBool()
        });
    }
    return true;
}

bool readTrack(
    DatabaseManager& database,
    qint64 id,
    TrackRecord& track,
    bool& found,
    DatabaseError& error)
{
    QSqlQuery query(database.connection());
    query.prepare(QStringLiteral(
        "SELECT id, path, file_size, file_modified_ms, title, album_id, release_date, "
        "track_number, track_total, disc_number, disc_total, duration_ms, bitrate_kbps, "
        "sample_rate, channels, codec, comment, metadata_status, metadata_extracted_at "
        "FROM tracks WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    found = query.next();
    if (!found) {
        return true;
    }
    TrackRecord loaded;
    loaded.id = query.value(0).toLongLong();
    loaded.metadata.filePath = query.value(1).toString();
    loaded.metadata.fileSize = query.value(2).toLongLong();
    loaded.metadata.fileModifiedMs = query.value(3).toLongLong();
    loaded.metadata.title = optionalString(query.value(4));
    const QVariant albumValue = query.value(5);
    const qint64 albumId = albumValue.toLongLong();
    loaded.metadata.releaseDate = optionalString(query.value(6));
    loaded.metadata.trackNumber = optionalInt(query.value(7));
    loaded.metadata.trackTotal = optionalInt(query.value(8));
    loaded.metadata.discNumber = optionalInt(query.value(9));
    loaded.metadata.discTotal = optionalInt(query.value(10));
    loaded.metadata.durationMs = optionalInt64(query.value(11));
    loaded.metadata.bitrateKbps = optionalInt(query.value(12));
    loaded.metadata.sampleRate = optionalInt(query.value(13));
    loaded.metadata.channels = optionalInt(query.value(14));
    loaded.metadata.codec = optionalString(query.value(15));
    loaded.metadata.comment = optionalString(query.value(16));
    const QString status = query.value(17).toString();
    if (status == QStringLiteral("complete")) {
        loaded.metadata.status = MetadataStatus::Complete;
    } else if (status == QStringLiteral("no_embedded_metadata")) {
        loaded.metadata.status = MetadataStatus::NoEmbeddedMetadata;
    } else {
        loaded.metadata.status = MetadataStatus::Partial;
    }
    loaded.metadata.extractedAt = QDateTime::fromString(
        query.value(18).toString(), Qt::ISODateWithMs);
    query.finish();

    if (!appendRelatedStrings(
            database.connection(),
            QStringLiteral(
                "SELECT a.name FROM track_artists ta JOIN artists a ON a.id = ta.artist_id "
                "WHERE ta.track_id = ? ORDER BY ta.position"),
            id,
            loaded.metadata.artists,
            error)
        || !appendRelatedStrings(
            database.connection(),
            QStringLiteral(
                "SELECT g.name FROM track_genres tg JOIN genres g ON g.id = tg.genre_id "
                "WHERE tg.track_id = ? ORDER BY tg.position"),
            id,
            loaded.metadata.genres,
            error)) {
        return false;
    }
    if (!appendArtworkReferences(
            database.connection(),
            QStringLiteral(
                "SELECT a.sha256, a.relative_path, a.mime_type, a.byte_size, a.width, a.height, "
                "ta.description, ta.picture_type, ta.is_primary "
                "FROM track_artworks ta JOIN artworks a ON a.id = ta.artwork_id "
                "WHERE ta.track_id = ? ORDER BY ta.is_primary DESC, ta.picture_type, a.sha256"),
            id,
            loaded.artwork,
            error)) {
        return false;
    }
    if (albumValue.isNull()) {
        track = std::move(loaded);
        return true;
    }
    QSqlQuery album(database.connection());
    album.prepare(QStringLiteral("SELECT title, release_date FROM albums WHERE id = ?"));
    album.addBindValue(albumId);
    if (!album.exec()) {
        error = queryError(album);
        return false;
    }
    if (album.next()) {
        loaded.metadata.albumTitle = album.value(0).toString();
        if (loaded.metadata.releaseDate.value_or(QString{}).isEmpty()) {
            loaded.metadata.releaseDate = optionalString(album.value(1));
        }
    }
    album.finish();
    if (!appendRelatedStrings(
            database.connection(),
            QStringLiteral(
                "SELECT a.name FROM album_artists aa JOIN artists a ON a.id = aa.artist_id "
                "WHERE aa.album_id = ? ORDER BY aa.position"),
            albumId,
            loaded.metadata.albumArtists,
            error)) {
        return false;
    }
    track = std::move(loaded);
    return true;
}

template<typename FindOrCreateArtwork>
bool replaceArtworkRelations(
    DatabaseManager& database,
    FindOrCreateArtwork&& findOrCreateArtwork,
    const QString& relationTable,
    const QString& ownerColumn,
    qint64 ownerId,
    const QList<StoredArtwork>& artwork,
    bool preserveExistingAlbumArtwork,
    DatabaseError& error)
{
    const bool preserveAlbumArtwork =
        relationTable == QStringLiteral("album_artworks") && preserveExistingAlbumArtwork;
    if (!preserveAlbumArtwork) {
        const QString deleteSql = QStringLiteral("DELETE FROM %1 WHERE %2 = ?")
            .arg(relationTable, ownerColumn);
        if (!runInsert(database.connection(), deleteSql, {ownerId}, error)) {
            return false;
        }
    }
    bool hasPrimary = false;
    if (preserveAlbumArtwork) {
        QSqlQuery primary(database.connection());
        primary.prepare(QStringLiteral(
            "SELECT 1 FROM album_artworks WHERE album_id = ? AND is_primary = 1"));
        primary.addBindValue(ownerId);
        if (!primary.exec()) {
            error = queryError(primary);
            return false;
        }
        hasPrimary = primary.next();
    }
    int primaryIndex = -1;
    for (qsizetype i = 0; i < artwork.size(); ++i) {
        if (artwork.at(i).pictureType == 3) {
            primaryIndex = static_cast<int>(i);
            break;
        }
    }
    if (primaryIndex < 0 && !artwork.isEmpty()) {
        primaryIndex = 0;
    }
    for (qsizetype i = 0; i < artwork.size(); ++i) {
        qint64 artworkId = 0;
        if (!findOrCreateArtwork(artwork.at(i), artworkId, error)) {
            return false;
        }
        const QString insertSql = relationTable == QStringLiteral("track_artworks")
            ? QStringLiteral(
                "INSERT OR IGNORE INTO track_artworks"
                "(track_id, artwork_id, picture_type, description, is_primary) "
                "VALUES(?, ?, ?, ?, ?)")
            : QStringLiteral(
                "INSERT OR IGNORE INTO album_artworks"
                "(album_id, artwork_id, picture_type, description, is_primary) "
                "VALUES(?, ?, ?, ?, ?)");
        if (!runInsert(
                database.connection(),
                insertSql,
                {ownerId, artworkId, artwork.at(i).pictureType,
                    artwork.at(i).description,
                    !hasPrimary && i == primaryIndex},
                error)) {
            return false;
        }
        if (!hasPrimary && i == primaryIndex) {
            hasPrimary = true;
        }
    }
    return true;
}

bool albumHasOtherTracks(
    QSqlDatabase& connection,
    qint64 albumId,
    qint64 trackId,
    bool& hasOtherTracks,
    DatabaseError& error)
{
    QSqlQuery query(connection);
    query.prepare(QStringLiteral(
        "SELECT 1 FROM tracks WHERE album_id = ? AND id <> ? LIMIT 1"));
    query.addBindValue(albumId);
    query.addBindValue(trackId);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    hasOtherTracks = query.next();
    return true;
}

} // namespace

ArtistRepository::ArtistRepository(DatabaseManager& database)
    : database_(database)
{
}

bool ArtistRepository::findById(
    qint64 id,
    ArtistRecord& artist,
    bool& found,
    DatabaseError& error) const
{
    error = {};
    artist = {};
    found = false;
    if (!requireInitialized(database_, error)) {
        return false;
    }
    QSqlQuery query(database_.connection());
    query.prepare(QStringLiteral("SELECT id, name FROM artists WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    found = query.next();
    if (!found) {
        return true;
    }
    artist = {query.value(0).toLongLong(), query.value(1).toString()};
    return true;
}

bool ArtistRepository::findOrCreate(
    const QString& name,
    qint64& id,
    DatabaseError& error) const
{
    error = {};
    const QString key = identityText(name);
    if (key.isEmpty()) {
        error = {
            DatabaseErrorCode::ConstraintViolation,
            QStringLiteral("Artist names cannot be empty."),
            {},
            std::nullopt
        };
        return false;
    }
    const QString timestamp = nowUtc();
    if (!runInsert(
            database_.connection(),
            QStringLiteral(
                "INSERT INTO artists(name, name_key, created_at, updated_at) VALUES(?, ?, ?, ?) "
                "ON CONFLICT(name_key) DO NOTHING"),
            {name, key, timestamp, timestamp},
            error)) {
        return false;
    }
    QSqlQuery query(database_.connection());
    query.prepare(QStringLiteral("SELECT id FROM artists WHERE name_key = ?"));
    query.addBindValue(key);
    if (!query.exec() || !query.next()) {
        error = queryError(query);
        return false;
    }
    id = query.value(0).toLongLong();
    return true;
}

AlbumRepository::AlbumRepository(DatabaseManager& database)
    : database_(database)
{
}

bool AlbumRepository::findById(
    qint64 id,
    AlbumRecord& album,
    bool& found,
    DatabaseError& error) const
{
    error = {};
    album = {};
    found = false;
    if (!requireInitialized(database_, error)) {
        return false;
    }
    QSqlQuery query(database_.connection());
    query.prepare(QStringLiteral("SELECT id, title, release_date FROM albums WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    found = query.next();
    if (!found) {
        return true;
    }
    AlbumRecord loaded{
        query.value(0).toLongLong(),
        query.value(1).toString(),
        {},
        optionalString(query.value(2)),
        {}
    };
    query.finish();
    if (!appendRelatedStrings(
            database_.connection(),
            QStringLiteral(
                "SELECT a.name FROM album_artists aa JOIN artists a ON a.id = aa.artist_id "
                "WHERE aa.album_id = ? ORDER BY aa.position"),
            id,
            loaded.artists,
            error)) {
        return false;
    }
    if (!appendArtworkReferences(
            database_.connection(),
            QStringLiteral(
                "SELECT a.sha256, a.relative_path, a.mime_type, a.byte_size, a.width, a.height, "
                "aa.description, aa.picture_type, aa.is_primary "
                "FROM album_artworks aa JOIN artworks a ON a.id = aa.artwork_id "
                "WHERE aa.album_id = ? ORDER BY aa.is_primary DESC, aa.picture_type, a.sha256"),
            id,
            loaded.artwork,
            error)) {
        return false;
    }
    album = std::move(loaded);
    return true;
}

bool AlbumRepository::findOrCreate(
    const QString& title,
    const QStringList& artistNames,
    const std::optional<QString>& releaseDate,
    qint64& id,
    DatabaseError& error) const
{
    error = {};
    const QString titleKey = identityText(title);
    if (titleKey.isEmpty()) {
        error = {
            DatabaseErrorCode::ConstraintViolation,
            QStringLiteral("Album titles cannot be empty."),
            {},
            std::nullopt
        };
        return false;
    }
    const QStringList uniqueArtists = uniqueOrdered(artistNames);
    const QString identity = albumIdentity(title, uniqueArtists, releaseDate);
    const QString timestamp = nowUtc();
    QSqlQuery insert(database_.connection());
    insert.prepare(QStringLiteral(
        "INSERT INTO albums(title, title_key, identity_key, release_date, release_year, "
        "created_at, updated_at) VALUES(?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(identity_key) DO UPDATE SET "
        "release_date = COALESCE(albums.release_date, excluded.release_date), "
        "release_year = COALESCE(albums.release_year, excluded.release_year), "
        "updated_at = excluded.updated_at"));
    insert.addBindValue(title);
    insert.addBindValue(titleKey);
    insert.addBindValue(identity);
    insert.addBindValue(optionalValue(releaseDate));
    insert.addBindValue(yearFromDate(releaseDate)
            ? QVariant(*yearFromDate(releaseDate))
            : QVariant{});
    insert.addBindValue(timestamp);
    insert.addBindValue(timestamp);
    if (!insert.exec()) {
        error = queryError(insert);
        return false;
    }
    QSqlQuery find(database_.connection());
    find.prepare(QStringLiteral("SELECT id FROM albums WHERE identity_key = ?"));
    find.addBindValue(identity);
    if (!find.exec() || !find.next()) {
        error = queryError(find);
        return false;
    }
    id = find.value(0).toLongLong();
    find.finish();

    ArtistRepository artists(database_);
    if (!uniqueArtists.isEmpty()
        && !setOrderedArtists(
            database_,
            [&artists](const QString& name, qint64& id, DatabaseError& artistError) {
                return artists.findOrCreate(name, id, artistError);
            },
            QStringLiteral("album_artists"),
            QStringLiteral("album_id"), id, uniqueArtists, error)) {
        return false;
    }
    return true;
}

ArtworkRepository::ArtworkRepository(DatabaseManager& database)
    : database_(database)
{
}

bool ArtworkRepository::findByHash(
    const QString& sha256,
    StoredArtwork& artwork,
    bool& found,
    DatabaseError& error) const
{
    error = {};
    artwork = {};
    found = false;
    if (!requireInitialized(database_, error)) {
        return false;
    }
    QSqlQuery query(database_.connection());
    query.prepare(QStringLiteral(
        "SELECT sha256, relative_path, mime_type, byte_size, width, height, "
        "description, picture_type FROM artworks WHERE sha256 = ?"));
    query.addBindValue(sha256);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    found = query.next();
    if (!found) {
        return true;
    }
    artwork = {
        query.value(0).toString(),
        query.value(1).toString(),
        query.value(2).toString(),
        query.value(3).toLongLong(),
        query.value(4).toInt(),
        query.value(5).toInt(),
        query.value(6).toString(),
        query.value(7).toInt()
    };
    return true;
}

bool ArtworkRepository::findOrCreate(
    const StoredArtwork& artwork,
    qint64& id,
    DatabaseError& error) const
{
    error = {};
    if (!runInsert(
            database_.connection(),
            QStringLiteral(
                "INSERT INTO artworks(sha256, relative_path, mime_type, byte_size, width, "
                "height, description, picture_type, created_at) "
                "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT(sha256) DO NOTHING"),
            {artwork.sha256, artwork.relativePath, artwork.mimeType, artwork.byteSize,
                artwork.width, artwork.height, artwork.description, artwork.pictureType,
                nowUtc()},
            error)) {
        return false;
    }
    QSqlQuery query(database_.connection());
    query.prepare(QStringLiteral("SELECT id FROM artworks WHERE sha256 = ?"));
    query.addBindValue(artwork.sha256);
    if (!query.exec() || !query.next()) {
        error = queryError(query);
        return false;
    }
    id = query.value(0).toLongLong();
    return true;
}

TrackRepository::TrackRepository(DatabaseManager& database)
    : database_(database)
    , artists_(database)
    , albums_(database)
    , artwork_(database)
{
}

bool TrackRepository::upsert(
    const TrackMetadata& metadata,
    const QList<StoredArtwork>& artwork,
    qint64& trackId,
    DatabaseError& error,
    MetadataMergePolicy mergePolicy)
{
    error = {};
    trackId = 0;
    if (!database_.isInitialized()) {
        error = {
            DatabaseErrorCode::NotInitialized,
            QStringLiteral("The metadata database is not initialized."),
            {},
            std::nullopt
        };
        return false;
    }
    const QString filePath = canonicalTrackPath(metadata.filePath, true);
    if (metadata.filePath.trimmed().isEmpty() || filePath.isEmpty()) {
        error = {
            DatabaseErrorCode::ConstraintViolation,
            QStringLiteral("A canonical absolute file path is required for a track."),
            {},
            std::nullopt
        };
        return false;
    }
    if (!database_.connection().transaction()) {
        error = transactionError(database_);
        return false;
    }

    std::optional<qint64> previousAlbumId;
    QSqlQuery previousAlbum(database_.connection());
    previousAlbum.prepare(QStringLiteral("SELECT album_id FROM tracks WHERE path = ?"));
    previousAlbum.addBindValue(filePath);
    if (!previousAlbum.exec()) {
        error = queryError(previousAlbum);
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }
    if (previousAlbum.next() && !previousAlbum.value(0).isNull()) {
        previousAlbumId = previousAlbum.value(0).toLongLong();
    }
    previousAlbum.finish();

    qint64 albumId = 0;
    const bool hasAlbum = metadata.albumTitle && !metadata.albumTitle->trimmed().isEmpty();
    if (hasAlbum && !albums_.findOrCreate(
            *metadata.albumTitle, metadata.albumArtists,
            metadata.releaseDate, albumId, error)) {
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }

    const QString timestamp = nowUtc();
    const QString missingValueUpdates =
        mergePolicy == MetadataMergePolicy::ReplaceMissing
        ? QStringLiteral(
              "title = excluded.title, "
              "album_id = excluded.album_id, "
              "release_date = excluded.release_date, "
              "track_number = excluded.track_number, "
              "track_total = excluded.track_total, "
              "disc_number = excluded.disc_number, "
              "disc_total = excluded.disc_total, "
              "duration_ms = excluded.duration_ms, "
              "bitrate_kbps = excluded.bitrate_kbps, "
              "sample_rate = excluded.sample_rate, "
              "channels = excluded.channels, "
              "codec = excluded.codec, "
              "comment = excluded.comment, ")
        : QStringLiteral(
              "title = COALESCE(excluded.title, tracks.title), "
              "album_id = COALESCE(excluded.album_id, tracks.album_id), "
              "release_date = COALESCE(excluded.release_date, tracks.release_date), "
              "track_number = COALESCE(excluded.track_number, tracks.track_number), "
              "track_total = COALESCE(excluded.track_total, tracks.track_total), "
              "disc_number = COALESCE(excluded.disc_number, tracks.disc_number), "
              "disc_total = COALESCE(excluded.disc_total, tracks.disc_total), "
              "duration_ms = COALESCE(excluded.duration_ms, tracks.duration_ms), "
              "bitrate_kbps = COALESCE(excluded.bitrate_kbps, tracks.bitrate_kbps), "
              "sample_rate = COALESCE(excluded.sample_rate, tracks.sample_rate), "
              "channels = COALESCE(excluded.channels, tracks.channels), "
              "codec = COALESCE(excluded.codec, tracks.codec), "
              "comment = COALESCE(excluded.comment, tracks.comment), ");
    QSqlQuery insert(database_.connection());
    insert.prepare(QStringLiteral(
        "INSERT INTO tracks(path, file_size, file_modified_ms, title, album_id, release_date, "
        "track_number, track_total, disc_number, disc_total, duration_ms, bitrate_kbps, "
        "sample_rate, channels, codec, comment, metadata_status, metadata_extracted_at, "
        "created_at, updated_at) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(path) DO UPDATE SET "
        "file_size = excluded.file_size, file_modified_ms = excluded.file_modified_ms, "
        "%1"
        "metadata_status = excluded.metadata_status, "
        "metadata_extracted_at = excluded.metadata_extracted_at, "
        "updated_at = excluded.updated_at").arg(missingValueUpdates));
    int bind = 0;
    insert.bindValue(bind++, filePath);
    insert.bindValue(bind++, metadata.fileSize);
    insert.bindValue(bind++, metadata.fileModifiedMs);
    insert.bindValue(bind++, optionalValue(metadata.title));
    insert.bindValue(bind++, hasAlbum ? QVariant::fromValue(albumId) : QVariant{});
    insert.bindValue(bind++, optionalValue(metadata.releaseDate));
    insert.bindValue(bind++, optionalValue(metadata.trackNumber));
    insert.bindValue(bind++, optionalValue(metadata.trackTotal));
    insert.bindValue(bind++, optionalValue(metadata.discNumber));
    insert.bindValue(bind++, optionalValue(metadata.discTotal));
    insert.bindValue(bind++, optionalValue(metadata.durationMs));
    insert.bindValue(bind++, optionalValue(metadata.bitrateKbps));
    insert.bindValue(bind++, optionalValue(metadata.sampleRate));
    insert.bindValue(bind++, optionalValue(metadata.channels));
    insert.bindValue(bind++, optionalValue(metadata.codec));
    insert.bindValue(bind++, optionalValue(metadata.comment));
    insert.bindValue(bind++, metadataStatusName(metadata.status));
    insert.bindValue(bind++, metadata.extractedAt.isValid()
            ? metadata.extractedAt.toUTC().toString(Qt::ISODateWithMs)
            : timestamp);
    insert.bindValue(bind++, timestamp);
    insert.bindValue(bind++, timestamp);
    if (!insert.exec()) {
        error = queryError(insert);
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }
    insert.finish();

    bool found = false;
    if (!findTrackId(database_.connection(), filePath, trackId, found, error)
        || !found) {
        if (error.message.isEmpty()) {
            error = {
                DatabaseErrorCode::SqlFailed,
                QStringLiteral("The track could not be retrieved after persistence."),
                filePath,
                std::nullopt
            };
        }
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }

    const bool replaceMissing = mergePolicy == MetadataMergePolicy::ReplaceMissing;
    if ((!metadata.artists.isEmpty() || replaceMissing)
        && !setOrderedArtists(
            database_,
            [this](const QString& name, qint64& id, DatabaseError& artistError) {
                return artists_.findOrCreate(name, id, artistError);
            },
            QStringLiteral("track_artists"),
            QStringLiteral("track_id"), trackId, metadata.artists, error)) {
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }
    if ((!metadata.genres.isEmpty() || replaceMissing)
        && !setOrderedGenres(database_, trackId, metadata.genres, error)) {
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }
    if ((!artwork.isEmpty() || replaceMissing)
        && !replaceArtworkRelations(
            database_,
            [this](const StoredArtwork& item, qint64& id, DatabaseError& artworkError) {
                return artwork_.findOrCreate(item, id, artworkError);
            },
            QStringLiteral("track_artworks"),
            QStringLiteral("track_id"), trackId, artwork, false, error)) {
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }
    if (hasAlbum && (!artwork.isEmpty() || replaceMissing)) {
        bool preserveAlbumArtwork = true;
        if (replaceMissing
            && !albumHasOtherTracks(
                database_.connection(), albumId, trackId, preserveAlbumArtwork, error)) {
            rollbackAfterFailure(database_.connection(), error);
            return false;
        }
        if (!replaceArtworkRelations(
                database_,
                [this](const StoredArtwork& item, qint64& id, DatabaseError& artworkError) {
                    return artwork_.findOrCreate(item, id, artworkError);
                },
                QStringLiteral("album_artworks"),
                QStringLiteral("album_id"), albumId, artwork, preserveAlbumArtwork, error)) {
            rollbackAfterFailure(database_.connection(), error);
            return false;
        }
    }
    if (replaceMissing && previousAlbumId && *previousAlbumId != albumId) {
        if (!runInsert(
                database_.connection(),
                QStringLiteral(
                    "DELETE FROM albums WHERE id = ? "
                    "AND NOT EXISTS (SELECT 1 FROM tracks WHERE album_id = ?)"),
                {*previousAlbumId, *previousAlbumId},
                error)) {
            rollbackAfterFailure(database_.connection(), error);
            return false;
        }
    }
    if (!database_.connection().commit()) {
        error = transactionError(database_);
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }
    return true;
}

bool TrackRepository::findByPath(
    const QString& filePath,
    TrackRecord& track,
    bool& found,
    DatabaseError& error) const
{
    qint64 id = 0;
    error = {};
    track = {};
    if (!requireInitialized(database_, error)) {
        found = false;
        return false;
    }
    const QString canonicalPath = canonicalTrackPath(filePath);
    if (canonicalPath.isEmpty()) {
        found = false;
        error = {
            DatabaseErrorCode::ConstraintViolation,
            QStringLiteral("A canonical absolute file path is required for a track."),
            {},
            std::nullopt
        };
        return false;
    }
    if (!findTrackId(database_.connection(), canonicalPath, id, found, error)) {
        return false;
    }
    if (!found) {
        return true;
    }
    return readTrack(database_, id, track, found, error);
}

bool TrackRepository::findById(
    qint64 id,
    TrackRecord& track,
    bool& found,
    DatabaseError& error) const
{
    error = {};
    track = {};
    if (!requireInitialized(database_, error)) {
        found = false;
        return false;
    }
    return readTrack(database_, id, track, found, error);
}

bool TrackRepository::list(
    qint64 offset,
    int limit,
    QList<TrackRecord>& tracks,
    DatabaseError& error) const
{
    error = {};
    tracks.clear();
    if (!requireInitialized(database_, error)) {
        return false;
    }
    if (offset < 0 || limit < 1 || limit > 200) {
        error = {
            DatabaseErrorCode::SqlFailed,
            QStringLiteral("Track listing requires a non-negative offset and a limit from 1 to 200."),
            {},
            std::nullopt
        };
        return false;
    }
    QSqlQuery query(database_.connection());
    query.prepare(QStringLiteral(
        "SELECT id FROM tracks ORDER BY title COLLATE NOCASE, path LIMIT ? OFFSET ?"));
    query.addBindValue(limit);
    query.addBindValue(offset);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    QList<qint64> ids;
    while (query.next()) {
        ids.append(query.value(0).toLongLong());
    }
    query.finish();
    for (qint64 id : ids) {
        TrackRecord track;
        bool found = false;
        if (!readTrack(database_, id, track, found, error)) {
            return false;
        }
        if (found) {
            tracks.append(std::move(track));
        }
    }
    return true;
}

bool TrackRepository::removeById(qint64 id, DatabaseError& error)
{
    error = {};
    if (!requireInitialized(database_, error)) {
        return false;
    }
    if (!database_.connection().transaction()) {
        error = transactionError(database_);
        return false;
    }
    if (!runInsert(
            database_.connection(),
            QStringLiteral("DELETE FROM tracks WHERE id = ?"),
            {id},
            error)) {
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }
    if (!database_.connection().commit()) {
        error = transactionError(database_);
        rollbackAfterFailure(database_.connection(), error);
        return false;
    }
    return true;
}

bool TrackRepository::existsByPath(
    const QString& filePath,
    bool& exists,
    DatabaseError& error) const
{
    error = {};
    if (!requireInitialized(database_, error)) {
        exists = false;
        return false;
    }
    const QString canonicalPath = canonicalTrackPath(filePath);
    if (canonicalPath.isEmpty()) {
        exists = false;
        error = {
            DatabaseErrorCode::ConstraintViolation,
            QStringLiteral("A canonical absolute file path is required for a track."),
            {},
            std::nullopt
        };
        return false;
    }
    qint64 id = 0;
    return findTrackId(database_.connection(), canonicalPath, id, exists, error);
}

bool TrackRepository::artworkReferences(
    QStringList& relativePaths,
    DatabaseError& error) const
{
    error = {};
    if (!requireInitialized(database_, error)) {
        relativePaths.clear();
        return false;
    }
    QSqlQuery query(database_.connection());
    if (!query.exec(QStringLiteral(
            "SELECT DISTINCT a.relative_path FROM artworks a "
            "JOIN (SELECT artwork_id FROM track_artworks "
            "UNION SELECT artwork_id FROM album_artworks) r ON r.artwork_id = a.id"))) {
        error = queryError(query);
        return false;
    }
    relativePaths.clear();
    while (query.next()) {
        relativePaths.append(query.value(0).toString());
    }
    return true;
}

} // namespace donya::metadata
