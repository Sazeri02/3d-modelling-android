# Production audit follow-up

The audit baseline is [9bd2027](https://github.com/Sazeri02/3d-modelling-android/tree/9bd2027eed4a32f23f3271ed2b7b0ff44d55f300). Each row below retains the original identifier and severity. The findings describe the baseline. The last column describes the changed behavior and the evidence or remaining work.

| Result | All findings | Original P0 | Meaning |
| --- | ---: | ---: | --- |
| Verified | 84 | 12 | The audited example passed a regression, an independent probe or a direct verification of the requested change. |
| Guarded | 3 | 0 | An unsupported action is refused, or the product explicitly limits what it claims. |
| Partial | 4 | 0 | Changes reduce the problem. Additional implementation, specific device coverage or operational sign-off remains. |

This is an engineering assessment. Production approval still depends on the [release checklist](RELEASE.md). A successful fixture does not establish correctness for all models. In particular, the editor makes no guarantee of printable solids or universal asset interchange.

## Reproducing the checks

* [Document and hierarchy regressions](../engine/tests/document_regressions.cpp), [topology sweep](../engine/tests/topology_sweep.cpp), [surface inspection](../engine/tests/surface_regressions.cpp), [selection and performance](../engine/tests/picking_regressions.cpp) and [interchange fixtures](../engine/tests/exchange_regressions.cpp) run through CTest alongside the original engine suite.
* [JVM interaction tests](../app/src/test/java/com/sazeri/thumbmesh/InteractionRegressionTest.kt), [Android document tests](../app/src/androidTest/java/com/sazeri/thumbmesh/DocumentTest.kt) and [EGL and JNI tests](../app/src/androidTest/java/com/sazeri/thumbmesh/GraphicsTest.kt) exercise the application boundary.
* [CI](../.github/workflows/quality.yml) runs the [host](../tools/host_gate.sh), [Android](../tools/android_gate.sh), [device](../tools/device_gate.sh) and [16 KB loader](../tools/check_loader.sh) gates. See the [README](../README.md) for commands. The original audit's host JNI, Blender, GL readback, Trimesh and timing probes are supplemental observations from the follow-up run.
* Across the counted topology groups there were 29,931 attempts, 1,780 deliberate refusals and zero flagged accepted outputs. The sweep checks directed incidence, vertex links, triangle degeneracy and known volumes where supplied. It does not detect all intersections.

## Project integrity

| ID | Priority | Original finding | Result | Change, evidence and limits |
| --- | --- | --- | --- | --- |
| D01 | P0 | A successful save can be impossible to reopen | Verified | Reader preflight and shared bounds. A 1,025-corner polygon and 129 modifiers reopen. An invalid replacement preserves the prior file. Native document suite. |
| D02 | P0 | A failed startup load leaves autosave pointed at the failed file | Verified | The repository binds a file only on successful load. A failed target refuses saves and its bytes remain intact. Android DocumentTest. Full startup recovery needs upgrade testing. |
| D03 | P0 | Long titles can hide a project or make two saves share one path | Verified | UUID keys, display titles read from the file and legacy discovery. Two identical long Unicode names survive creation, reload and rename. DocumentTest. |
| D04 | P0 | Autosave misses ordinary edits and can persist an unconfirmed preview | Verified | Revision-based autosave and pause handling. Preview saves serialize the committed mesh. The Android and native tests recover six faces from a ten-face preview and persist material edits. |
| D05 | P0 | A stale history file makes Undo and Redo lose the newest state | Verified | Scene and undo cursor share a checksummed container. The document suite discards stale legacy history, preserves the newest scene and verifies redo after reopening an undone state. |
| D06 | P1 | Several visible edits have no undo checkpoint | Verified | Checkpoints cover modifier parameters, material, flags, pivot and orientation edits. Host JNI and Android tests exercise parameter, material and pivot undo. Selection alone is not a history step. |
| D07 | P1 | The 32 MiB history budget is a soft target and restore limits disagree | Verified | Compressed snapshots and labels obey the byte and count budgets. A 20-step large mesh probe retained nine entries totaling 31,662,335 bytes. Oversized snapshots can leave no undo. |
| D08 | P1 | Gallery actions can delete work immediately or bring it back unexpectedly | Verified | Trash replaces immediate deletion. The current binding is cleared. Device tests check refusal of subsequent saves, restore, duplication and rename. No automatic trash expiry. |
| D09 | P1 | The atomic-write claim does not cover power loss or fallback replacement | Verified | The durability test injects short writes, EINTR, full disk, file sync, rename and directory sync errors. Retryable writes succeed. Earlier failures preserve the original. Directory sync failure reports uncertainty after publishing a complete replacement. Physical power loss remains a release test. |
| D10 | P1 | Project identity can change while an import or gallery action is running | Verified | Capture the project key and owner before import. DocumentTest rejects delayed callbacks after a project switch and after recreating the owner with the same name. A real cloud picker and slow network remain device checks. |

## Modeling and solid geometry

| ID | Priority | Original finding | Result | Change, evidence and limits |
| --- | --- | --- | --- | --- |
| G01 | P0 | Booleans can return the right volume with open topology | Verified | Manifold Boolean backend. All 2,184 grid cases passed topology and analytic volume. Trimesh independently confirmed closed winding on the three half-overlap STL outputs. |
| G02 | P0 | Loop Cut opens closed models where the quad strip ends | Verified | At one, three and eight cuts, all 1,606 seeds with a neighboring quad passed per setting. All 48 cylinder seeds now work. The other 588 edges per setting had no adjacent quad. Refusals preserved the original loops and seed tags. Tests check closure, directed triangle incidence and child creases. |
| G03 | P0 | The green solid indicator can certify invalid solids | Verified | Separate topology and on-demand surface checks replace solid certification. The inspector reports intersecting or touching face pairs, inconsistent edges, split fans and wrong shell winding, and withholds estimated volume until the checks pass. The 415 surface cases include overlaps, valid and reversed cavities, invalid edits and work limits. Only the active evaluated object is tested. |
| G04 | P1 | Region extrusion produces collapsed walls on opposing selections | Verified | Each separate face region has its own direction. At +0.2 the three opposite cube face pairs each produce volume 1.4. Of 63 masks, 47 pass and 16 with an undefined direction or collapsed walls leave geometry and selection intact. Both other modes pass all 63. Invalid distances reset the preview and cannot commit. |
| G05 | P1 | Inset can invert the inner face and overlap its border | Verified | Inset limits preserve area and orientation on the audited square and 10×1 rectangle. Both inset modes passed all 63 cube masks. |
| G06 | P1 | Capping misses on-plane rings and fills holes as disks | Verified | Boundary rings participate in caps. Ten half-cuts passed topology checks and tube and torus retained their holes. See topology sweep. |
| G07 | P1 | Recalculate Outside reverses inner cavity semantics | Verified | Signed solid angles give the nesting depth for closed components. Tests cover 0.1 mm through 1,000 m blocks, cavity orientation, nested islands and a second recalculation. Intersecting closed shells refuse recalculation without a partial edit. |
| G08 | P1 | Physical measurements use local space and can change when frozen | Verified | Diagnostics use transformed triangles. A 2×3×4 m box reported 52 m² and 24 m³ before and after freezing in the JNI probe. |
| G09 | P1 | Vertex extrusion leaves a loose point with no actual connecting edge | Guarded | Refuse isolated vertex extrusion and direct the user to edges or faces. The cube remains at eight vertices. Standalone wire-edge modeling is unsupported. |
| G10 | P1 | Topology edits leave sharpness and crease data on nonexistent edges | Verified | Remap and prune edge attributes with topology changes. Stored and actual crease, sharp and selected edge counts matched in the four audited edits. Separation carries boundary attributes. |
| G11 | P1 | A small concave polygon can triangulate outside its outline | Verified | Scale-aware triangulation. The U outline retained an area ratio of 1 within 0.000001 at scales 1, 0.001 and 0.0001. |
| G12 | P1 | Some curved-surface bevels produce near-zero-area triangles | Verified | A bevel ending at a high-valence vertex now connects the remaining faces directly to the bevel profile. All 2,194 single-edge cases and 16,380 cube edge sets passed. A separate 11,496-case check covered all sphere, capsule, torus and icosphere edges at one through six segments with no surface contacts. Width and local feature size can still limit a bevel. |
| G13 | P1 | Filling a hole often faces the new surface inward | Verified | Fill follows the neighboring boundary winding. All 1,190 single-face deletions and fills passed the directed-edge sweep. |
| G14 | P1 | Bridge can reverse the sides of a closed connector | Verified | Bridge orients both ends. All 36 combinations of axes, direction, segment count and selection insertion order passed. |
| G15 | P1 | The default Mirror can erase everything on the negative side | Verified | Mirror preserves a part entirely on either side. Copies at offsets +1 and −1 both produced twelve faces and volume two in the repair probe. |
| G16 | P1 | A 0.40 m extrusion has no stable physical length | Verified | Extrusion runs in physical space. At scales 0.01, 0.1 and 2 the measured STL spans were 410, 500 and 2,400 mm. Each added exactly 400 mm. |
| G17 | P1 | Weld silently expands its scope and can remove the entire part | Verified | Selected and All use one world-space grid. Preview shows sample pairs and vertex, face, corner and edge tag reductions. Empty results are refused. Tests cover 400 reference comparisons, UV seams, 10 mm parts, stale previews, reload, Undo and Redo. Review the preview because an entire disconnected part can still collapse. |

## Scene graph and transforms

| ID | Priority | Original finding | Result | Change, evidence and limits |
| --- | --- | --- | --- | --- |
| S01 | P0 | A Boolean chain can export stale geometry and change upon reopen | Verified | Transitive invalidation follows parent and Boolean dependencies. A minus (B minus C) changed from 0.75 to 0.25 and stayed at 0.25 after reload. |
| S02 | P1 | Mutual Boolean dependencies change output with evaluation order | Verified | Selecting a cutter or enabling a link rejects cycles. Opening a circular stack identifies the affected object and step, blocks Apply and STL export, and permits repair by disabling a link. All 24 evaluation orders of the four-object fixture passed. A separate check against transitive closure matched all 65,536 candidate links. The JNI probe exercised refusal, Undo, Redo, reopening and baking the repaired model. |
| S03 | P1 | Freeze, origin changes and parent deletion move other parts | Verified | Plan compensating child transforms before mutating parents. Freeze, origin and deletion preserve child coordinates. Merging refuses a locked child without changing either source. Native document suite. |
| S04 | P1 | Keep-world parenting can distort a mesh | Guarded | Keep-world parenting checks whether the matrix can be represented as local TRS. The shear fixture is refused without changing the unit cube. Across 96 parenting attempts, 79 succeeded and 17 declined. The maximum change at any cube corner was under 0.0004 mm. |
| S05 | P1 | World-axis scale follows local axes and the object pivot is ignored | Verified | Transform in the requested basis around the chosen pivot. World X doubled the X dimension and a 90° world-origin rotation took (2,0,0) to (0,0,−2). Unsupported shear is refused. |
| S06 | P1 | Freeze changes the result of a live modifier stack | Guarded | Freeze and origin changes refuse live stacks. The evaluated array stayed 7.6 units wide. Apply the stack explicitly first. Tested all nine modifier types with Freeze and four origin modes. All refusals preserved evaluated world positions and face loops. |
| S07 | P1 | Apply silently consumes disabled or unresolved modifiers | Verified | Apply lists the exact steps to bake. Disabled entries or missing Boolean targets block confirmation. The editor rechecks the plan against the current object and revision. Tests verify refusal, a two-step bake with a later step retained, save, reload, Undo and Redo. |
| S08 | P1 | Locked objects are still mutable through the outliner and modifiers | Verified | Lock checks protect geometry, transforms, stack and hierarchy edits. Android and native tests reject deletion, modifier addition and edits that would move a locked child. |
| S09 | P2 | A depth of 65 defeats hierarchy evaluation and cycle checks | Verified | Parent traversal is bounded by the actual graph. A depth-65 chain resolves correctly, rejects an ancestor cycle and fails save preflight for a cyclic fixture. |
| S10 | P2 | A new document retains unsupported state from the previous project | Verified | New projects reset document modes. The host JNI probe returned face selection and world orientation. Android pivot tests cover reset, save, undo and redo. |

## Asset exchange and surface quality

| ID | Priority | Original finding | Result | Change, evidence and limits |
| --- | --- | --- | --- | --- |
| X01 | P1 | Three starter models fail Khronos glTF validation | Verified | Khronos validation passed all four templates from host JNI and the Android GL tests. Zero errors and warnings. Informational unused-resource messages are allowed. |
| X02 | P1 | Hiding a parent distorts a visible child on GLB export | Verified | Export includes transform-only ancestors. Hidden-parent corner displacement was under 0.000002 in the reimport probe. The exchange suite also checks preserved grouping. |
| X03 | P1 | Valid glTF primitive modes can lose or invent triangles | Verified | The exchange suite checks strip and fan area and winding. Unsupported lines leave the serialized scene unchanged for replace and append. |
| X04 | P1 | The default glTF scene is ignored and grouping nodes disappear | Verified | Import traverses the default scene and retains group transforms. The packed fixture excludes an unused node and yields child world position (3,3,4). |
| X05 | P1 | Standard packed UVs and default PBR factors import incorrectly | Verified | Packed normalized UVs expand to a full triangle. The exchange fixture checks default white color, metallic 1 and roughness 1. |
| X06 | P1 | UV seams and authored normals disappear during import | Verified | Preserve per-corner normals and UVs. The OBJ fixture retains four positions, six split vertices and three tilted normals. Reflection tests cover tangent handedness. |
| X07 | P1 | Automatic UVs collapse on the stock models and newly created faces | Verified | Automatic projections avoid collapsed UVs in the audited cube, spherical sphere, inset and extruded plane. These checks do not test optimal packing or texel density. |
| X08 | P1 | Android stages only one file and failed import can still change the scene | Verified | Stage sibling files together and parse into a candidate. An Android FileProvider test rejects an OBJ missing its MTL and then loads both. Nested folders and external images remain limited. |
| X09 | P1 | Export success can mean no geometry or a missing material file | Verified | Empty exports and unwritable MTL destinations fail. Native tests block the actual MTL destination because unique temporary paths supersede the old fixed temporary path. |
| X10 | P1 | A reflected OBJ is inside out | Verified | Inverse-transpose normals and corrected face winding. The reflected OBJ round trip has positive signed volume. Native document test. |
| X11 | P1 | Sharp-edge smoothing leaks across a blocked fan | Verified | Sharp fans bound normal averaging. The barrier probe returned exactly (0,0,1) on the isolated face. |
| X12 | P1 | A textured prop loses its embedded image and UV seams | Verified | Embedded base color data, UV seams and authored tangents survive the static Blender fixture. One image, 14 position–UV pairs and four seam positions remained. Texture preview and UV authoring are outside this round-trip fix. |
| X13 | P1 | A 20 mm design can reach a slicer as 0.02 mm | Verified | STL converts metres to millimetres and back. The binary test reads ±10 on a 20 mm part and a 0.020 m import. Confirm units with the intended slicer. |
| X14 | P1 | A supplementary Unicode character broke GLB JSON through host JNI | Verified | Standard UTF-8 at JNI and escaped summary fields. Android retrieved a title containing a separator and supplementary Unicode. All device templates with emoji names passed validation. |

## Selection, gestures and precision

| ID | Priority | Original finding | Result | Change, evidence and limits |
| --- | --- | --- | --- | --- |
| I01 | P1 | Visible picking selects obscured geometry or a face across a hole | Verified | Picking uses evaluated occluders. The picking suite verifies a front cube, hidden rear elements and an actual Boolean hole. A ray through the hole misses both faces and objects. |
| I02 | P1 | Missing a vertex or edge silently changes face selection | Verified | Vertex and edge misses stay misses. Center-of-cube tests cover both requested domains. |
| I03 | P1 | Box selection ignores visibility and object-selection actions | Verified | Native box selection checks visibility, depth and selection actions. A front-facing cube yields four visible vertices versus eight through the mesh. The Android bridge uses the shading mode for occlusion. Single active object semantics remain. |
| I04 | P1 | A short pan can undo a modeling step | Verified | Cumulative two-pointer motion suppresses undo. The JVM regression replays twelve two-pixel pan increments. |
| I05 | P1 | Android gesture cancellation commits through the normal release path | Verified | Android cancellation clears overlays and dispatches rollback. Kotlin tests check that a canceled drag cannot emit commit on release. Native tests check baseline restoration. |
| I06 | P2 | Stationary holds and short drags can do nothing | Verified | A scheduled hold and release fallback handle stationary contact. The first transform update includes its full displacement. Gesture regression tests cover a 500 ms hold and one-move drag. |
| I07 | P1 | An identical extrusion drag has different results at different event rates | Verified | Drag updates derive from the gesture baseline. Replays with 1, 5, 20 and 100 events reach the same snapped extrusion. |
| I08 | P1 | Numeric transform inputs and displayed values have conflicting meanings | Verified | Inspector fields set absolute TRS. Transform inputs are operation deltas or factors. Device tests verify scaling by two and a YZ displacement with X unchanged. |
| I09 | P1 | Gizmo movement does not follow its visible geometry | Verified | Projected axes and ray-plane intersections drive movement. Host JNI tests show signed displacement, rotation and scale changes in perspective and orthographic views. Added world grid and other-object vertex, edge and midpoint targets with native regression checks. |
| I10 | P1 | A canceled extrusion can return when redoing a modifier | Verified | Checkpoints ignore active previews and conflicting stack changes are refused. Android tests attempt to add a modifier during extrusion and verify that reopening restores the baseline. |
| I11 | P1 | Mode switching leaves hidden selections available for destructive commands | Verified | Mode changes clear stale element selections. Object extrusion is refused. JNI probes switch from a full vertex selection to faces and back with no hidden elements left. |

## Viewport and renderer

| ID | Priority | Original finding | Result | Change, evidence and limits |
| --- | --- | --- | --- | --- |
| V01 | P1 | The 2.6× loupe makes targets smaller | Verified | Software GLES readback measured a 36-pixel target at 94 pixels under the loupe, a ratio of 2.61. |
| V02 | P1 | Frame can crop even a single cube on a phone | Verified | Framing uses aspect ratio and model extent. Host projection checks found zero of eight corners clipped on 1, 10 and 100 unit cubes in portrait. |
| V03 | P2 | Top and bottom are tilted and preset timing depends on frame rate | Verified | Presets reach vertical orientations. The measured top forward Z was below 0.000001. Interpolation now uses elapsed seconds. Physical display timing remains to be profiled. |
| V04 | P1 | An open or import can leave an old viewport under a new summary | Verified | Scene transitions invalidate caches and request fresh renders. Android graphics tests draw four different templates in each of two contexts. Cold-start and restart captures include the cube. |
| V05 | P1 | Shader failure has no user-facing recovery and two fades are undefined | Verified | Expose retry and error controls and use defined fade functions. The Mesa test forces a shader compile failure, verifies cleanup of partial programs, retries and checks GL errors on subsequent draws. |
| V06 | P2 | Grid and overlay controls do not fully describe the picture | Verified | Grid spacing follows snap settings. Wire and backface controls describe overlays. The GL probe exercised all seven display modes with no GL errors. Device-specific visual review remains. |

## Responsiveness and resource use

| ID | Priority | Original finding | Result | Change, evidence and limits |
| --- | --- | --- | --- | --- |
| P01 | P0 | A visible edge pick can occupy the editor for seconds | Verified | The 65,536-face host benchmark recorded 3.84 ms median CPU time over seven warm visible-edge picks, down from about 25 seconds. A separate cold run took 276 ms. Physical-device budgets remain separate. |
| P02 | P1 | Object motion rebuilds and uploads mesh data | Verified | Object motion reuses local geometry. A 128×128 grid drag in object mode issued zero static buffer uploads. A change of edit mode can still rebuild buffers. |
| P03 | P1 | Changing one material or display mode invalidates unrelated objects | Verified | Material hashes track used slots. Editing an unused material, orbiting and changing shading modes produced no static uploads in the GL trace. |
| P04 | P1 | A tiny project can expand to a large working set without warning | Verified | Reserve base meshes and share projected capacity across enabled stacks. Cold reopen and evaluation order tests cover refusals and recovery. An Android 32 MiB test restores 38,400 triangles after removing a competing object. This caps estimated modifier growth. Measure actual combined memory on physical devices. |
| P05 | P1 | Continuous modeling and slider previews rebuild too much work | Verified | Coalesce 120 inputs with ordered commit and cancel. Reuse cap and wall topology during face extrusion. All 360 updates matched fresh operations. Median host CPU time on a 16,384-face grid fell from 9.33 to 1.98 ms for that step. Other tools can still rebuild geometry. |
| P06 | P1 | The main thread waits for native evaluation and directory scans | Verified | Move summary and directory work off the UI thread. Cache diagnostics by object, evaluation and transform. Android tests check dimensions after preview, cancellation, undo and reload. Sustained frame timing needs physical devices. |
| P07 | P1 | Saving can block rendering and lifecycle transitions | Verified | Pause schedules IO. Repeated saves skip identical revisions. Normal checkpoints retain immutable compressed history and decompress and write outside the scene lock. Tests cover preview saves and previous generations. Undo, rename and oversized snapshots still require fresh capture under lock. |

## Android workflow and usability

| ID | Priority | Original finding | Result | Change, evidence and limits |
| --- | --- | --- | --- | --- |
| U01 | P1 | On a short screen the gallery leaves almost no room for projects | Verified | A single scrolling gallery contains the header, templates and projects. A short landscape window no longer reserves fixed header height above a separate list. Tested on the API 28 emulator. |
| U02 | P1 | Large text causes labels to break and controls to overlap | Verified | Scrollable rows, growing labels and a separate compact Views panel address the audited wrap and overlap. Tested 1.5× and 2× layouts and Arabic resources at 320 dp. Long project titles may truncate. Split-window and additional languages still need visual coverage. |
| U03 | P1 | Critical controls lack a reliable accessible interaction path | Partial | The viewport exposes named selection actions and a separate Cancel action during previews. Labels identify the 21 editor sliders. The 320 dp, double-font, Arabic accessibility test activates Bridge, changes bevel segments, invokes separate 48 dp Confirm and Cancel targets and selects a named material color. On Android 9, Clear left the viewport reporting a selected face with zero selected. Scene changes now invalidate the single-element description. The regression covers clearing, selecting all, stepping again and preserving the label during mouse zoom. Test TalkBack, Switch Access and focus traversal on hardware. |
| U04 | P1 | Back navigation and state restoration can abandon an active edit | Verified | Route Back through previews, sheets, gallery and editor. Save the project key and tool state. Emulator tests exercised editor to gallery and back, rotation, font changes and a cold restart. Unconfirmed edits are discarded on process loss. A live provider during task eviction remains a release check. |
| U05 | P1 | Editable projects have no explicit portable backup or restore workflow | Verified | Gallery backup writes a standalone file and restore creates a different ID. Android FileProvider tests verify undo and redo after restoring an imported mesh. |
| U06 | P1 | Some failed operations still announce success | Verified | Failed edits no longer announce success for apply, material assignment, freeze, join and deletion. A locked-target test checks refusal and unchanged history. Share reports handoff only. Some commands still return a Boolean without a detailed reason. |
| U07 | P2 | Precision work is hard to inspect and repeat | Verified | Editable numeric TRS, world dimensions, pivot point, frame all, bridge segments, Poke offset and XYZ bisect controls. Device tests verify numeric changes and pivot history. Reopening a modal value preserves submillimetre precision. The modifier stores a 0.3 mm bevel without silently raising it to 5 mm. Arbitrary cutting planes and a full repeat-last system are outside this change. |
| U08 | P2 | Device input and localization support stop at the basic touch workflow | Partial | The editor, mesh tools, inspector, file and recovery prompts, standard history labels and diagnostics controls use matching English and Arabic resources. The language setting is available from API 33. Regression tests cover Arabic millimetres, comma decimals, cancelled exact input and underflow. Emulator checks cover keyboard selection, mouse zoom and distinct finger, stylus and mouse radii. An external Android 9 release probe verified both 25 mm entry formats in Inspector, keyboard undo and redo, face stepping and Tab followed by Enter to activate Move. Physical input testing remains. |

## Distribution, testing and maintainability

| ID | Priority | Original finding | Result | Change, evidence and limits |
| --- | --- | --- | --- | --- |
| R01 | P0 | The release native library fails a 16 KB loader test | Verified | Flexible NDK page sizes enabled. Both ABIs passed APK and AAB segment checks. The release library loaded on a verified 16,384-byte API 35 x86_64 emulator. Physical ARM and Play splits remain release checks. |
| R02 | P0 | API 35 misses the Google Play phone submission target | Verified | Compile and target SDK 36. The built release manifest was checked with aapt. Confirm current Play policy and API 36 behavior before submission. |
| R03 | P1 | The current green tests miss essential correctness criteria | Verified | Native suites assert winding, vertex fans, degeneracy, analytic volume, rejected-operation limits, hierarchy, selection, attributes, export and durable history. Blender, Khronos and Trimesh supply independent observations. |
| R04 | P1 | There is no checked-in end-to-end release gate | Verified | GitHub Actions runs native, sanitizer, Android, package, asset and emulator jobs. All three jobs passed on the initial corrected workflow. Require success on the exact candidate and configure branch protection separately. |
| R05 | P1 | Release operations and recovery support are not demonstrated | Partial | The release gate matches APK and bundle binaries to native symbol IDs and rejects mixed artifacts. An in-place debug 2.0 to 2.1 upgrade retained the original. A higher-code debug recovery rehearsal retained all four inputs and recovered undo, redo, GLB and STL. The optional diagnostic preview contains aggregate counts. Owner signing, Play recovery tests and production monitoring remain. |
| R06 | P2 | The JNI and UI boundary is difficult to evolve safely | Verified | Versioned escaped summaries, standard UTF-8 and the contract checker cover 111 JNI signatures and eleven enum mappings. Android integration checks both ends. A generated typed interface would further reduce manual maintenance. |
| R07 | P2 | The README overstates tested behavior and the default sanitizer command | Verified | Replaced the old README and architecture notes. The sanitizer profile requires an explicit CMake flag. Build instructions distinguish debug instrumentation, unsigned artifacts and release gates. |
| R08 | P2 | Distribution notices and dependency provenance need an explicit check | Partial | Generate a CycloneDX 1.5 runtime inventory for 57 unique JVM artifacts from 58 resolved entries, the vendored Manifold core and both libc++ ABIs. Check hashes and bundled notices. R8 removes unused icon code. The release gate checks DEX parity and the packaged native method signatures. Project licensing, final license review and distribution approval remain owner decisions. |
