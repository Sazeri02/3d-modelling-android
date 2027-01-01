# ThumbMesh Studio v2.0 — Architecture & Engineering Blueprint

Phone-first hard-surface quad & n-gon 3D modeling studio for Android, built natively with **Kotlin + Jetpack Compose + C++20 (NDK) + OpenGL ES 3.2**.

---

## 1. Architecture Overview

| Layer | Responsibility | Key Implementation Details |
|---|---|---|
| **Geometry Kernel (`engine/`)** | Pure C++20 BMesh-inspired polygon kernel, decoupled from Android | $O(1)$ hash-indexed adjacency (`edgeMapCache_`, `vertexEdgesCache_`, `vertexFacesCache_`), concave-safe quad/n-gon triangulation, area+angle weighted normals, auto-smooth split-normal builder, UVs, edge creases, sharp edges, `MeshDiagnostics`, and `repair()` |
| **Modeling Operations (`ops.hpp/.cpp`)** | Full hard-surface & topology editing toolkit | Watertight multi-segment `bevelEdges`/`bevelFaces`/`bevelVertices`, orientation-consistent multi-cut `loopCut`, Region & Individual `insetFaces`, `extrudeFaces` (Region/Individual/AlongNormals), crease-weighted `subdivideCatmullClark`, `bridgeSelectedEdges` (multi-edge loops), `fillSelection`, `dissolveEdges`, `connectVertices`, `bisectMesh`, `quadrangulateSelection` (Tris→Quads), Taubin `smoothSelection`, `flattenSelection`, spatial-hash `weldAllByDistance`, `recalculateNormalsOutside` |
| **Modifiers & Scene (`modifiers.hpp`, `scene.hpp`)** | Non-destructive stack, scene graph & zero-drift sessions | 9 modifiers (`Mirror` w/ Bisect, `Array`, `Bevel`, balanced BSP `Boolean CSG` w/ AABB early-out, `Subdivision`, `Solidify`, `Deform` Twist/Bend/Taper, `Wireframe`, `Displace`); cycle-safe parenting, circular Boolean guard, modifier reordering, ordered stack Apply, `separateSelectedFaces`, `setOrigin`, `applyTransforms`, and zero-drift `InteractiveSession` modal snapshots |
| **Persistence & I/O (`history.hpp`, `io.hpp`)** | Crash-safe offline storage & industry 3D formats | Portable explicit little-endian `.tmesh` v2 + IEEE CRC32 (backward-compatible with v1), atomic `.tmp`→rename saves, LZ77-compressed memory-budgeted 128-step `History` (`THS2`), spec-compliant `.glb`/`.gltf` (indexed split normals, UVs, full `nodes` parent-child hierarchy & `byteStride`), crash-safe OBJ + MTL + UVs, Binary & ASCII STL, magic-byte auto-detect importer |
| **OpenGL ES 3.2 Renderer (`app/src/main/cpp/`)** | High-FPS cached studio rendering | Per-object versioned GPU VBO caching (zero per-frame triangulation/upload when static), `RENDERMODE_WHEN_DIRTY` demand rendering, analytical `fwidth` infinite ground grid with depth write, ACES Filmic 3-point PBR + analytical IBL + multi-MatCap shaders, modifier-aware face selection highlight (`sourceFaceId`), 3D Transform Gizmo, Orthographic/Perspective camera with smooth animations, and real 2.6× GPU scissor-pass Magnifier Loupe |
| **Android Studio UI (`app/src/main/java/`)** | Thumb-first mobile UX | Anti-jump multi-touch `GestureController` (1-finger orbit/transform/box-select/modal-drag, 2-finger pan/zoom, 2/3-finger undo/redo, double-tap edge loop, long-press radial menu/loupe), live-rotating 3D orientation HUD, interactive modal op pill, Pro Mesh Tools drawer, Outliner + Transform/Diagnostics Inspector, full RGB PBR Material Editor, async SAF import, debounced auto-save |

