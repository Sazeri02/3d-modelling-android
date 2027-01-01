# ThumbMesh Studio — Pro Mobile 3D Modeling for Android

Phone-first, studio-grade hard-surface quad & n-gon polygon 3D modeling app for Android, engineered for **game assets, stylized props, and 3D printing** with thumb-friendly touch ergonomics.

- **Stack**: Kotlin + Jetpack Compose + C++20 BMesh Geometry Engine (NDK) + Custom OpenGL ES 3.2 Studio Renderer
- **Targets**: Android 8.0+ (`minSdk 26`, `targetSdk 35`), Portrait-first adaptive layout
- **Formats**: glTF 2.0 (`.glb` & `.gltf`), Wavefront OBJ + MTL, Binary & ASCII STL, native CRC32-verified `.tmesh` v2 offline projects

## Key Capabilities

- **C++20 Quad & N-Gon Geometry Kernel**: $O(1)$ topological adjacency cache, concave-safe ear-clipping triangulation, angle+area weighted smooth/auto-smooth normals, explicit sharp edges, Pixar OpenSubdiv-style Catmull-Clark edge creases, automatic UV projection (Box / Planar / Cylindrical / Spherical), and real-time mesh diagnostics & auto-repair (watertightness, manifoldness, Euler characteristic, area, volume).
- **Professional Modeling Toolkit**: Interactive zero-drift modal operations with live drag & numeric scrub (`Extrude` Region/Individual/Normals, `Inset` Region/Individual + Depth, watertight multi-segment `Bevel` with profile shaping, orientation-safe multi-cut `Loop Cut`, `Poke`), plus `Bridge Loops`, `Fill Face`, `Dissolve Edges`, `Connect Vertices`, `Bisect Plane Cut`, `Triangulate`, `Tris → Quads`, `Taubin Smooth`, `Flatten`, `Spatial-Hash Weld`, `Symmetrize`, `Recalculate Normals Outside`, `Separate`, `Set Origin`, and `Freeze Transforms`.
- **9 Non-Destructive Stackable Modifiers**: `Mirror` (X/Y/Z + Bisect), `Array` (3D offset, twist, scale), `Bevel`, `Boolean CSG` (balanced BSP Union / Subtract / Intersect with AABB pruning), `Catmull-Clark Subdivision`, `Solidify`, `Simple Deform` (Twist / Bend / Taper), `Wireframe Lattice`, and `Procedural Displace` — with Up/Down stack reordering and stack-ordered Apply.
- **OpenGL ES 3.2 Studio Renderer**: Dirty-versioned per-object GPU VBO caching with demand rendering (`RENDERMODE_WHEN_DIRTY`), analytical anti-aliased infinite ground grid, ACES Filmic 3-point PBR + studio IBL + multi-MatCap (`Studio Clay`, `Sculpt Wax`, `Chrome`, `Normal Inspector`, `Wire`, `X-Ray`), interactive 3D Transform Gizmo, Orthographic/Perspective camera with animated presets, live-rotating 3D orientation HUD, and a real 2.6× GPU-magnified precision loupe.
- **Crash-Safe Offline Persistence**: Atomic writes, CRC32 integrity verification, LZ77-compressed memory-budgeted 128-step Undo/Redo history persisted across restarts, debounced auto-save, and async SAF model import.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for full architecture, gesture state machine, render pipeline, and format specifications.

## Build & Test

### Run standalone C++20 engine unit tests (including ASan/UBSan)
```bash
cmake -S engine -B build-engine -DTHUMBMESH_BUILD_TESTS=ON
cmake --build build-engine -j
ctest --test-dir build-engine --output-on-failure
```

### Build Android APK & run Kotlin unit tests
```bash
./gradlew testDebugUnitTest assembleDebug
```