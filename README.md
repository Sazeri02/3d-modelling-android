# ThumbMesh — Mobile 3D Modeling for Android

Phone-first, hard-surface quad & n-gon polygon 3D modeling app for Android, designed for **game assets and stylized/low-poly props** with thumb-friendly touch ergonomics.

- **Stack**: Kotlin + Jetpack Compose + C++20 Mesh Engine (NDK) + Custom OpenGL ES 3.2 Renderer
- **Targets**: Android 8.0+ (`minSdk 26`), Portrait-first adaptive layout
- **Formats**: glTF 2.0 / GLB, OBJ + MTL, native `.tmesh` offline projects

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the full design specification, gesture state machine, render pipeline, and C++ engine architecture.

## Build & Test

### Run standalone C++20 engine unit tests
```bash
cmake -S engine -B build-engine -DTHUMBMESH_BUILD_TESTS=ON
cmake --build build-engine -j
ctest --test-dir build-engine --output-on-failure
```

### Build Android APK & run Kotlin unit tests
```bash
./gradlew testDebugUnitTest assembleDebug
```