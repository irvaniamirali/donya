#include "donya/library/library_repository.h"

#include <QDir>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>

#include <spdlog/spdlog.h>

namespace donya::library {
namespace {

metadata::DatabaseError queryError(const QSqlQuery& query)
{
    return {
        metadata::DatabaseErrorCode::SqlFailed,
        QStringLiteral("A music-library database operation failed."),
        query.lastError().text(),
        std::nullopt
    };
}

metadata::DatabaseError transactionError(metadata::DatabaseManager& database)
{
    return {
        metadata::DatabaseErrorCode::TransactionFailed,
        QStringLiteral("A music-library transaction failed."),
        database.connection().lastError().text(),
        std::nullopt
    };
}

bool execute(
    QSqlDatabase& connection,
    const QString& sql,
    metadata::DatabaseError& error)
{
    QSqlQuery query(connection);
    if (query.exec(sql)) {
        return true;
    }
    error = queryError(query);
    return false;
}

QString timestampNow()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

QStringList searchTerms(const QString& text)
{
    static const QRegularExpression expression(QStringLiteral("[\\p{L}\\p{N}]+"));
    QStringList terms;
    auto matches = expression.globalMatch(text);
    while (matches.hasNext()) {
        terms.append(matches.next().captured());
    }
    return terms;
}

QString ftsExpression(const QStringList& terms)
{
    QStringList clauses;
    clauses.reserve(terms.size());
    for (const QString& term : terms) {
        QString escaped = term;
        escaped.replace(QStringLiteral("\""), QStringLiteral("\"\""));
        clauses.append(QStringLiteral("\"%1\"*").arg(escaped));
    }
    return clauses.join(QStringLiteral(" AND "));
}

QString trackSearchSelect(const QString& idExpression)
{
    return QStringLiteral(
        "INSERT INTO library_track_search(rowid, title, artists, album, genres) "
        "SELECT t.id, COALESCE(t.title, ''), "
        "COALESCE((SELECT group_concat(a.name, ' ') FROM track_artists ta "
        "JOIN artists a ON a.id = ta.artist_id WHERE ta.track_id = t.id), ''), "
        "COALESCE(al.title, ''), "
        "COALESCE((SELECT group_concat(g.name, ' ') FROM track_genres tg "
        "JOIN genres g ON g.id = tg.genre_id WHERE tg.track_id = t.id), '') "
        "FROM tracks t LEFT JOIN albums al ON al.id = t.album_id WHERE t.id = %1")
        .arg(idExpression);
}

QString refreshTrackSearch(const QString& idExpression)
{
    return QStringLiteral(
        "DELETE FROM library_track_search WHERE rowid = %1; %2")
        .arg(idExpression, trackSearchSelect(idExpression));
}

QString refreshAlbumSearch(const QString& albumExpression)
{
    return QStringLiteral(
        "DELETE FROM library_track_search WHERE rowid IN "
        "(SELECT id FROM tracks WHERE album_id = %1); "
        "INSERT INTO library_track_search(rowid, title, artists, album, genres) "
        "SELECT t.id, COALESCE(t.title, ''), "
        "COALESCE((SELECT group_concat(a.name, ' ') FROM track_artists ta "
        "JOIN artists a ON a.id = ta.artist_id WHERE ta.track_id = t.id), ''), "
        "COALESCE(al.title, ''), "
        "COALESCE((SELECT group_concat(g.name, ' ') FROM track_genres tg "
        "JOIN genres g ON g.id = tg.genre_id WHERE tg.track_id = t.id), '') "
        "FROM tracks t LEFT JOIN albums al ON al.id = t.album_id WHERE t.album_id = %1")
        .arg(albumExpression);
}

bool readTrackRows(QSqlQuery& query, QList<LibraryTrack>& tracks)
{
    while (query.next()) {
        LibraryTrack track;
        track.id = query.value(0).toLongLong();
        track.path = query.value(1).toString();
        track.title = query.value(2).toString();
        track.artists = query.value(3).toString().split(
            QChar(0x1f), Qt::SkipEmptyParts);
        track.album = query.value(4).toString();
        track.genres = query.value(5).toString().split(
            QChar(0x1f), Qt::SkipEmptyParts);
        track.durationMs = query.value(6).isNull()
            ? -1
            : query.value(6).toLongLong();
        track.fileSize = query.value(7).toLongLong();
        track.fileModifiedMs = query.value(8).toLongLong();
        tracks.append(std::move(track));
    }
    return true;
}

QString aggregatedTrackColumns()
{
    return QStringLiteral(
        "t.id, t.path, COALESCE(t.title, ''), "
        "COALESCE((SELECT group_concat(a.name, char(31)) FROM track_artists ta "
        "JOIN artists a ON a.id = ta.artist_id WHERE ta.track_id = t.id "
        "ORDER BY ta.position), ''), "
        "COALESCE(al.title, ''), "
        "COALESCE((SELECT group_concat(g.name, char(31)) FROM track_genres tg "
        "JOIN genres g ON g.id = tg.genre_id WHERE tg.track_id = t.id "
        "ORDER BY tg.position), ''), "
        "t.duration_ms, t.file_size, t.file_modified_ms");
}

QString sortExpression(SortField field)
{
    switch (field) {
    case SortField::Title:
        return QStringLiteral("COALESCE(t.title, '') COLLATE NOCASE");
    case SortField::Artist:
        return QStringLiteral(
            "COALESCE((SELECT a.name FROM track_artists ta "
            "JOIN artists a ON a.id = ta.artist_id WHERE ta.track_id = t.id "
            "ORDER BY ta.position LIMIT 1), '') COLLATE NOCASE");
    case SortField::Album:
        return QStringLiteral("COALESCE(al.title, '') COLLATE NOCASE");
    case SortField::Path:
        return QStringLiteral("t.path COLLATE NOCASE");
    }
    return QStringLiteral("COALESCE(t.title, '') COLLATE NOCASE");
}

QString escapedLikePattern(QString text)
{
    text.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
    text.replace(QStringLiteral("%"), QStringLiteral("\\%"));
    text.replace(QStringLiteral("_"), QStringLiteral("\\_"));
    return QStringLiteral("%1%").arg(text);
}

} // namespace

LibraryRepository::LibraryRepository(metadata::DatabaseManager& database)
    : database_(database)
{
}

bool LibraryRepository::initialize(metadata::DatabaseError& error)
{
    error = {};
    if (!database_.isInitialized()) {
        error = {
            metadata::DatabaseErrorCode::NotInitialized,
            QStringLiteral("The metadata database is not initialized."),
            {},
            std::nullopt
        };
        return false;
    }

    QSqlQuery interrupted(database_.connection());
    interrupted.prepare(QStringLiteral(
        "UPDATE library_roots SET last_scan_status = 'interrupted', "
        "last_scan_error = ? WHERE last_scan_status IN ('running', 'cancelling')"));
    interrupted.addBindValue(QStringLiteral("The application stopped before this scan completed."));
    if (!interrupted.exec()) {
        error = queryError(interrupted);
        return false;
    }

    if (!ensureSearchIndex(error)) {
        spdlog::warn(
            "FTS5 library search index unavailable; using SQL fallback: {}",
            error.diagnostic.toStdString());
        error = {};
    }
    return true;
}

bool LibraryRepository::ensureSearchIndex(metadata::DatabaseError& error)
{
    fts5Enabled_ = false;
    if (!database_.info().fts5Available) {
        return true;
    }

    QSqlDatabase& connection = database_.connection();
    if (!connection.transaction()) {
        error = transactionError(database_);
        return false;
    }
    const auto fail = [&]() {
        if (!connection.rollback()) {
            error.diagnostic += QStringLiteral(" Rollback failed: %1")
                .arg(connection.lastError().text());
        }
        return false;
    };

    if (!execute(connection, QStringLiteral(
            "CREATE TABLE IF NOT EXISTS library_search_schema ("
            "feature TEXT PRIMARY KEY, version INTEGER NOT NULL CHECK(version > 0))"), error)
        || !execute(connection, QStringLiteral(
            "CREATE VIRTUAL TABLE IF NOT EXISTS library_track_search USING fts5("
            "title, artists, album, genres, "
            "tokenize='unicode61 remove_diacritics 2')"), error)) {
        return fail();
    }

    const QStringList triggers{
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_tracks_search_insert "
            "AFTER INSERT ON tracks BEGIN %1; END").arg(trackSearchSelect(QStringLiteral("NEW.id"))),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_tracks_search_update "
            "AFTER UPDATE ON tracks BEGIN "
            "DELETE FROM library_track_search WHERE rowid = OLD.id; %1; END")
            .arg(trackSearchSelect(QStringLiteral("NEW.id"))),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_tracks_search_delete "
            "AFTER DELETE ON tracks BEGIN "
            "DELETE FROM library_track_search WHERE rowid = OLD.id; END"),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_track_artists_search_insert "
            "AFTER INSERT ON track_artists BEGIN %1; END")
            .arg(refreshTrackSearch(QStringLiteral("NEW.track_id"))),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_track_artists_search_delete "
            "AFTER DELETE ON track_artists BEGIN %1; END")
            .arg(refreshTrackSearch(QStringLiteral("OLD.track_id"))),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_track_genres_search_insert "
            "AFTER INSERT ON track_genres BEGIN %1; END")
            .arg(refreshTrackSearch(QStringLiteral("NEW.track_id"))),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_track_genres_search_delete "
            "AFTER DELETE ON track_genres BEGIN %1; END")
            .arg(refreshTrackSearch(QStringLiteral("OLD.track_id"))),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_album_artists_search_insert "
            "AFTER INSERT ON album_artists BEGIN %1; END")
            .arg(refreshAlbumSearch(QStringLiteral("NEW.album_id"))),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_album_artists_search_delete "
            "AFTER DELETE ON album_artists BEGIN %1; END")
            .arg(refreshAlbumSearch(QStringLiteral("OLD.album_id"))),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS library_albums_search_update "
            "AFTER UPDATE ON albums BEGIN %1; END")
            .arg(refreshAlbumSearch(QStringLiteral("NEW.id")))
    };
    for (const QString& trigger : triggers) {
        if (!execute(connection, trigger, error)) {
            return fail();
        }
    }

    QSqlQuery version(connection);
    version.prepare(QStringLiteral(
        "SELECT version FROM library_search_schema WHERE feature = 'fts5'"));
    if (!version.exec()) {
        error = queryError(version);
        return fail();
    }
    const bool rebuild = !version.next() || version.value(0).toInt() != 1;
    version.finish();
    if (rebuild) {
        if (!execute(connection, QStringLiteral("DELETE FROM library_track_search"), error)
            || !execute(connection, QStringLiteral(
                "INSERT INTO library_track_search(rowid, title, artists, album, genres) "
                "SELECT t.id, COALESCE(t.title, ''), "
                "COALESCE((SELECT group_concat(a.name, ' ') FROM track_artists ta "
                "JOIN artists a ON a.id = ta.artist_id WHERE ta.track_id = t.id), ''), "
                "COALESCE(al.title, ''), "
                "COALESCE((SELECT group_concat(g.name, ' ') FROM track_genres tg "
                "JOIN genres g ON g.id = tg.genre_id WHERE tg.track_id = t.id), '') "
                "FROM tracks t LEFT JOIN albums al ON al.id = t.album_id"), error)) {
            return fail();
        }
        QSqlQuery saveVersion(connection);
        saveVersion.prepare(QStringLiteral(
            "INSERT INTO library_search_schema(feature, version) VALUES('fts5', 1) "
            "ON CONFLICT(feature) DO UPDATE SET version = excluded.version"));
        if (!saveVersion.exec()) {
            error = queryError(saveVersion);
            return fail();
        }
    }
    if (!connection.commit()) {
        error = transactionError(database_);
        return fail();
    }
    fts5Enabled_ = true;
    return true;
}

