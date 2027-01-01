# Editor architecture

## State and execution

`MainActivity` owns the current file identity, launches document pickers and moves between the editor and gallery. The file name is a UUID for new projects. The user-visible title is a UTF-8 document field. A gallery item is metadata, not evidence that the body can be opened.

`ProjectRepository` serializes changes to the current document, trash, backup and import. An owner token and file name guard against callbacks from a previous activity or project. A picker result is bound to the file from which it was launched. Directory scans and storage operations run on an IO dispatcher. Scene summaries are read on a background dispatcher. Older summary requests are canceled on transitions.

`ViewportView` routes gestures and editor operations to a GLSurfaceView thread. Continuous absolute previews may replace an earlier queued preview. A commit or cancel ends the batch. Escape, the accessibility Cancel action and Android touch cancellation reset the gesture classifier and dismiss the viewport overlays. Further movement or lift cannot start an edit until a new primary press. Viewport shortcuts require the documented modifier keys.

The native selection step uses element order on the active base mesh. Plain stepping replaces the selection. Extending starts from the lowest selected index, skips selected entries in the requested direction and wraps at most once. With no selection, forward starts at the first element and backward at the last. Extension checks the requested mode under the scene mutex. It returns the added index and the resulting count together so the Android accessibility label describes the same operation. A full selection stays intact. Navigation adds no undo step.

Mouse navigation captures a non-primary press before the editing gesture classifier sees it. A middle press starts an orbit. Shift at press time selects pan for the entire drag. The camera uses relative deltas, including any final motion on release. Escape stops camera movement until lift and leaves an open editing preview alone. Other non-primary presses and button combinations do not begin a selection or edit.

Playback, drawing and JNI calls still share one native scene mutex. A separate writer mutex serializes file generation. After a normal edit, a save retains immutable history entries under the scene lock and decompresses the committed checkpoint after releasing it. A new capture under lock is used after undo, redo or rename, and when history cannot retain the current state. Preflight, encoding and disk work happen outside the scene lock. Snapshot construction, imports and exports can still stall rendering on large assets. This is a single-document editor.

`NativeEngine.kt` and `native_bridge.cpp` form the JNI boundary. A versioned, escaped text summary carries document, object, selection, diagnostics, stack and material fields. `tools/verify_contract.py` compares method signatures and explicit shared enum values. Add tests for both ends when changing a field. The script does not prove that two similarly typed fields have the same meaning.

## Modeling and viewport

* `SceneObject` stores a local translation, Euler rotation and scale, a parent identifier, an editable mesh and an ordered modifier list. Parent transforms and Boolean operands participate in invalidation. Evaluated geometry, picking indices and renderer buffers are derived state.
* Local mesh data keeps polygon vertex indices, optional per-corner UVs, normals and tangents, material assignments, edge sharpness and crease weights. Rendering splits vertices as needed. Generated topology can require new mappings. Preserve the source before remeshing.
* A modal operation starts from a base snapshot. Commit accepts a valid preview and checkpoints it. Cancel restores the baseline. Saving during a session serializes the committed state. Keyboard undo and competing edits are restricted during previews.
* The serial Manifold core handles solid Boolean operations. Edge direction, boundary counts, vertex fans and triangle degeneracy contribute to mesh diagnostics. A closed topology can still overlap itself. A separate inspector action runs bounded checks against triangles of the evaluated object. It makes no print certification. A modeling operation may reject a region, bevel or cut where it cannot preserve its postconditions.
* The device memory class sets a scene-wide modifier allowance. The engine reserves base geometry for all objects, including hidden operands, before splitting the remaining space evenly between live stacks. It charges 768 bytes per estimated triangle for topology, temporary copies and upload data, with a lower bound for vertex-heavy inputs. Projections are checked before each stage and actual output counts are checked again. A stopped stack retains its parameters, reports a warning and blocks affected exports. The allowance bounds projected modifier growth. It cannot bound peak process memory from authored meshes, temporary intersections, images, history and GPU drivers.
* Demand rendering uses object-local vertex buffers and model matrices. Some display and selection transitions still rebuild data. Picking uses cached object-space triangle hierarchies, tests against evaluated surfaces and keeps element selection in the requested domain. X-ray and wireframe allow occluded selection. Object selection has one active object.

