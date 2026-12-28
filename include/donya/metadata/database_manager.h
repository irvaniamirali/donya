#pragma once

#include <QSqlDatabase>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace donya::metadata {

enum class DatabaseErrorCode {
    DirectoryUnavailable,
    DriverUnavailable,
    OpenFailed,
    ConfigurationFailed,
    MigrationFailed,
    SqlFailed,
    TransactionFailed,
    ConstraintViolation,
    UnsupportedSchema,
    CorruptDatabase,
    NotInitialized
};

struct DatabaseError {
    DatabaseErrorCode code = DatabaseErrorCode::SqlFailed;
    QString message;
    QString diagnostic;
    std::optional<int> migrationVersion;
};

struct DatabaseInfo {
    QString databasePath;
    QString sqliteVersion;
    int schemaVersion = 0;
    bool foreignKeysEnabled = false;
    bool writeAheadLoggingEnabled = false;
    bool fts5Available = false;
};

class MigrationRunner;

class DatabaseManager final {
public:
    explicit DatabaseManager(QString databasePath);
    ~DatabaseManager();

    DatabaseManager(const DatabaseManager&) = delete;
    DatabaseManager& operator=(const DatabaseManager&) = delete;

    [[nodiscard]] bool initialize(DatabaseError& error);
    void close();
    [[nodiscard]] bool isInitialized() const;
    [[nodiscard]] QSqlDatabase& connection();
    [[nodiscard]] const QSqlDatabase& connection() const;
    [[nodiscard]] const DatabaseInfo& info() const;
    [[nodiscard]] static bool applicationPaths(
        QString& databasePath,
        QString& artworkDirectory,
        DatabaseError& error);

private:
    QString databasePath_;
    QString connectionName_;
    QSqlDatabase database_;
    DatabaseInfo info_;
    bool initialized_ = false;
};

class MigrationRunner final {
public:
    struct Migration {
        int version = 0;
        QString name;
        QStringList statements;
    };

    explicit MigrationRunner(QSqlDatabase& database);

    [[nodiscard]] bool apply(DatabaseError& error) const;
    [[nodiscard]] bool apply(
        const QList<Migration>& migrations,
        DatabaseError& error) const;
    [[nodiscard]] static QList<Migration> builtInMigrations();

private:
    QSqlDatabase& database_;
};

[[nodiscard]] QString databaseErrorCodeName(DatabaseErrorCode code);

} // namespace donya::metadata
