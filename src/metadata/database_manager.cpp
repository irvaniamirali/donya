#include "donya/metadata/database_manager.h"

#include "migration_catalog.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

#include <spdlog/spdlog.h>

namespace donya::metadata {
namespace {

bool execute(
    QSqlDatabase& database,
    const QString& sql,
    DatabaseError& error,
    DatabaseErrorCode code = DatabaseErrorCode::ConfigurationFailed)
{
    QSqlQuery query(database);
    if (query.exec(sql)) {
        return true;
    }
    error = {
        code,
        QStringLiteral("A database operation failed."),
        query.lastError().text(),
        std::nullopt
    };
    return false;
}

bool pragmaInteger(QSqlDatabase& database, const QString& sql, int& value)
{
    QSqlQuery query(database);
    if (!query.exec(sql) || !query.next()) {
        return false;
    }
    value = query.value(0).toInt();
    return true;
}

} // namespace

DatabaseManager::DatabaseManager(QString databasePath)
    : databasePath_(std::move(databasePath))
    , connectionName_(QStringLiteral("donya-%1")
          .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)))
{
}

DatabaseManager::~DatabaseManager()
{
    close();
}

bool DatabaseManager::initialize(DatabaseError& error)
{
    error = {};
    if (initialized_) {
        MigrationRunner runner(database_);
        if (!runner.apply(error)) {
            close();
            return false;
        }
        if (!pragmaInteger(database_, QStringLiteral("PRAGMA user_version"), info_.schemaVersion)) {
            error = {
                DatabaseErrorCode::MigrationFailed,
                QStringLiteral("The database schema version could not be verified."),
                {},
                std::nullopt
            };
            close();
            return false;
        }
        return true;
    }
    info_ = {};
    if (databasePath_.trimmed().isEmpty()) {
        error = {
            DatabaseErrorCode::DirectoryUnavailable,
            QStringLiteral("The database path is empty."),
            {},
            std::nullopt
        };
        return false;
    }
    const QFileInfo databaseInfo(databasePath_);
    if (!databaseInfo.isAbsolute()) {
        error = {
            DatabaseErrorCode::DirectoryUnavailable,
            QStringLiteral("The database path must be absolute."),
            databasePath_,
            std::nullopt
        };
        return false;
    }
    if (!QSqlDatabase::drivers().contains(QStringLiteral("QSQLITE"))) {
        error = {
            DatabaseErrorCode::DriverUnavailable,
            QStringLiteral("The Qt QSQLITE driver is not available."),
            QSqlDatabase::drivers().join(QStringLiteral(", ")),
            std::nullopt
        };
        return false;
    }

    QDir directory(databaseInfo.absolutePath());
    if (!directory.exists() && !QDir().mkpath(directory.absolutePath())) {
        error = {
            DatabaseErrorCode::DirectoryUnavailable,
            QStringLiteral("The application data directory could not be created."),
            directory.absolutePath(),
            std::nullopt
        };
        return false;
    }

    while (QSqlDatabase::contains(connectionName_)) {
        connectionName_ = QStringLiteral("donya-%1")
            .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    }
    database_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName_);
    const QString absoluteDatabasePath = databaseInfo.absoluteFilePath();
    database_.setDatabaseName(absoluteDatabasePath);
    if (!database_.open()) {
        error = {
            DatabaseErrorCode::OpenFailed,
            QStringLiteral("The application database could not be opened."),
            database_.lastError().text(),
            std::nullopt
        };
        close();
        return false;
    }

    if (!execute(database_, QStringLiteral("PRAGMA busy_timeout = 5000"), error)
        || !execute(database_, QStringLiteral("PRAGMA foreign_keys = ON"), error)) {
        close();
        return false;
    }
    int foreignKeys = 0;
    if (!pragmaInteger(database_, QStringLiteral("PRAGMA foreign_keys"), foreignKeys)
        || foreignKeys != 1) {
        error = {
            DatabaseErrorCode::ConfigurationFailed,
            QStringLiteral("SQLite foreign key enforcement could not be enabled."),
            {},
            std::nullopt
        };
        close();
        return false;
    }
    info_.foreignKeysEnabled = true;

    QSqlQuery journalQuery(database_);
    if (!journalQuery.exec(QStringLiteral("PRAGMA journal_mode = WAL"))
        || !journalQuery.next()
        || journalQuery.value(0).toString().compare(QStringLiteral("wal"), Qt::CaseInsensitive) != 0) {
        journalQuery.finish();
        error = {
            DatabaseErrorCode::ConfigurationFailed,
            QStringLiteral("SQLite could not enable write-ahead logging."),
            journalQuery.lastError().text(),
            std::nullopt
        };
        close();
        return false;
    }
    info_.writeAheadLoggingEnabled = true;
    journalQuery.finish();

    if (!execute(database_, QStringLiteral("PRAGMA synchronous = FULL"), error)) {
        close();
        return false;
    }
    int synchronous = 0;
    if (!pragmaInteger(database_, QStringLiteral("PRAGMA synchronous"), synchronous)
        || synchronous != 2) {
        error = {
            DatabaseErrorCode::ConfigurationFailed,
            QStringLiteral("SQLite full synchronous durability could not be verified."),
            {},
            std::nullopt
        };
        close();
        return false;
    }
    QSqlQuery versionQuery(database_);
    if (!versionQuery.exec(QStringLiteral("SELECT sqlite_version()")) || !versionQuery.next()) {
        versionQuery.finish();
        error = {
            DatabaseErrorCode::ConfigurationFailed,
            QStringLiteral("The SQLite runtime version could not be read."),
            versionQuery.lastError().text(),
            std::nullopt
        };
        close();
        return false;
    }
    info_.sqliteVersion = versionQuery.value(0).toString();
    versionQuery.finish();

    QSqlQuery ftsQuery(database_);
    if (ftsQuery.exec(QStringLiteral(
            "CREATE VIRTUAL TABLE temp.donya_fts5_probe USING fts5(value)"))) {
        info_.fts5Available = true;
        if (!ftsQuery.exec(QStringLiteral("DROP TABLE temp.donya_fts5_probe"))) {
            ftsQuery.finish();
            error = {
                DatabaseErrorCode::ConfigurationFailed,
                QStringLiteral("The SQLite FTS5 capability probe could not be cleaned up."),
                ftsQuery.lastError().text(),
                std::nullopt
            };
            close();
            return false;
        }
    }
    ftsQuery.finish();

    QSqlQuery integrityQuery(database_);
    const bool integrityCheckRead =
        integrityQuery.exec(QStringLiteral("PRAGMA quick_check(1)"))
        && integrityQuery.next();
    const QString integrityResult = integrityCheckRead
        ? integrityQuery.value(0).toString()
        : QString{};
    if (!integrityCheckRead || integrityResult != QStringLiteral("ok")) {
        QString diagnostic = integrityQuery.lastError().text();
        if (diagnostic.isEmpty()) {
            diagnostic = integrityResult;
        }
        integrityQuery.finish();
        error = {
            DatabaseErrorCode::CorruptDatabase,
            QStringLiteral("SQLite reported a database integrity failure."),
            diagnostic,
            std::nullopt
        };
        close();
        return false;
    }
    integrityQuery.finish();

    MigrationRunner runner(database_);
    if (!runner.apply(error)) {
        close();
        return false;
    }
    int schemaVersion = 0;
    if (!pragmaInteger(database_, QStringLiteral("PRAGMA user_version"), schemaVersion)) {
        error = {
            DatabaseErrorCode::MigrationFailed,
            QStringLiteral("The database schema version could not be verified."),
            {},
            std::nullopt
        };
        close();
        return false;
    }
    info_.databasePath = absoluteDatabasePath;
    info_.schemaVersion = schemaVersion;
    initialized_ = true;
    spdlog::info(
        "Metadata database initialized path={} sqlite={} schema={} fts5={}",
        info_.databasePath.toStdString(),
        info_.sqliteVersion.toStdString(),
        info_.schemaVersion,
        info_.fts5Available);
    return true;
}

