# Build Architecture

CMake is the build system and Ninja is the default generator. vcpkg Manifest Mode defines library dependencies. Qt is installed through Qt's official distribution mechanism and discovered by CMake.

The project should define separate targets for:

- Qt/C++ application
- Native application and domain libraries
- Audio and infrastructure libraries
- React frontend assets
- C++ tests

Qt prefix discovery should be explicit and documented, rather than relying on one developer's machine. Frontend build output is embedded or served by the Qt host according to the chosen packaging mode.

No build files are created in this documentation-only foundation phase.
