# Development Plan

## Dependency order

1. M0 establishes repository and architectural constraints.
2. M1 establishes the native host and bridge before application services.
3. M2 establishes stable audio interfaces and error behavior.
4. M3 establishes persistence and metadata types.
5. M4 uses M3 and M2 boundaries to build library workflows.
6. M5 adds queue and playlist behavior over stable playback and library APIs.
7. M6 integrates complete UI workflows.
8. M7 profiles and hardens the implementation.
9. M8 chooses and validates release targets.

## Work practices

- Add vertical slices when they test architectural boundaries.
- Keep native domain code independent of WebEngine types.
- Add migration and bridge compatibility tests before data or API changes.
- Document benchmark baselines rather than inventing performance claims.
- Confirm platform support before adding release matrices.
