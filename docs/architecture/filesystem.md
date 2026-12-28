# Filesystem Architecture

Qt Core APIs provide filesystem operations:

- `QDir`, `QDirIterator`, and `QFileInfo` for discovery.
- `QFileSystemWatcher` for change notification.
- `QFile` for controlled file access.

## Scanning workflow

```mermaid
flowchart TD
    START[Start scan] --> QUEUE[Enumerate configured roots]
    QUEUE --> DISCOVER[Discover media candidates]
    DISCOVER --> COMPARE[Compare path and file state]
    COMPARE --> NEW[Insert new tracks]
    COMPARE --> CHANGED[Reextract changed metadata]
    COMPARE --> REMOVED[Mark missing or reconcile removal]
    NEW --> TX[Commit transaction]
    CHANGED --> TX
    REMOVED --> TX
    TX --> EVENT[Publish progress/result]
    EVENT --> END[Scan complete]
```

File watching is an accelerator, not the only source of truth. Periodic reconciliation and an explicit rescan repair missed watcher events, ignored files, and external process changes.

Filesystem failures are isolated per file and per root. Corrupt files do not abort an entire scan.
