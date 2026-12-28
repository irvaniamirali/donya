#include "migration_catalog.h"

namespace donya::metadata::detail {
namespace {

QStringList initialSchemaStatements()
{
    return {
        QStringLiteral(
            "CREATE TABLE artists ("
            "id INTEGER PRIMARY KEY,"
            "name TEXT NOT NULL CHECK(length(trim(name)) > 0),"
            "name_key TEXT NOT NULL UNIQUE CHECK(length(name_key) > 0),"
            "created_at TEXT NOT NULL,"
            "updated_at TEXT NOT NULL)"),
        QStringLiteral(
            "CREATE TABLE albums ("
            "id INTEGER PRIMARY KEY,"
            "title TEXT NOT NULL CHECK(length(trim(title)) > 0),"
            "title_key TEXT NOT NULL CHECK(length(title_key) > 0),"
            "identity_key TEXT NOT NULL UNIQUE CHECK(length(identity_key) > 0),"
            "release_date TEXT,"
            "release_year INTEGER CHECK(release_year IS NULL OR release_year BETWEEN 1 AND 9999),"
            "created_at TEXT NOT NULL,"
            "updated_at TEXT NOT NULL)"),
        QStringLiteral(
            "CREATE TABLE genres ("
            "id INTEGER PRIMARY KEY,"
            "name TEXT NOT NULL CHECK(length(trim(name)) > 0),"
            "name_key TEXT NOT NULL UNIQUE CHECK(length(name_key) > 0))"),
        QStringLiteral(
            "CREATE TABLE artworks ("
            "id INTEGER PRIMARY KEY,"
            "sha256 TEXT NOT NULL UNIQUE CHECK(length(sha256) = 64),"
            "relative_path TEXT NOT NULL UNIQUE CHECK("
            "length(relative_path) > 0 AND instr(relative_path, '/') = 0 AND "
            "instr(relative_path, char(92)) = 0 AND relative_path <> '..'),"
            "mime_type TEXT NOT NULL,"
            "byte_size INTEGER NOT NULL CHECK(byte_size > 0),"
            "width INTEGER NOT NULL CHECK(width > 0),"
            "height INTEGER NOT NULL CHECK(height > 0),"
            "description TEXT NOT NULL,"
            "picture_type INTEGER NOT NULL CHECK(picture_type BETWEEN 0 AND 20),"
            "created_at TEXT NOT NULL)"),
        QStringLiteral(
            "CREATE TABLE tracks ("
            "id INTEGER PRIMARY KEY,"
            "path TEXT NOT NULL UNIQUE CHECK(length(path) > 0),"
            "file_size INTEGER NOT NULL CHECK(file_size >= 0),"
            "file_modified_ms INTEGER NOT NULL,"
            "title TEXT,"
            "album_id INTEGER REFERENCES albums(id) ON DELETE SET NULL,"
            "release_date TEXT,"
            "track_number INTEGER CHECK(track_number IS NULL OR track_number > 0),"
            "track_total INTEGER CHECK(track_total IS NULL OR track_total > 0),"
            "disc_number INTEGER CHECK(disc_number IS NULL OR disc_number > 0),"
            "disc_total INTEGER CHECK(disc_total IS NULL OR disc_total > 0),"
            "duration_ms INTEGER CHECK(duration_ms IS NULL OR duration_ms >= 0),"
            "bitrate_kbps INTEGER CHECK(bitrate_kbps IS NULL OR bitrate_kbps > 0),"
            "sample_rate INTEGER CHECK(sample_rate IS NULL OR sample_rate > 0),"
            "channels INTEGER CHECK(channels IS NULL OR channels > 0),"
            "codec TEXT,"
            "comment TEXT,"
            "metadata_status TEXT NOT NULL CHECK(metadata_status IN "
            "('complete', 'partial', 'no_embedded_metadata')),"
            "metadata_extracted_at TEXT NOT NULL,"
            "created_at TEXT NOT NULL,"
            "updated_at TEXT NOT NULL)"),
        QStringLiteral(
            "CREATE TABLE track_artists ("
            "track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,"
            "artist_id INTEGER NOT NULL REFERENCES artists(id) ON DELETE RESTRICT,"
            "position INTEGER NOT NULL CHECK(position >= 0),"
            "PRIMARY KEY(track_id, artist_id),"
            "UNIQUE(track_id, position))"),
        QStringLiteral(
            "CREATE TABLE album_artists ("
            "album_id INTEGER NOT NULL REFERENCES albums(id) ON DELETE CASCADE,"
            "artist_id INTEGER NOT NULL REFERENCES artists(id) ON DELETE RESTRICT,"
            "position INTEGER NOT NULL CHECK(position >= 0),"
            "PRIMARY KEY(album_id, artist_id),"
            "UNIQUE(album_id, position))"),
        QStringLiteral(
            "CREATE TABLE track_genres ("
            "track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,"
            "genre_id INTEGER NOT NULL REFERENCES genres(id) ON DELETE RESTRICT,"
            "position INTEGER NOT NULL CHECK(position >= 0),"
            "PRIMARY KEY(track_id, genre_id),"
            "UNIQUE(track_id, position))"),
        QStringLiteral(
            "CREATE TABLE track_artworks ("
            "track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,"
            "artwork_id INTEGER NOT NULL REFERENCES artworks(id) ON DELETE RESTRICT,"
            "picture_type INTEGER NOT NULL CHECK(picture_type BETWEEN 0 AND 20),"
            "description TEXT NOT NULL,"
            "is_primary INTEGER NOT NULL CHECK(is_primary IN (0, 1)),"
            "PRIMARY KEY(track_id, artwork_id, picture_type))"),
        QStringLiteral(
            "CREATE TABLE album_artworks ("
            "album_id INTEGER NOT NULL REFERENCES albums(id) ON DELETE CASCADE,"
            "artwork_id INTEGER NOT NULL REFERENCES artworks(id) ON DELETE RESTRICT,"
            "picture_type INTEGER NOT NULL CHECK(picture_type BETWEEN 0 AND 20),"
            "description TEXT NOT NULL,"
            "is_primary INTEGER NOT NULL CHECK(is_primary IN (0, 1)),"
            "PRIMARY KEY(album_id, artwork_id, picture_type))"),
        QStringLiteral("CREATE INDEX tracks_title_idx ON tracks(title)"),
        QStringLiteral("CREATE INDEX tracks_album_id_idx ON tracks(album_id)"),
        QStringLiteral("CREATE INDEX tracks_metadata_status_idx ON tracks(metadata_status)"),
        QStringLiteral("CREATE INDEX track_artists_artist_track_idx ON track_artists(artist_id, track_id)"),
        QStringLiteral("CREATE INDEX album_artists_artist_album_idx ON album_artists(artist_id, album_id)"),
        QStringLiteral("CREATE INDEX track_genres_genre_track_idx ON track_genres(genre_id, track_id)"),
        QStringLiteral("CREATE INDEX track_artworks_artwork_track_idx ON track_artworks(artwork_id, track_id)"),
        QStringLiteral("CREATE INDEX album_artworks_artwork_album_idx ON album_artworks(artwork_id, album_id)"),
        QStringLiteral("CREATE UNIQUE INDEX one_primary_track_artwork_idx ON track_artworks(track_id) WHERE is_primary = 1"),
        QStringLiteral("CREATE UNIQUE INDEX one_primary_album_artwork_idx ON album_artworks(album_id) WHERE is_primary = 1")
    };
}

} // namespace

QList<MigrationRunner::Migration> builtInMigrations()
{
    return {
        {
            1,
            QStringLiteral("initial_metadata_schema"),
            initialSchemaStatements()
        }
    };
}

} // namespace donya::metadata::detail
