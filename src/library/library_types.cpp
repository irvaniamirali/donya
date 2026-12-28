#include "donya/library/library_types.h"

namespace donya::library {

QString scanStateName(ScanState state)
{
    switch (state) {
    case ScanState::Idle: return QStringLiteral("idle");
    case ScanState::Queued: return QStringLiteral("queued");
    case ScanState::Running: return QStringLiteral("running");
    case ScanState::Cancelling: return QStringLiteral("cancelling");
    case ScanState::Completed: return QStringLiteral("completed");
    case ScanState::CompletedWithWarnings: return QStringLiteral("completed_with_warnings");
    case ScanState::Failed: return QStringLiteral("failed");
    case ScanState::Cancelled: return QStringLiteral("cancelled");
    case ScanState::Interrupted: return QStringLiteral("interrupted");
    }
    return QStringLiteral("failed");
}

ScanState scanStateFromName(const QString& name)
{
    if (name == QStringLiteral("queued")) return ScanState::Queued;
    if (name == QStringLiteral("running")) return ScanState::Running;
    if (name == QStringLiteral("cancelling")) return ScanState::Cancelling;
    if (name == QStringLiteral("completed")) return ScanState::Completed;
    if (name == QStringLiteral("completed_with_warnings")) {
        return ScanState::CompletedWithWarnings;
    }
    if (name == QStringLiteral("failed")) return ScanState::Failed;
    if (name == QStringLiteral("cancelled")) return ScanState::Cancelled;
    if (name == QStringLiteral("interrupted")) return ScanState::Interrupted;
    return ScanState::Idle;
}

QString sortFieldName(SortField field)
{
    switch (field) {
    case SortField::Title: return QStringLiteral("title");
    case SortField::Artist: return QStringLiteral("artist");
    case SortField::Album: return QStringLiteral("album");
    case SortField::Path: return QStringLiteral("path");
    }
    return QStringLiteral("title");
}

bool parseSortField(const QString& value, SortField& field)
{
    if (value.isEmpty() || value == QStringLiteral("title")) {
        field = SortField::Title;
        return true;
    }
    if (value == QStringLiteral("artist")) {
        field = SortField::Artist;
        return true;
    }
    if (value == QStringLiteral("album")) {
        field = SortField::Album;
        return true;
    }
    if (value == QStringLiteral("path")) {
        field = SortField::Path;
        return true;
    }
    return false;
}

bool parseSortOrder(const QString& value, SortOrder& order)
{
    if (value.isEmpty() || value == QStringLiteral("asc")) {
        order = SortOrder::Ascending;
        return true;
    }
    if (value == QStringLiteral("desc")) {
        order = SortOrder::Descending;
        return true;
    }
    return false;
}

} // namespace donya::library
