# ThumbMesh Studio

ThumbMesh is an Android polygon editor with a Kotlin and Compose interface, a C++20 mesh engine and an OpenGL ES 3 viewport. This branch is a release candidate under evaluation. The [audit tracker](docs/AUDIT_STATUS.md) records evidence and remaining work for all 91 findings. Follow the [release checklist](docs/RELEASE.md) before distributing a build.

## Start a project

Open a template or create a project in the gallery. Pick an object, vertex, edge or face in the lower toolbar. Drag to orbit, use two fingers to pan and zoom, and hold on a vertex or edge for the magnifier. A two-finger tap undoes an edit and a three-finger tap redoes it. Use the check mark to commit a modeling preview. Back cancels a preview before leaving the editor.

Scroll the toolbar for framing, pivot controls and shortcuts. In short windows, tap **Views** in the dock for snapping and camera controls. On narrow screens, the file menu also contains shading and wireframe controls. In the object inspector, enter position in metres, rotation in degrees and dimensionless scale. World dimensions show the evaluated bounding box. When changing parents, the editor checks the world positions of the object's bounding box corners and those of its descendants. It refuses changes that move a corner by more than 0.01 mm or require shear beyond the local translation, rotation and scale fields. Check the result before deleting a Boolean operand.

For **Extrude**, select faces or edges. Separate face regions follow their own normal directions. A distance of zero cancels the preview geometry. Enter a nonzero distance to resume, or cancel the tool. A region without a usable direction or with a boundary edge parallel to the extrusion path can be refused.

For **Loop Cut**, select an edge bordering a quad. The cut follows the strip and inserts matching vertices in any end cap. Edges bordered only by triangles or other non-quad faces have no quad strip to cut.

Use **Tools → Deform → Weld** to join nearby vertices. Start in vertex mode and select at least two vertices, or deliberately choose **All vertices of the active mesh**. Preview uses world distance on the base mesh. It lists sample source and destination indices and how many vertices, corners, faces, sharp marks and creases would disappear. Check the counts before applying. A weld that removes every face is blocked. Smaller disconnected parts can still disappear. Use Undo to restore the original mesh.

Enter lengths in metres or add `cm` or `mm`. Rotation accepts degrees and `rad`. Scale and fractional controls accept percentages. Numeric fields recognize decimal commas and Arabic digits. On Android 13 and later, choose English or Arabic in the system language settings for ThumbMesh. Earlier releases follow the device language. The numeric editor also accepts Arabic unit names such as `مم`, `سم`, `درجة` and `راديان`. Changing languages preserves saved names and custom history labels. At large font scales, scroll the tool rows to reach later controls. Long press opens a list when radial labels would overlap.

Use **Move snap** in the scrolling toolbar to switch between increments, a fixed world grid and features of other visible objects. A vertex, midpoint or edge target must be reachable under the active axis constraint. The live readout identifies the acquired target. The Snap control toggles snapping. Precise numeric entry bypasses snapping.

Drag with the middle mouse button to orbit, hold Shift when starting the drag to pan, and scroll the wheel to zoom. These controls work while an editing tool is active. Press Esc to stop a camera drag without cancelling the active tool. Use the primary button to pick and edit. A pen or mouse uses a smaller picking radius than a finger. With viewport focus, use the arrow keys to step through elements, F to frame the active object, Ctrl+A to select all, Ctrl+Z to undo, Ctrl+Shift+Z to redo and Esc to cancel. Activate the viewport with accessibility services to advance the selection.

In vertex, edge or face mode, hold **Shift** and press **Left** or **Right** to add one more element. Accessibility services can use **Add previous element to selection** and **Add next element to selection**. Both follow element numbers, skip selected entries and wrap around. The viewport announces the new element and selection count. Plain arrows return to a single element. These actions are unavailable during a preview.

**Apply** in a modifier inspector lists every step that will become part of the base mesh. Resolve disabled modifiers or missing Boolean targets first. Steps following the chosen modifier stay editable. Undo restores the original stack.

**Freeze rotation and scale** and the three origin commands in **Scene → Inspector** show the entire modifier stack before changing an object with live modifiers. Check each step and choose **Apply** to keep the visible mesh and remove the stack, or **Cancel** to leave the object editable. One Undo restores the stack and transform together. A disabled or failed step blocks the operation. The editor also refuses the edit if it cannot preserve child transforms, the 0.01 mm world-space tolerance, or the undo snapshot.

## Protect your work

