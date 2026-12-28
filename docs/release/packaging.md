# Packaging

Packaging formats and installers are unresolved because release platforms have not been confirmed.

When platforms are approved, packaging must account for:

- Qt and Qt WebEngine runtime dependencies.
- FFmpeg and codec distribution requirements.
- TagLib and SQLite native libraries.
- Frontend assets.
- Application icons and metadata.
- Update and migration behavior.
- Code signing and notarization requirements where applicable.

Packaging must not claim unsupported platform coverage.
