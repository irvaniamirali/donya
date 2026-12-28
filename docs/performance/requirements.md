# Performance and Reliability Requirements

The architecture targets 50,000–100,000 tracks. These numbers are design targets, not verified claims.

## Targets to benchmark

- Cold and warm startup.
- Initial library state load.
- Full and incremental scans.
- Metadata extraction throughput.
- Text search latency.
- Artwork cache lookup.
- Database migration and transaction times.
- Queue update latency.
- Seek and volume response.
- Memory growth during long scans and playback.
- Shutdown duration and cancellation completion.

## Reliability goals

The UI remains responsive during background work. Unsupported or corrupted media is isolated. Missing files are reconciled without silently deleting valid state. Database writes are transactional and migrations are repeatable.
