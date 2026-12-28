# Benchmarking Plan

Benchmarking must use repeatable fixtures and report environment details.

## Measurements

- Record median and tail latency for UI-visible operations.
- Record throughput for scanning and metadata extraction.
- Record peak and steady-state memory.
- Compare 10k, 50k, and 100k-track synthetic libraries.
- Include cold and warm startup after database optimization.
- Re-run corruption and missing-file cases with the same fixture.

## Reporting

Each benchmark report includes hardware, OS, Qt/FFmpeg/SQLite versions, build mode, fixture characteristics, repetitions, and known limitations. No target is approved as pass/fail until release thresholds are decided.
