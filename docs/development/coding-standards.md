# Coding Standards

## C++

- C++20 with clear, descriptive names.
- One public responsibility per type.
- Public headers remain under `include/` and implementation stays under `src/`.
- Prefer RAII for Qt and native resources.
- Prefer scoped enums and typed result/error types.
- Use Qt signal/slot connections for thread-aware UI integration.
- Treat cross-thread calls as explicit boundaries.
- Use existing Qt ownership rules and avoid manual lifetime management when a parent or RAII owner exists.
- Use `const` and `noexcept` where meaningful.

## Frontend

- Use TypeScript types for every bridge request and event.
- Keep bridge calls behind a typed frontend adapter.
- Avoid direct native API access.

## Errors and logging

- Domain operations return or publish stable typed errors.
- spdlog is used for structured application logging.
- Do not log private file contents or credentials.
- Log lifecycle, cancellation, corruption, database, and external-library failures.

## Git

- Work on a dedicated branch.
- Use focused commits.
- Never rewrite history or force-push shared branches.
