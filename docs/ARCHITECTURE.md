# ThumbMesh — Architecture & UX Blueprint

Phone-first hard-surface polygon 3D modeling app for Android, optimized for **game assets and stylized/low-poly props**, built natively with **Kotlin + Jetpack Compose + C++20 (NDK) + OpenGL ES 3.2**.

---

## 1. Design Goals

| Dimension | Decision |
|---|---|
| **Paradigm** | Hard-surface quad & n-gon polygon modeling (box modeling, extrude, inset, bevel, loop cut, subdivision, booleans) |
| **Ergonomics** | Portrait-first, one-handed thumb zone bottom bar; adapts cleanly to landscape and tablets |
| **Core target** | `minSdk 26` (Android 8.0+), 60 FPS up to ~100k triangles on mid-range devices (`250k+` on flagships) |
| **Rendering** | Custom OpenGL ES 3.2 shader pipeline (Solid, MatCap clay, Wireframe overlay, X-Ray, PBR swatch, ID-picking, Grid, Symmetry plane) |
| **Workflow** | Non-destructive modifier pills (`Mirror`, `Array`, `Bevel`, `Boolean`, `Sub-D`) layered above an editable base mesh |
| **Materials** | Per-object and per-face PBR color swatches (`baseColor`, `metallic`, `roughness`) exported cleanly to glTF/GLB & OBJ/MTL |
| **Scene** | Multi-object scene with Outliner (hide/lock, duplicate, parent groups, merge/join, boolean target picking) |
| **Persistence** | Strictly local-first offline project gallery, auto-save, 100+ step delta Undo/Redo persisted to disk |
| **I/O** | Import/Export **glTF 2.0 / GLB** and **OBJ + MTL**, native `.tmesh` binary format, Android Sharesheet |

---

## 2. Touch UX & Gesture State Machine

Solving phone polygon modeling's five hardest bottlenecks:

1. **Smart Hybrid Camera vs. Tool Drag**
   - **Default (Select / Navigate)**: 1-finger drag on empty space orbits camera; 2-finger pinch zooms, 2-finger drag pans, 2-finger orbit twist adjusts roll/orbit cleanly.
   - **Active Tool (Move / Rotate / Scale / Extrude / Inset / Bevel / Loop Cut)**: 1-finger drag **anywhere** on the canvas drives the active operation along the active axis/constraint (eliminating tiny gizmo handle hunting). 2-finger gestures always pan/zoom/orbit.
2. **Smart Magnetic Picking + Floating Offset Loupe**
   - GPU offscreen ID-picking buffer renders encoded `(objectId, elementId)` pairs at high speed.
   - Screen-space magnetic radius search favors vertices > edges > faces within enlarged thumb tolerance (`28dp`–`40dp`), with CPU ray-cast verification for exact hit points.
   - Holding on geometry during selection spawns a **floating offset magnifier loupe** rendered above the thumb showing a zoomed crosshair.
3. **Tap-and-Hold Radial / Pie Menu**
   - Long-press (`240ms`) opens a context-sensitive radial wheel centered safely inside screen bounds:
     - **Face mode**: Extrude, Inset, Bevel, Delete, Subdivide, Material
     - **Edge mode**: Loop Cut, Bevel, Extrude, Bridge, Merge, Delete
     - **Vertex mode**: Move, Merge Center, Connect/Edge, Extrude, Delete, Snap
     - **Object mode**: Move, Rotate, Scale, Duplicate, Mirror, Boolean
4. **Live Numeric Pill & Smart Magnet Snapping**
   - Active tool displays a floating HUD pill showing the live delta (e.g., `+0.50 m`, `45.0°`, `2 seg`).
   - Drag horizontally across the pill to scrub smoothly; tap to type exact numbers.
   - Magnet snapping supports grid (`0.1m`, `0.25m`, `0.5m`, `1.0m`), vertex, edge midpoint, and angles (`15°`, `45°`, `90°`), emitting crisp Android haptic ticks on each snap.
5. **Fast Undo / Redo**
   - **2-finger tap** = Undo, **3-finger tap** = Redo (with visible top bar buttons).

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Orbiting: 1-finger drag (Select tool)
    Idle --> Transforming: 1-finger drag (Active modeling/transform tool)
    Idle --> CameraTwoFinger: 2+ finger move/pinch
    Idle --> PickingOrLoupe: 1-finger down on geometry
    PickingOrLoupe --> RadialMenu: Long-press without drag (empty or selection)
    PickingOrLoupe --> MagnifierLoupe: Hold & slight slide in edit mode
    PickingOrLoupe --> Idle: Tap release (select/toggle element)
    Idle --> UndoRedo: 2-finger tap (Undo) / 3-finger tap (Redo)
    Transforming --> Idle: Release (commit delta + haptic)
    RadialMenu --> ActiveTool: Swipe/release on slice