void DatabaseManager::close()
{
    initialized_ = false;
    if (database_.isValid()) {
        database_.close();
    }
    database_ = QSqlDatabase();
    if (!connectionName_.isEmpty() && QSqlDatabase::contains(connectionName_)) {
        QSqlDatabase::removeDatabase(connectionName_);
    }
    info_ = {};
}

bool DatabaseManager::isInitialized() const
{
    return initialized_;
}

const QSqlDatabase& DatabaseManager::connection() const
{
    return database_;
}

QSqlDatabase& DatabaseManager::connection()
{
    return database_;
}

const DatabaseInfo& DatabaseManager::info() const
{
    return info_;
}

bool DatabaseManager::applicationPaths(
    QString& databasePath,
    QString& artworkDirectory,
    DatabaseError& error)
{
    const QString dataDirectory =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dataDirectory.trimmed().isEmpty()) {
        error = {
            DatabaseErrorCode::DirectoryUnavailable,
            QStringLiteral("The application data directory is unavailable."),
            {},
            std::nullopt
        };
        return false;
    }
    databasePath = QDir(dataDirectory).filePath(QStringLiteral("donya.sqlite3"));
    artworkDirectory = QDir(dataDirectory).filePath(QStringLiteral("Artwork"));
    return true;
}

MigrationRunner::MigrationRunner(QSqlDatabase& database)
    : database_(database)
{
}

