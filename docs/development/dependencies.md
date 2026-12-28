# Dependency Strategy

vcpkg is the manifest-based dependency provider for C++ libraries where appropriate. Qt is managed through Qt's official distribution mechanism, not assumed from vcpkg, and CMake discovery must be reproducible.

Node dependencies support the React frontend. Dependency lockfiles should be committed for reproducible frontend builds.

Dependency updates require:

- A reproducible manifest or lockfile change.
- License review.
- Build and test verification.
- Documentation updates for any architectural impact.

## Licensing review

The following items require product/distribution verification:

- **Qt and Qt WebEngine:** Qt licensing and proprietary/open-source obligations depend on the selected edition, usage, redistribution, and linking model.
- **Chromium through Qt WebEngine:** Chromium and bundled third-party notices must be retained and distributed as required by each component's license.
- **FFmpeg:** LGPL or GPL implications depend on the selected build configuration, dynamic/static linking, codec inclusion, and distribution method.
- **TagLib:** Verify the exact upstream license for the selected version and distribution model.
- **SQLite:** The SQLite public-domain status is generally recognized, but bundled source and third-party wrappers should still be reviewed and notices preserved.
- **spdlog:** Verify the selected version's MIT license and retain notices.
- **Catch2:** Verify the selected version's license and retain test dependency notices.
- **Liquid Glass:** Confirm package license, redistribution terms, and React compatibility; no implementation is approved until this is reviewed.
- **vcpkg and dependencies:** vcpkg metadata is not itself a license grant. Each manifest dependency requires its own review.

This document is not legal advice. Distribution decisions require a formal review of final dependency versions and build flags.