```

---

## 3. Repository Structure

- `engine/` — Pure **C++20** geometry kernel, completely decoupled from Android so unit tests compile and run natively via CMake/CTest.
  - `math.hpp`: `Vec2`, `Vec3`, `Vec4`, `Mat4`, `Quat`, `Ray`, `AABB`, projection & snapping math.
  - `mesh.hpp/.cpp`: BMesh-inspired quad & n-gon indexed topology (`Vertex`, `Edge`, `Face`, `MaterialSlot`) with half-edge/adjacency queries, normals, triangulation (ear-clipping for concave n-gons + fan for convex), and topological validation.
  - `primitives.hpp/.cpp`: Cube, Plane, Sphere (UV), Cylinder, Cone, Torus, Capsule/Prism.
  - `ops.hpp/.cpp`: Extrude (faces along average normal / edges / vertices), Inset faces, Bevel (edges/vertices/faces with segments & profile), Loop Cut (quad-ring edge split with slide factor), Catmull-Clark Subdivision, Bridge edge loops, Merge vertices, Delete faces/edges/verts, Duplicate selection, Transform (translate/rotate/scale with axis lock & snapping), Edge loop & ring selection.
  - `modifiers.hpp/.cpp`: Ordered non-destructive modifier evaluator:
    1. `Mirror` (X/Y/Z axes, merge threshold, clipping)
    2. `Array` (count, linear offset, rotational offset)
    3. `Bevel` (angle threshold or all edges, width, segments)
    4. `Boolean` (Union / Subtract / Intersect via CSG BSP/manifold triangle fallback preserving clean watertight output)
    5. `Subdivision` (Catmull-Clark levels 1–3)
  - `scene.hpp/.cpp`: Multi-object scene graph (parenting, world/local transforms, hide/lock, duplicate, merge/join, material palette).
  - `history.hpp/.cpp`: Compact snapshot/delta ring buffer (`128` steps max), binary serialization for crash-safe persistence.
  - `picking.hpp/.cpp`: Ray-triangle, ray-edge, ray-vertex magnetic screen-space picking & snapping.
  - `io.hpp/.cpp`: Native `.tmesh` binary format (with CRC/magic/version header), **OBJ + MTL** import & export, **glTF 2.0 / GLB** binary export & import (positions, normals, PBR material swatches, multi-node hierarchy).
- `app/src/main/cpp/` — Android NDK layer:
  - `renderer.hpp/.cpp`: OpenGL ES 3.2 renderer (PBR metallic-roughness shader, MatCap studio clay shader, screen-space edge/wireframe overlay, X-Ray pass, GPU ID-picking framebuffer, infinite ground grid, symmetry plane, selection highlight, 3D axis gizmo).
  - `native_bridge.cpp`: Thread-safe JNI interface between Kotlin `NativeEngine` and the C++ `Scene` + `History` + `Renderer`.
- `app/src/main/java/com/sazeri/thumbmesh/` — Kotlin + Jetpack Compose UI:
  - `core/`: `NativeEngine`, `Models`, `GestureController`, `ProjectRepository`.
  - `gl/`: `ViewportView` (`GLSurfaceView` with GLES 3.2 context + throttled loupe region sampling).
  - `ui/`: `GalleryScreen`, `EditorScreen`, `TopBar`, `ModifierPills`, `BottomToolDock`, `RadialPieMenu`, `NumericPill`, `MagnifierLoupe`, `OutlinerSheet`, `MaterialSheet`, `AxisRulerHud`.

---

## 4. OpenGL ES 3.2 Render Pipeline

1. **Clear & Sky Gradient Pass** — Subtle studio dark radial gradient.
2. **Ground Grid & Axis Lines Pass** — Fading anti-aliased multi-scale meter grid (X red, Z blue, Y green vertical axis) + active Mirror symmetry plane tint.
3. **Opaque Surface Pass** — Renders either:
   - **PBR Swatch** (GGX metallic-roughness + 3-point key/fill/rim lighting + hemisphere ambient)
   - **MatCap Clay** (analytical studio matcap normal-to-UV shading for clear curvature inspection)
   - **X-Ray** (semi-transparent depth-blended pass to see interior verts/backfaces)
   - Backfaces optionally tinted warm coral when backface highlight is enabled.
4. **Wireframe / Topology Overlay Pass** — Crisp quad/n-gon interior edges (NOT triangulated diagonals!) drawn with depth bias so clean game-asset topology always pops.
5. **Selection Highlight Pass** — Selected faces tinted luminous cyan/amber, selected edges rendered thick, selected vertices rendered as crisp circular point sprites.
6. **Offscreen Picking FBO Pass (on demand)** — Encodes `(objectIndex << 16 | elementId)` into RGBA8 texture for fast touch picking & magnifier sampling.

---

## 5. Binary Project Format (`.tmesh`)

| Field | Size | Notes |
|---|---|---|
| Magic | 4 bytes | `"TMSH"` |
| Version | `uint32` | `1` |
| Scene Material Count + Entries | var | Name, `baseColor[4]`, `metallic`, `roughness` |
| Object Count + Entries | var | ID, name, parentID, TRS transform, visibility/lock flags, modifier list, vertex/face/material-index buffers |
| History Stack (optional sidecar `.tmesh.hist`) | var | Delta/snapshot records so Undo/Redo survives app restarts |

---

## 6. Milestones & Verification

- **M1**: Environment setup, `engine/` C++20 BMesh core, primitives, scene, history, and host CTest suite.
- **M2**: OpenGL ES 3.2 renderer + JNI bridge + Compose shell + smart camera + primitive spawning.
- **M3**: Magnetic picking + loupe + drag-anywhere transform + numeric pill + snapping + haptics.
- **M4**: Extrude, Inset, Bevel, Loop Cut, Sub-D, Merge, Bridge, Delete, Radial Pie Menu, 2/3-finger Undo/Redo.
- **M5**: Non-destructive modifier pills (Mirror, Array, Bevel, Boolean, Sub-D), Outliner, PBR swatches, local gallery, glTF/GLB & OBJ/MTL I/O, full APK build & unit tests.