bool LibraryRepository::listRoots(
    QList<LibraryRoot>& roots,
    metadata::DatabaseError& error) const
{
    error = {};
    roots.clear();
    QSqlQuery query(database_.connection());
    if (!query.exec(QStringLiteral(
            "SELECT id, path, display_name, enabled, created_at, last_successful_scan, "
            "scan_generation, last_scan_status, COALESCE(last_scan_error, '') "
            "FROM library_roots ORDER BY path COLLATE NOCASE, id"))) {
        error = queryError(query);
        return false;
    }
    while (query.next()) {
        LibraryRoot root;
        root.id = query.value(0).toLongLong();
        root.path = query.value(1).toString();
        root.displayName = query.value(2).toString();
        root.enabled = query.value(3).toBool();
        root.createdAt = QDateTime::fromString(query.value(4).toString(), Qt::ISODateWithMs);
        root.lastSuccessfulScan = QDateTime::fromString(
            query.value(5).toString(), Qt::ISODateWithMs);
        root.scanGeneration = query.value(6).toLongLong();
        root.scanState = scanStateFromName(query.value(7).toString());
        root.lastScanError = query.value(8).toString();
        roots.append(std::move(root));
    }
    return true;
}

bool LibraryRepository::addRoot(
    const QString& path,
    const QString& displayName,
    qint64& rootId,
    bool& created,
    metadata::DatabaseError& error)
{
    error = {};
    rootId = 0;
    created = false;
    QSqlQuery insert(database_.connection());
    insert.prepare(QStringLiteral(
        "INSERT INTO library_roots(path, display_name, created_at) VALUES(?, ?, ?) "
        "ON CONFLICT(path) DO NOTHING"));
    insert.addBindValue(path);
    insert.addBindValue(displayName);
    insert.addBindValue(timestampNow());
    if (!insert.exec()) {
        error = queryError(insert);
        return false;
    }
    created = insert.numRowsAffected() == 1;
    QSqlQuery find(database_.connection());
    find.prepare(QStringLiteral("SELECT id FROM library_roots WHERE path = ?"));
    find.addBindValue(path);
    if (!find.exec() || !find.next()) {
        error = queryError(find);
        return false;
    }
    rootId = find.value(0).toLongLong();
    return true;
}

