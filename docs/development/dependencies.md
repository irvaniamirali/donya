# Dependency Strategy

vcpkg is the manifest-based dependency provider for C++ libraries where appropriate. Qt is managed through Qt's official distribution mechanism, not assumed from vcpkg, and CMake discovery must be reproducible.

Node dependencies support the React frontend. Dependency lockfiles should be committed for reproducible frontend builds.

The vcpkg manifest pins its builtin registry to
`d7d5eee2611cd25a114e65ac4d148738f206be81` and declares `spdlog`, `catch2`,
`taglib`, and FFmpeg 9.1 with only `avcodec`, `avformat`, and `swresample`
enabled.
FFmpeg is dynamically linked through the `arm64-osx-dynamic` community triplet;
the port build reported LGPL 2.1-or-later and used no GPL or nonfree features.
Qt 6.12.1, including matching WebEngine/WebChannel/Multimedia/Sql components, is
installed through Qt's official distribution mechanism and is not supplied by
vcpkg. `frontend/package-lock.json` records the frontend toolchain and UI
dependencies.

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
- **TagLib:** The pinned vcpkg port is TagLib 2.3.1, licensed `LGPL-2.1-only OR MPL-1.1`; select and satisfy the applicable obligations for the distribution model.
- **SQLite:** The SQLite public-domain status is generally recognized, but bundled source and third-party wrappers should still be reviewed and notices preserved.
- **spdlog:** Verify the selected version's MIT license and retain notices.
- **Catch2:** Verify the selected version's license and retain test dependency notices.
- **Liquid Glass:** The selected official GlassButton registry declares MIT and requires React 19 and Tailwind CSS v4. Its source is copied verbatim using `shadcn@4.24.1`, and its MIT notice is retained beside the source. `@ui-sdk/core` and `@ui-sdk/react` are pinned to `0.1.0-beta.13` (Apache-2.0) as required by the component.
- **Qt WebEngine:** The WebEngine component installed into the existing Qt SDK pulled Qt Positioning as an installer dependency, and the linked WebEngineCore binary has a QtPositioning runtime dependency. No QtPositioning API is used directly. Confirm the final transitive license inventory and Qt/Chromium notice requirements before distribution.
- **vcpkg and dependencies:** vcpkg metadata is not itself a license grant. Each manifest dependency requires its own review.

This document is not legal advice. Distribution decisions require a formal review of final dependency versions and build flags.
