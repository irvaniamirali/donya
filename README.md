# Donya 2.0

Donya is a local-first desktop music player. This repository is currently in the architecture and foundation phase for Donya 2.0; it does not contain a running application implementation.

## Documentation

- [Documentation index](docs/README.md)
- [Product vision](docs/product/vision.md)
- [Architecture overview](docs/architecture/overview.md)
- [Development roadmap](docs/roadmap/milestones.md)
- [Architecture decisions](docs/decisions/README.md)

## Intended architecture

- React and TypeScript with Liquid Glass components
- Qt 6 and Qt WebEngine
- Qt WebChannel bridge
- C++20 application and infrastructure services
- FFmpeg decoding and a separately isolated audio output layer
- TagLib metadata extraction
- SQLite local persistence
- CMake, Ninja, and vcpkg Manifest Mode

Platform support has not yet been decided and is not represented as a release commitment.

## License

This project is licensed under the [MIT License](LICENSE).
