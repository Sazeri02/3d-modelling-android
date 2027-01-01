package com.sazeri.thumbmesh.core

object NativeEngine {
    init {
        System.loadLibrary("thumbmesh_native")
    }

    // Lifecycle & GL
    external fun nativeSetMemoryBudget(mib: Int)
    external fun nativeInitGL(): Boolean
    external fun nativeResize(width: Int, height: Int)
    external fun nativeRender(): Boolean
    external fun nativeReleaseGL()

    // Camera
    external fun nativeOrbit(dx: Float, dy: Float)
    external fun nativePan(dx: Float, dy: Float)
    external fun nativeZoom(scaleFactor: Float)
    external fun nativeFrameActive()
    external fun nativeFrameAll()
    external fun nativeSetViewPreset(preset: Int)
    external fun nativeToggleOrtho(): Boolean
    external fun nativeGetCameraBasis(): FloatArray

    // Viewport Settings & Gizmo
    external fun nativeSetShadingMode(mode: Int)
    external fun nativeSetViewportFlags(grid: Boolean, wire: Boolean, backfaces: Boolean)
    external fun nativeSetAxisGuide(axis: Int)
    external fun nativeSetActiveTool(tool: Int)
    external fun nativeSetMoveSnap(mode: Int)
    external fun nativeSetSnapConfig(enabled: Boolean, gridStep: Float, angleStep: Float)
    external fun nativeSetPivotPoint(x: Float, y: Float, z: Float): Boolean
    external fun nativeSetPivotMode(mode: Int)
    external fun nativeSetOrientationMode(mode: Int)
    external fun nativeSetLoupeState(active: Boolean, touchX: Float, touchY: Float, centerX: Float, centerY: Float, sizePx: Float)
    external fun nativePickGizmoHandle(xPx: Float, yPx: Float): Int

    // Selection & Picking
    external fun nativeSetSelectMode(mode: Int)
    external fun nativePickAt(xPx: Float, yPx: Float, selectAction: Int, radiusPx: Float): Boolean
    external fun nativeBoxSelect(x0: Float, y0: Float, x1: Float, y1: Float, selectAction: Int): Int
    external fun nativeSelectLoopAt(xPx: Float, yPx: Float, ring: Boolean): Boolean
    external fun nativeStepSelection(delta: Int): Int
    // Added zero-based element (-1 on no change) and new selection count.
    external fun nativeExtendSelection(delta: Int, mode: Int): IntArray
    external fun nativeSelectAll()
    external fun nativeClearSelection()
    external fun nativeInvertSelection()
    external fun nativeGrowSelection(): Boolean
    external fun nativeShrinkSelection(): Boolean
    external fun nativeSelectCoplanar(angleTolDeg: Float): Boolean
    external fun nativeSelectBoundary(): Boolean
    external fun nativeSelectSharp(angleDeg: Float): Boolean
    external fun nativeSelectNonManifold(): Boolean
    external fun nativeConvertSelection(toMode: Int): Boolean

    // Zero-Drift Interactive Modal Sessions
    external fun nativeBeginSession(opType: Int, axisLock: Int): Boolean
    external fun nativeUpdateScreenTransform(totalScreenDx: Float, totalScreenDy: Float, axisOverride: Int): String
    external fun nativeUpdateModalOp(primaryVal: Float, secondaryVal: Float, intParam: Int, flagParam: Boolean, axisLock: Int): Boolean
    external fun nativeCommitSession(): Boolean
    external fun nativeCancelSession(): Boolean

    // Undo / Redo
    external fun nativeCommitHistory(label: String)
    external fun nativeUndo(): Boolean
    external fun nativeRedo(): Boolean
    external fun nativeCanUndo(): Boolean
    external fun nativeCanRedo(): Boolean

    // Scene & Objects
    external fun nativeNewProject(name: String)
    external fun nativeNewTemplate(templateId: Int, name: String)
    external fun nativeRenameProject(name: String)
    external fun nativeAddPrimitive(type: Int): Int
    external fun nativeSelectObject(id: Int)
    external fun nativeRenameObject(id: Int, name: String): Boolean
    external fun nativeSetObjectFlags(id: Int, visible: Boolean, locked: Boolean): Boolean
    external fun nativeSetObjectTransform(
        id: Int,
        px: Float, py: Float, pz: Float,
        rx: Float, ry: Float, rz: Float,
        sx: Float, sy: Float, sz: Float
    ): Boolean
    external fun nativeSetParent(childId: Int, parentId: Int): Boolean
    external fun nativeDuplicateObject(id: Int): Int
    external fun nativeDeleteObject(id: Int): Boolean
    external fun nativeMergeObjects(primaryId: Int, secondaryId: Int): Boolean
    external fun nativeMergeWithNext(primaryId: Int): Boolean
    external fun nativeSeparateSelection(): Int
    external fun nativeSetOrigin(mode: Int): Boolean
    external fun nativeApplyTransforms(): Boolean
    external fun nativeBakeAndTransform(objectId: Int, revision: Long, lastModifierId: Int, originMode: Int): Boolean
    external fun nativeRepairMesh(): Int