bool LibraryRepository::removeRoot(
    qint64 rootId,
    QList<qint64>& removedTrackIds,
    metadata::DatabaseError& error)
{
    error = {};
    removedTrackIds.clear();
    QSqlDatabase& connection = database_.connection();
    if (!connection.transaction()) {
        error = transactionError(database_);
        return false;
    }

    QString rootPath;
    QSqlQuery root(connection);
    root.prepare(QStringLiteral("SELECT path FROM library_roots WHERE id = ?"));
    root.addBindValue(rootId);
    if (!root.exec()) {
        error = queryError(root);
    } else if (root.next()) {
        rootPath = root.value(0).toString();
    }
    root.finish();
    if (error.message.isEmpty() && rootPath.isEmpty()) {
        error = {
            metadata::DatabaseErrorCode::ConstraintViolation,
            QStringLiteral("The requested music-library directory no longer exists."),
            QString::number(rootId),
            std::nullopt
        };
    }
    if (!error.message.isEmpty()) {
        connection.rollback();
        return false;
    }

    QList<QPair<qint64, QString>> tracks;
    QSqlQuery owned(connection);
    owned.prepare(QStringLiteral(
        "SELECT t.id, t.path FROM library_root_tracks rt "
        "JOIN tracks t ON t.id = rt.track_id WHERE rt.root_id = ?"));
    owned.addBindValue(rootId);
    if (!owned.exec()) {
        error = queryError(owned);
    } else {
        while (owned.next()) {
            tracks.append({owned.value(0).toLongLong(), owned.value(1).toString()});
        }
    }
    owned.finish();
    if (error.message.isEmpty()) {
        QSqlQuery remove(connection);
        remove.prepare(QStringLiteral("DELETE FROM library_roots WHERE id = ?"));
        remove.addBindValue(rootId);
        if (!remove.exec() || remove.numRowsAffected() != 1) {
            error = queryError(remove);
        }
    }

    for (const auto& track : tracks) {
        if (!error.message.isEmpty()) {
            break;
        }
        QSqlQuery references(connection);
        references.prepare(QStringLiteral(
            "SELECT 1 FROM library_root_tracks WHERE track_id = ? LIMIT 1"));
        references.addBindValue(track.first);
        if (!references.exec()) {
            error = queryError(references);
            break;
        }
        if (references.next()) {
            continue;
        }
        QSqlQuery removeTrack(connection);
        removeTrack.prepare(QStringLiteral("DELETE FROM tracks WHERE id = ?"));
        removeTrack.addBindValue(track.first);
        if (!removeTrack.exec()) {
            error = queryError(removeTrack);
            break;
        }
        if (removeTrack.numRowsAffected() == 1) {
            removedTrackIds.append(track.first);
        }
    }
    if (!error.message.isEmpty()) {
        connection.rollback();
        removedTrackIds.clear();
        return false;
    }
    if (!connection.commit()) {
        error = transactionError(database_);
        connection.rollback();
        removedTrackIds.clear();
        return false;
    }
    return true;
}

