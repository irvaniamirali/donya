# ADR-0009: CMake, Ninja, and vcpkg

- **Status:** Proposed

## Context
The C++ native application requires reproducible builds and dependency manifests.

## Decision
Use CMake, Ninja, and vcpkg Manifest Mode. Qt is installed through Qt's official distribution mechanism and discovered by CMake.

## Alternatives
No separate build system or ad hoc dependency installation process is approved.

## Consequences
The team must document compiler, Qt, and vcpkg setup. The repository needs an implementation build graph in M0/M1.

## Limitations
Distribution of Qt and native libraries requires platform-specific verification.