* Use an editable `.tmesh` backup for another device. In the gallery choose **Back up**, then select a destination. Restore imports a separate copy. Trash is private to this app. App removal can delete projects, previous saves and trash.
* Autosave follows committed changes after a short delay. A live preview is excluded. Save before leaving or sharing important work. A process killed before a successful write can lose recent edits.
* Current documents include history and a checksum. Retain original copies before upgrading. Earlier app versions cannot read the new format. Legacy stale history may be discarded when it does not match the saved scene. A failed open offers recovery from the previous local save when available.
* For a deeper check, select one object and open **Scene → Inspector → Check surface**. The report checks the evaluated mesh, including its modifier stack. It reports one problem at a time. Face numbers refer to the evaluated geometry and can change after an edit. Recheck after making corrections.
* An open boundary can be intentional. For incorrect winding, try **Recalculate Outside**. For intersecting faces, inspect the reported pair and adjust the geometry. Repair cleans the base mesh and can refuse an ambiguous case. If modifiers are active, back up before removing or applying them.
* The inspection is limited to 65,536 triangles per object, with additional limits on complex polygons, shell counts and intersection work. An incomplete result does not validate the object. The volume estimate appears after the check passes. Separate objects, wall thickness, print tolerances and fit require independent verification.

A modifier budget warning means the viewport is showing an incomplete result. Reduce array counts or subdivision levels, or disable an expensive stack. Save a project copy before applying changes. Blocked stacks can be reopened and adjusted. Hidden Boolean operands still need memory.

## Save a diagnostic report

Open **File and viewport → Diagnostic report** in the editor. Review the text and select **Save** to choose a destination in the Android document picker. The app sends nothing automatically. A cloud storage destination follows the provider’s sync settings.

The report includes the app build number, Android API level, supported processor architecture, page size, memory class and the number of save, load and export requests and failures since the process started. Duplicate saves and rejected requests count. It excludes names, file paths, device identifiers, project contents and log text. A successful export request only reports that a file was generated.

## Exchange

Use **Append** and select the model and its sibling files together. Keep source assets. This editor targets static polygonal meshes.

| Format | Behavior and limits |
| --- | --- |
| GLB / glTF | Import triangle meshes, strips and fans. Select external binary buffers alongside the JSON. GLB output contains evaluated geometry. Imported UV seams, authored normals, tangents and embedded base color data can survive a static round trip. The viewport shades material factors. It does not display image textures. |
| OBJ | Select the OBJ and referenced MTL together. Share both output files. Materials and UVs are a subset of the full format. |
| STL | Import and export assume millimetres. A 0.020 m cube spans 20 STL units. Verify the slicer's units. STL carries no editable stack or hierarchy. |

There is no general preservation guarantee for rigs, animation, multiple UV sets, compressed meshes, material extensions, external image libraries, nested companion paths or arbitrary topology edits. Use another tool for UV unwrapping, packing and texture authoring.

## Build

Use JDK 17, Android SDK platform 36, Build Tools 35.0.0, NDK 27.2.12479018 and SDK CMake 3.22.1. Set `ANDROID_HOME` or configure the SDK in Android Studio. The wrapper selects Gradle 8.11.1. Devices need API 26+, OpenGL ES 3 and either arm64-v8a or x86_64.

```sh
./gradlew assembleDebug
./gradlew installDebug
```

## Verify

For a standalone engine build, use a C++20 compiler, CMake, Ninja and CTest.

```sh
cmake -S engine -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Release -DTHUMBMESH_BUILD_TESTS=ON
cmake --build build/native --parallel 2
ctest --test-dir build/native --output-on-failure
```

For the wider gates on Linux, use Python 3, Node, npm, adb and the Android tools above. Debug instrumentation on the host is opt-in. The Debug gate passes `-DTHUMBMESH_SANITIZE=ON` to enable ASan and UBSan with GCC or Clang.

```sh
npm install --prefix build/validator --no-save gltf-validator@2.0.0-dev.3.10
export NODE_PATH="$PWD/build/validator/node_modules"
bash tools/host_gate.sh Release
# Optional Linux test with g++, Mesa software rendering and EGL/GLES headers.
# An intentional shader error checks cleanup and retry before normal rendering.
bash tools/check_graphics.sh build/engine-Release
bash tools/host_gate.sh Debug
bash tools/android_gate.sh
# Use a fresh, disposable emulator. This runs the debug and optimized APKs.
ANDROID_SERIAL=emulator-5554 bash tools/device_gate.sh --with-release
# This separate loader check requires a 16 KB device.
ANDROID_SERIAL=emulator-5564 bash tools/check_loader.sh
```

The [architecture notes](docs/ARCHITECTURE.md) cover data ownership and limits. See [third-party notices](app/src/main/assets/licenses/THIRD_PARTY.txt), [runtime dependency hashes](docs/release-dependencies.tsv) and the [vendored Manifold source record](engine/third_party/manifold/README.md). Distribution rights for the application itself require a separate owner decision.