bool LibraryRepository::beginScan(
    qint64 rootId,
    qint64& generation,
    metadata::DatabaseError& error)
{
    error = {};
    QSqlQuery update(database_.connection());
    update.prepare(QStringLiteral(
        "UPDATE library_roots SET scan_generation = scan_generation + 1, "
        "last_scan_status = 'running', last_scan_error = NULL WHERE id = ? AND enabled = 1"));
    update.addBindValue(rootId);
    if (!update.exec()) {
        error = queryError(update);
        return false;
    }
    if (update.numRowsAffected() != 1) {
        error = {
            metadata::DatabaseErrorCode::ConstraintViolation,
            QStringLiteral("The music-library directory is missing or disabled."),
            QString::number(rootId),
            std::nullopt
        };
        return false;
    }
    QSqlQuery query(database_.connection());
    query.prepare(QStringLiteral("SELECT scan_generation FROM library_roots WHERE id = ?"));
    query.addBindValue(rootId);
    if (!query.exec() || !query.next()) {
        error = queryError(query);
        return false;
    }
    generation = query.value(0).toLongLong();
    return true;
}

bool LibraryRepository::markObserved(
    qint64 rootId,
    qint64 generation,
    qint64 trackId,
    metadata::DatabaseError& error)
{
    error = {};
    QSqlQuery query(database_.connection());
    query.prepare(QStringLiteral(
        "INSERT INTO library_root_tracks(root_id, track_id, last_seen_generation) "
        "VALUES(?, ?, ?) ON CONFLICT(root_id, track_id) DO UPDATE SET "
        "last_seen_generation = excluded.last_seen_generation"));
    query.addBindValue(rootId);
    query.addBindValue(trackId);
    query.addBindValue(generation);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    return true;
}

