#pragma once

#include "donya/metadata/database_manager.h"

namespace donya::metadata::detail {

[[nodiscard]] QList<MigrationRunner::Migration> builtInMigrations();

} // namespace donya::metadata::detail