## Storage and recovery

The inspector sends the selected object ID, document revision and final modifier ID with a confirmed stack operation. The JNI bridge checks all three under the scene lock. The engine uses the evaluated mesh only if the entire stack succeeded. It keeps the authored mesh and the old placements until it can preserve the result and store both undo states. Scene serialization sorts selected edges, sharp edges and crease weights by vertex pair to keep history snapshots stable across a reload.

A version 3 TMSH container holds the byte length and contents of a scene snapshot, an encoded history and a CRC32 for accidental corruption. Current scene snapshots use version 4. Readers retain legacy snapshot support. The loader compares the sidecar cursor with the original snapshot bytes before attaching history. Comparing again after conversion to version 4 would discard valid undo or redo steps. Standalone history loads still require a matching scene on first use. The reader validates a candidate before replacing the active scene. Keep the older application and an original backup available during migration.

The engine preflights serialized snapshots with its reader. The scene ceiling is 256 MiB and the container ceiling is 290 MiB. History retention is limited to 128 entries and 32 MiB of compressed snapshots and labels. A single oversized state can prevent undo. These are serialization limits. Peak process memory can be substantially higher.

On Android and POSIX hosts, replacement uses a unique sibling temporary file, a full write loop, file sync, rename and directory sync. A failed final sync can return failure after rename. Repository saves keep a previous private generation. Before replacing a 2.0 project with a separate history file, the repository writes a self-contained backup. Only a sidecar whose cursor matches the scene is retained. Later saves copy the whole container and ignore a leftover sidecar. Recovery and portable restore create separate projects. A document provider or a share target has independent durability behavior. OBJ and MTL are separate output files. Export requires both writes, without a cross-file atomicity guarantee.

See [release checks](RELEASE.md) and [audit dispositions](AUDIT_STATUS.md).

## Surface inspection

The scene summary keeps its inexpensive topology verdict. The explicit inspector action passes the current object ID and document revision through JNI. It snapshots only vertex and face data under the scene mutex. A serialized worker builds a bounding volume hierarchy, checks triangle pairs with separating axes and excludes legal shared corners and edges. Contacts between otherwise unrelated surfaces are reported even when they only touch. Signed solid angles determine how many shells contain a sample of each component. Cavities should wind inward and nested islands outward. Recalculation of multiple closed shells uses the same test before publishing corrected face directions.

The native bridge rejects stale requests, rechecks the revision and evaluation generation after inspection, and returns one-based evaluated face numbers when available. Compose discards the result when the object or revision changes. The engine limits vertex, face, triangle, per-polygon and shell counts, traversal work, pair checks and containment work. Exceeding a limit is an incomplete inspection. All tests use finite precision. Object-to-object collision, minimum wall thickness, exported unit settings and process-specific tolerances remain separate checks.

## Welding by distance

Selected and All use the same spatial grid. The grid stores only survivors. A vertex merges into the lowest indexed survivor within the world-space tolerance. Translation cancels when comparing positions. Surviving positions retain their original local coordinates. When a weld joins different UVs, faces without corner data get explicit UVs. Multiple crease weights on the same surviving edge combine by maximum.

The Android preview works on a base mesh snapshot outside the renderer lock. Its ticket identifies one object, revision, input transform, geometry and topology versions, selection, scope and distance. Apply recalculates from that input and rechecks it under the scene lock before replacing the mesh and checkpointing. Discarded previews leave no history entry. The report counts removed elements and shows up to three source and destination pairs using one-based base mesh indices. Weld can change connectivity and does not certify the result as a solid.