bool LibraryRepository::finishScan(
    qint64 rootId,
    qint64 generation,
    bool withWarnings,
    qint64& removedTracks,
    metadata::DatabaseError& error)
{
    error = {};
    removedTracks = 0;
    QSqlDatabase& connection = database_.connection();
    if (!connection.transaction()) {
        error = transactionError(database_);
        return false;
    }

    QList<QPair<qint64, QString>> missingFromRoot;
    QSqlQuery findMissing(connection);
    findMissing.prepare(QStringLiteral(
        "SELECT t.id, t.path FROM library_root_tracks rt "
        "JOIN tracks t ON t.id = rt.track_id "
        "WHERE rt.root_id = ? AND rt.last_seen_generation <> ?"));
    findMissing.addBindValue(rootId);
    findMissing.addBindValue(generation);
    if (!findMissing.exec()) {
        error = queryError(findMissing);
        connection.rollback();
        return false;
    }
    while (findMissing.next()) {
        missingFromRoot.append({
            findMissing.value(0).toLongLong(),
            findMissing.value(1).toString()
        });
    }
    findMissing.finish();

    QSqlQuery removeMissing(connection);
    removeMissing.prepare(QStringLiteral(
        "DELETE FROM library_root_tracks WHERE root_id = ? AND last_seen_generation <> ?"));
    removeMissing.addBindValue(rootId);
    removeMissing.addBindValue(generation);
    if (!removeMissing.exec()) {
        error = queryError(removeMissing);
        connection.rollback();
        return false;
    }

    for (const auto& track : missingFromRoot) {
        QSqlQuery references(connection);
        references.prepare(QStringLiteral(
            "SELECT 1 FROM library_root_tracks WHERE track_id = ? LIMIT 1"));
        references.addBindValue(track.first);
        if (!references.exec()) {
            error = queryError(references);
            connection.rollback();
            return false;
        }
        if (references.next()) {
            continue;
        }
        QSqlQuery removeTrack(connection);
        removeTrack.prepare(QStringLiteral("DELETE FROM tracks WHERE id = ?"));
        removeTrack.addBindValue(track.first);
        if (!removeTrack.exec()) {
            error = queryError(removeTrack);
            connection.rollback();
            return false;
        }
        removedTracks += removeTrack.numRowsAffected();
    }

    QSqlQuery complete(connection);
    complete.prepare(QStringLiteral(
        "UPDATE library_roots SET last_successful_scan = ?, "
        "last_scan_status = ?, last_scan_error = NULL "
        "WHERE id = ? AND scan_generation = ?"));
    complete.addBindValue(timestampNow());
    complete.addBindValue(withWarnings
            ? scanStateName(ScanState::CompletedWithWarnings)
            : scanStateName(ScanState::Completed));
    complete.addBindValue(rootId);
    complete.addBindValue(generation);
    if (!complete.exec() || complete.numRowsAffected() != 1) {
        error = queryError(complete);
        connection.rollback();
        return false;
    }
    if (!connection.commit()) {
        error = transactionError(database_);
        connection.rollback();
        return false;
    }
    return true;
}

