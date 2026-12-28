# Distribution

GitHub Actions is the intended CI/CD system. A workflow is not an official release target until a platform is approved.

## CI responsibilities

- Build and test native and frontend targets.
- Validate migrations and bridge contracts.
- Run Catch2 tests.
- Produce platform artifacts only for confirmed platforms.
- Generate and retain build and test provenance.

## Distribution responsibilities

Use documented, repeatable artifact names and checksums. If signing is required, manage secrets through CI provider protections and never store credentials in the repository.