bool MigrationRunner::apply(DatabaseError& error) const
{
    return apply(builtInMigrations(), error);
}

bool MigrationRunner::apply(
    const QList<Migration>& migrations,
    DatabaseError& error) const
{
    error = {};
    if (!execute(
            database_,
            QStringLiteral(
                "CREATE TABLE IF NOT EXISTS schema_migrations ("
                "version INTEGER PRIMARY KEY CHECK(version > 0),"
                "name TEXT NOT NULL UNIQUE,"
                "applied_at TEXT NOT NULL)"),
            error,
            DatabaseErrorCode::MigrationFailed)) {
        return false;
    }

    QList<Migration> ordered = migrations;
    std::sort(ordered.begin(), ordered.end(), [](const Migration& left, const Migration& right) {
        return left.version < right.version;
    });
    for (qsizetype i = 0; i < ordered.size(); ++i) {
        if (ordered.at(i).version != i + 1 || ordered.at(i).name.trimmed().isEmpty()) {
            error = {
                DatabaseErrorCode::MigrationFailed,
                QStringLiteral("The migration sequence is invalid."),
                ordered.at(i).name,
                ordered.at(i).version
            };
            return false;
        }
    }

    int userVersion = 0;
    if (!pragmaInteger(database_, QStringLiteral("PRAGMA user_version"), userVersion)) {
        error = {
            DatabaseErrorCode::MigrationFailed,
            QStringLiteral("SQLite did not return a schema version."),
            {},
            std::nullopt
        };
        return false;
    }
    if (userVersion > ordered.size()) {
        error = {
            DatabaseErrorCode::UnsupportedSchema,
            QStringLiteral("The database was created by a newer version of Donya."),
            QString::number(userVersion),
            std::nullopt
        };
        return false;
    }

    QSqlQuery history(database_);
    if (!history.exec(QStringLiteral("SELECT version, name FROM schema_migrations ORDER BY version"))) {
        error = {
            DatabaseErrorCode::MigrationFailed,
            QStringLiteral("The migration history could not be read."),
            history.lastError().text(),
            std::nullopt
        };
        return false;
    }
    int expectedVersion = 1;
    while (history.next()) {
        const int version = history.value(0).toInt();
        const QString name = history.value(1).toString();
        if (version != expectedVersion || version > userVersion
            || ordered.at(version - 1).name != name) {
            error = {
                DatabaseErrorCode::MigrationFailed,
                QStringLiteral("The migration history is inconsistent."),
                name,
                version
            };
            return false;
        }
        ++expectedVersion;
    }
    history.finish();
    if (expectedVersion - 1 != userVersion) {
        error = {
            DatabaseErrorCode::MigrationFailed,
            QStringLiteral("The migration history does not match the SQLite schema version."),
            {},
            std::nullopt
        };
        return false;
    }

    for (int version = userVersion + 1; version <= ordered.size(); ++version) {
        const Migration& migration = ordered.at(version - 1);
        if (!database_.transaction()) {
            error = {
                DatabaseErrorCode::TransactionFailed,
                QStringLiteral("A schema migration transaction could not be started."),
                database_.lastError().text(),
                version
            };
            return false;
        }
        bool succeeded = true;
        QString diagnostic;
        for (const QString& statement : migration.statements) {
            QSqlQuery query(database_);
            if (!query.exec(statement)) {
                succeeded = false;
                diagnostic = query.lastError().text();
                break;
            }
        }
        if (succeeded) {
            QSqlQuery insert(database_);
            insert.prepare(QStringLiteral(
                "INSERT INTO schema_migrations(version, name, applied_at) "
                "VALUES(:version, :name, :applied_at)"));
            insert.bindValue(QStringLiteral(":version"), version);
            insert.bindValue(QStringLiteral(":name"), migration.name);
            insert.bindValue(
                QStringLiteral(":applied_at"),
                QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
            succeeded = insert.exec();
            if (!succeeded) {
                diagnostic = insert.lastError().text();
            }
            insert.finish();
        }
        if (succeeded) {
            succeeded = execute(
                database_,
                QStringLiteral("PRAGMA user_version = %1").arg(version),
                error,
                DatabaseErrorCode::MigrationFailed);
            if (!succeeded) {
                diagnostic = error.diagnostic;
            }
        }
        if (!succeeded) {
            if (!database_.rollback()) {
                diagnostic += QStringLiteral(" Rollback failed: %1")
                    .arg(database_.lastError().text());
            }
            error = {
                DatabaseErrorCode::MigrationFailed,
                QStringLiteral("Database migration %1 (%2) failed.")
                    .arg(version)
                    .arg(migration.name),
                diagnostic,
                version
            };
            return false;
        }
        if (!database_.commit()) {
            diagnostic = database_.lastError().text();
            if (!database_.rollback()) {
                diagnostic += QStringLiteral(" Rollback failed: %1")
                    .arg(database_.lastError().text());
            }
            error = {
                DatabaseErrorCode::MigrationFailed,
                QStringLiteral("Database migration %1 (%2) could not be committed.")
                    .arg(version)
                    .arg(migration.name),
                diagnostic,
                version
            };
            return false;
        }
    }
    return true;
}

QList<MigrationRunner::Migration> MigrationRunner::builtInMigrations()
{
    return detail::builtInMigrations();
}

QString databaseErrorCodeName(DatabaseErrorCode code)
{
    switch (code) {
    case DatabaseErrorCode::DirectoryUnavailable: return QStringLiteral("DATABASE_DIRECTORY_UNAVAILABLE");
    case DatabaseErrorCode::DriverUnavailable: return QStringLiteral("DATABASE_DRIVER_UNAVAILABLE");
    case DatabaseErrorCode::OpenFailed: return QStringLiteral("DATABASE_OPEN_FAILED");
    case DatabaseErrorCode::ConfigurationFailed: return QStringLiteral("DATABASE_CONFIGURATION_FAILED");
    case DatabaseErrorCode::MigrationFailed: return QStringLiteral("DATABASE_MIGRATION_FAILED");
    case DatabaseErrorCode::SqlFailed: return QStringLiteral("DATABASE_QUERY_FAILED");
    case DatabaseErrorCode::TransactionFailed: return QStringLiteral("DATABASE_TRANSACTION_FAILED");
    case DatabaseErrorCode::ConstraintViolation: return QStringLiteral("DATABASE_CONSTRAINT_VIOLATION");
    case DatabaseErrorCode::UnsupportedSchema: return QStringLiteral("DATABASE_SCHEMA_UNSUPPORTED");
    case DatabaseErrorCode::CorruptDatabase: return QStringLiteral("DATABASE_CORRUPT");
    case DatabaseErrorCode::NotInitialized: return QStringLiteral("DATABASE_NOT_INITIALIZED");
    }
    return QStringLiteral("DATABASE_QUERY_FAILED");
}

} // namespace donya::metadata