    // Direct & Pro Modeling Ops
    external fun nativeTransformDelta(toolMode: Int, axisLock: Int, dx: Float, dy: Float, dz: Float): Boolean
    external fun nativeExtrude(distance: Float, axisLock: Int, extrudeMode: Int = 0): Boolean
    external fun nativeInset(thickness: Float, depth: Float = 0f, individual: Boolean = false): Boolean
    external fun nativeBevel(width: Float, segments: Int, profile: Float = 0.5f): Boolean
    external fun nativeLoopCut(slide: Float, cuts: Int = 1): Boolean
    external fun nativeSubdivide(levels: Int, simple: Boolean = false): Boolean
    external fun nativeBridgeEdges(segments: Int = 1): Boolean
    external fun nativeFillSelection(): Boolean
    external fun nativePokeFaces(offset: Float): Boolean
    external fun nativeTriangulate(): Boolean
    external fun nativeQuadrangulate(maxAngleDeg: Float = 40f): Boolean
    external fun nativeDissolveEdges(): Boolean
    external fun nativeConnectVertices(): Boolean
    external fun nativeBisect(axis: Int, clearInner: Boolean, clearOuter: Boolean, fillCap: Boolean): Boolean
    external fun nativeSmoothSelection(iterations: Int = 3, lambda: Float = 0.45f): Boolean
    external fun nativeFlattenSelection(axis: Int = 0): Boolean
    // Zero requests a preview. A positive ticket applies that preview once.
    external fun nativeWeld(id: Int, revision: Long, all: Boolean, distance: Float, ticket: Int): IntArray
    external fun nativeMergeVertices(weldDist: Float = -1f): Boolean
    external fun nativeSymmetrize(axis: Int = 0): Boolean
    external fun nativeDeleteSelection(): Boolean
    external fun nativeDuplicateFaces(): Boolean
    external fun nativeFlipNormals(): Boolean
    external fun nativeRecalculateNormals(): Boolean
    external fun nativeSetEdgeCrease(crease: Float): Boolean
    external fun nativeSetEdgeSharp(sharp: Boolean): Boolean
    external fun nativeSetSmoothShading(smooth: Boolean, autoSmoothAngleDeg: Float = 42f): Boolean
    external fun nativeProjectUVs(projMode: Int, scale: Float = 1f): Boolean

    // Modifiers
    external fun nativeAddModifier(type: Int): Int
    external fun nativeToggleModifier(modId: Int, enabled: Boolean): Boolean
    external fun nativeReorderModifier(modId: Int, delta: Int): Boolean
    external fun nativeRemoveModifier(modId: Int): Boolean
    external fun nativeApplyModifier(modId: Int): Boolean
    external fun nativeUpdateModifierParams(
        modId: Int,
        intA: Int,
        intB: Int,
        floatA: Float,
        floatB: Float,
        floatC: Float,
        flagA: Boolean,
        flagB: Boolean,
        flagC: Boolean
    ): Boolean

    // Materials
    external fun nativeAssignMaterial(materialIndex: Int): Boolean
    external fun nativeUpdateMaterial(matIdx: Int, r: Float, g: Float, b: Float, metallic: Float, roughness: Float): Boolean
    external fun nativeAddMaterial(name: String, r: Float, g: Float, b: Float, metallic: Float, roughness: Float): Int
    external fun nativeDeleteMaterial(matIdx: Int): Boolean

    // Summary & File I/O
    external fun nativeInspectSurface(id: Int, revision: Long): IntArray
    external fun nativeGetSceneSummary(): String
    external fun nativeDocumentRevision(): Long
    external fun nativeSaveProject(path: String): Boolean
    external fun nativeCopyDocument(source: String, destination: String, title: String): Boolean
    external fun nativeLoadProject(path: String): Boolean
    external fun nativeExportGLB(path: String): Boolean
    external fun nativeExportOBJ(path: String): Boolean
    external fun nativeExportSTL(path: String, binary: Boolean = true): Boolean
    external fun nativeImportModel(path: String, append: Boolean): Boolean

    fun getSummary(): SceneSummary = SceneSummary.parse(nativeGetSceneSummary())
    fun getCameraBasis(): CameraBasis = CameraBasis.fromFloatArray(nativeGetCameraBasis())
}
