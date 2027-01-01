package com.sazeri.thumbmesh.core

object NativeEngine {
    init {
        System.loadLibrary("thumbmesh_native")
    }

    // Lifecycle & GL
    external fun nativeInitGL()
    external fun nativeResize(width: Int, height: Int)
    external fun nativeRender()
    external fun nativeReleaseGL()

    // Camera
    external fun nativeOrbit(dx: Float, dy: Float)
    external fun nativePan(dx: Float, dy: Float)
    external fun nativeZoom(scaleFactor: Float)
    external fun nativeFrameActive()
    external fun nativeSetViewPreset(preset: Int)
    external fun nativeGetCameraBasis(): FloatArray

    // Viewport Settings
    external fun nativeSetShadingMode(mode: Int)
    external fun nativeSetViewportFlags(grid: Boolean, wire: Boolean, backfaces: Boolean)
    external fun nativeSetAxisGuide(axis: Int)
    external fun nativeSetSnapConfig(enabled: Boolean, gridStep: Float, angleStep: Float)

    // Selection & Picking
    external fun nativeSetSelectMode(mode: Int)
    external fun nativePickAt(xPx: Float, yPx: Float, additive: Boolean, radiusPx: Float): Boolean
    external fun nativeSelectLoopAt(xPx: Float, yPx: Float, ring: Boolean): Boolean
    external fun nativeSelectAll()
    external fun nativeInvertSelection()

    // Undo / Redo
    external fun nativeCommitHistory(label: String)
    external fun nativeUndo(): Boolean
    external fun nativeRedo(): Boolean
    external fun nativeCanUndo(): Boolean
    external fun nativeCanRedo(): Boolean

    // Scene & Objects
    external fun nativeNewProject(name: String)
    external fun nativeAddPrimitive(type: Int): Int
    external fun nativeSelectObject(id: Int)
    external fun nativeSetObjectFlags(id: Int, visible: Boolean, locked: Boolean)
    external fun nativeDuplicateObject(id: Int): Int
    external fun nativeDeleteObject(id: Int): Boolean
    external fun nativeMergeWithNext(primaryId: Int): Boolean

    // Transform & Modeling Ops
    external fun nativeTransformDelta(toolMode: Int, axisLock: Int, dx: Float, dy: Float, dz: Float)
    external fun nativeExtrude(distance: Float, axisLock: Int): Boolean
    external fun nativeInset(thickness: Float): Boolean
    external fun nativeBevel(width: Float, segments: Int): Boolean
    external fun nativeLoopCut(slide: Float): Boolean
    external fun nativeSubdivide(levels: Int): Boolean
    external fun nativeBridgeEdges(): Boolean
    external fun nativeMergeVertices(): Boolean
    external fun nativeDeleteSelection(): Boolean
    external fun nativeFlipNormals(): Boolean

    // Modifiers
    external fun nativeAddModifier(type: Int): Int
    external fun nativeToggleModifier(modId: Int, enabled: Boolean)
    external fun nativeRemoveModifier(modId: Int)
    external fun nativeApplyModifier(modId: Int)
    external fun nativeUpdateModifierParams(
        modId: Int,
        intA: Int,
        intB: Int,
        floatA: Float,
        floatB: Float,
        flagA: Boolean,
        flagB: Boolean,
        flagC: Boolean
    )

    // Materials
    external fun nativeAssignMaterial(materialIndex: Int)
    external fun nativeUpdateMaterial(matIdx: Int, r: Float, g: Float, b: Float, metallic: Float, roughness: Float)
    external fun nativeAddMaterial(name: String, r: Float, g: Float, b: Float, metallic: Float, roughness: Float): Int

    // Summary & File I/O
    external fun nativeGetSceneSummary(): String
    external fun nativeSaveProject(path: String): Boolean
    external fun nativeLoadProject(path: String): Boolean
    external fun nativeExportGLB(path: String): Boolean
    external fun nativeExportOBJ(path: String): Boolean
    external fun nativeImportModel(path: String, append: Boolean): Boolean

    fun getSummary(): SceneSummary = SceneSummary.parse(nativeGetSceneSummary())
}
