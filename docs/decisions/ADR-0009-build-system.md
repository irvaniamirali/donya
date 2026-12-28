# ADR-0009: CMake, Ninja, and vcpkg

- **Status:** Accepted

## Context
The C++ native application requires reproducible builds and dependency manifests.

## Decision
Use CMake, Ninja, and vcpkg Manifest Mode. Qt is installed through Qt's official distribution mechanism and discovered by CMake. The M1 builtin vcpkg baseline is pinned in `vcpkg-configuration.json`.

## Alternatives
No separate build system or ad hoc dependency installation process is approved.

## Consequences
The team must document compiler, Qt, and vcpkg setup. The M1 build graph and frontend asset integration are in place.

## Limitations
Distribution of Qt and native libraries requires platform-specific verification.