bool LibraryRepository::failScan(
    qint64 rootId,
    ScanState state,
    const QString& message,
    metadata::DatabaseError& error)
{
    error = {};
    QSqlQuery update(database_.connection());
    update.prepare(QStringLiteral(
        "UPDATE library_roots SET last_scan_status = ?, last_scan_error = ? WHERE id = ?"));
    update.addBindValue(scanStateName(state));
    update.addBindValue(message.left(2048));
    update.addBindValue(rootId);
    if (!update.exec()) {
        error = queryError(update);
        return false;
    }
    if (update.numRowsAffected() != 1) {
        error = {
            metadata::DatabaseErrorCode::ConstraintViolation,
            QStringLiteral("The music-library directory no longer exists."),
            QString::number(rootId),
            std::nullopt
        };
        return false;
    }
    return true;
}

bool LibraryRepository::listTracks(
    const QString& text,
    qint64 offset,
    int limit,
    SortField sortField,
    SortOrder sortOrder,
    SearchPage& page,
    metadata::DatabaseError& error) const
{
    error = {};
    page = {};
    if (offset < 0 || limit < 1 || limit > 100) {
        error = {
            metadata::DatabaseErrorCode::ConstraintViolation,
            QStringLiteral("Search pagination must use an offset of zero or greater and a limit from 1 to 100."),
            {},
            std::nullopt
        };
        return false;
    }
    page.offset = offset;
    page.limit = limit;
    page.fts5 = fts5Enabled_;

    QString filterSql;
    QVariant filterValue;
    bool noTerms = false;
    if (!text.trimmed().isEmpty()) {
        if (fts5Enabled_) {
            const QStringList terms = searchTerms(text);
            noTerms = terms.isEmpty();
            filterSql = QStringLiteral(
                "t.id IN (SELECT rowid FROM library_track_search "
                "WHERE library_track_search MATCH ?)");
            filterValue = ftsExpression(terms);
        } else {
            filterSql = QStringLiteral(
                "(COALESCE(t.title, '') LIKE ? ESCAPE '\\' COLLATE NOCASE OR "
                "EXISTS (SELECT 1 FROM track_artists ta JOIN artists a ON a.id = ta.artist_id "
                "WHERE ta.track_id = t.id AND a.name LIKE ? ESCAPE '\\' COLLATE NOCASE) OR "
                "COALESCE(al.title, '') LIKE ? ESCAPE '\\' COLLATE NOCASE OR "
                "EXISTS (SELECT 1 FROM track_genres tg JOIN genres g ON g.id = tg.genre_id "
                "WHERE tg.track_id = t.id AND g.name LIKE ? ESCAPE '\\' COLLATE NOCASE))");
            filterValue = escapedLikePattern(text.trimmed());
        }
    }

    if (noTerms) {
        return true;
    }

    QSqlQuery count(database_.connection());
    count.prepare(QStringLiteral(
        "SELECT count(*) FROM tracks t LEFT JOIN albums al ON al.id = t.album_id "
        "%1").arg(filterSql.isEmpty()
            ? QString{}
            : QStringLiteral("WHERE %1").arg(filterSql)));
    if (!filterSql.isEmpty()) {
        if (fts5Enabled_) {
            count.addBindValue(filterValue);
        } else {
            for (int i = 0; i < 4; ++i) {
                count.addBindValue(filterValue);
            }
        }
    }
    if (!count.exec() || !count.next()) {
        error = queryError(count);
        return false;
    }
    page.totalCount = count.value(0).toLongLong();

    const QString order = sortOrder == SortOrder::Ascending
        ? QStringLiteral("ASC")
        : QStringLiteral("DESC");
    const QString sql = QStringLiteral(
        "SELECT %1 FROM tracks t LEFT JOIN albums al ON al.id = t.album_id "
        "%2 ORDER BY %3 %4, t.id ASC LIMIT ? OFFSET ?")
        .arg(
            aggregatedTrackColumns(),
            filterSql.isEmpty() ? QString{} : QStringLiteral("WHERE %1").arg(filterSql),
            sortExpression(sortField),
            order);
    QSqlQuery query(database_.connection());
    query.prepare(sql);
    if (!filterSql.isEmpty()) {
        if (fts5Enabled_) {
            query.addBindValue(filterValue);
        } else {
            for (int i = 0; i < 4; ++i) {
                query.addBindValue(filterValue);
            }
        }
    }
    query.addBindValue(limit);
    query.addBindValue(offset);
    if (!query.exec()) {
        error = queryError(query);
        return false;
    }
    readTrackRows(query, page.tracks);
    return true;
}

bool LibraryRepository::statistics(
    LibraryStatistics& statistics,
    metadata::DatabaseError& error) const
{
    error = {};
    QSqlQuery query(database_.connection());
    if (!query.exec(QStringLiteral(
            "SELECT (SELECT count(*) FROM tracks), "
            "(SELECT count(*) FROM artists), (SELECT count(*) FROM albums), "
            "(SELECT count(*) FROM library_roots WHERE enabled = 1)"))
        || !query.next()) {
        error = queryError(query);
        return false;
    }
    statistics.trackCount = query.value(0).toLongLong();
    statistics.artistCount = query.value(1).toLongLong();
    statistics.albumCount = query.value(2).toLongLong();
    statistics.rootCount = query.value(3).toLongLong();
    return true;
}

} // namespace donya::library