---

## 2. Touch UX & Gesture State Machine

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Orbiting: 1-finger drag (Select tool)
    Idle --> BoxSelecting: 1-finger drag (Box Select tool)
    Idle --> Transforming: 1-finger drag (Move / Rotate / Scale or Gizmo handle)
    Idle --> ModalScrubbing: 1-finger drag (Active Extrude / Inset / Bevel / LoopCut modal)
    Idle --> CameraTwoFinger: 2+ finger pinch/pan (pointer-up jump protected)
    Idle --> RadialMenu: Long-press in Object / Face mode
    Idle --> MagnifierLoupe: Long-press in Vertex / Edge mode (2.6x GPU loupe)
    Idle --> UndoRedo: 2-finger tap (Undo) / 3-finger tap (Redo)
    Transforming --> Idle: Release (commit atomic history step)
    BoxSelecting --> Idle: Release (marquee select Replace/+Add/-Sub)
    ModalScrubbing --> Idle: Confirm ✓ (commit) or Cancel ✕ (revert snapshot)
```

---

## 3. OpenGL ES 3.2 Render Pipeline

1. **Per-Object GPU Cache Sync**: Rebuilds a single object's local-space surface VBO & topology wire VBO only when its `evalVersion`, `geometryVersion`, selection, shading, or material hash changes.
2. **Studio Radial Backdrop Pass**: Full-screen vignette + subtle horizon cue.
3. **Opaque / Translucent Surface Pass**: Split smooth/auto-smooth normals with ACES Filmic 3-point PBR + studio IBL, or Studio Clay / Red Sculpt Wax / Brushed Chrome / Wireframe / X-Ray / Normal Map Inspector; modifier-aware face selection tint via `sourceFaceId`.
4. **Infinite Analytical Ground Grid Pass**: Unprojected $y = 0$ world plane shader using `fwidth` screen-space derivatives (`0.25m`, `1m`, `4m`), crisp colored X/Z axes, distance/grazing fade, and exact `gl_FragDepth` writing.
5. **Symmetry Planes & Topology Overlay Pass**: Mirror X/Y/Z frames, cached quad/n-gon wireframes highlighting sharp edges (cyan) and Sub-D creases (magenta), base-mesh edit highlights, and 3D Cursor.
6. **3D Transform Gizmo & Axis Guide Pass**: Camera-distance-scaled Move arrows + XY/XZ/YZ planar handles, Rotate 3-axis rings + outer trackball ring, or Scale stems with live active-handle gold highlight.
7. **2.6× Magnifier Loupe Sub-Viewport Pass (on demand)**: Re-renders the scene with an aspect-corrected zoomed sub-frustum inside a `glViewport`/`glScissor` box directly aligned with the floating viewfinder reticle.

---

## 4. Binary Project Format (`.tmesh` v2)

| Section | Encoding | Notes |
|---|---|---|
| Header | `"TMSH"` + `uint32(2)` | Explicit little-endian; v1 reader retained for backward compatibility |
| Scene Metadata | Strings, IDs, enums, `cursor3D` | Active object, select/pivot/orientation modes |
| Materials | Count + explicit fields | ID, name, `baseColor[4]`, `metallic`, `roughness`, `emissive[3]` |
| Objects | Count + explicit fields | Hierarchy (`parentId`), TRS, flags, `autoSmoothAngleDeg`, vertices (`pos`, `uv`, `selected`), faces (`verts`, `mat`, `selected|smooth`), `selectedEdges`, `sharpEdges`, `edgeCreases`, and all 9 modifiers serialized field-by-field |
| Integrity Trailer | `uint32` IEEE CRC32 | Validated before accepting any loaded buffer; atomic `.tmp` write prevents partial saves |
| History Sidecar | `.tmesh.hist` (`"THS2"`) | LZ77-compressed snapshots + CRC32 trailer + cursor bounds check |
