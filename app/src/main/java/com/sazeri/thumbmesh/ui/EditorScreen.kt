package com.sazeri.thumbmesh.ui

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import com.sazeri.thumbmesh.core.AxisLock
import com.sazeri.thumbmesh.core.CameraBasis
import com.sazeri.thumbmesh.core.GestureController
import com.sazeri.thumbmesh.core.ModalOpKind
import com.sazeri.thumbmesh.core.ModalOpState
import com.sazeri.thumbmesh.core.ModifierDto
import com.sazeri.thumbmesh.core.ModifierType
import com.sazeri.thumbmesh.core.NativeEngine
import com.sazeri.thumbmesh.core.ProjectRepository
import com.sazeri.thumbmesh.core.SceneSummary
import com.sazeri.thumbmesh.core.SelectAction
import com.sazeri.thumbmesh.core.SelectMode
import com.sazeri.thumbmesh.core.ShadingMode
import com.sazeri.thumbmesh.core.SnapSettings
import com.sazeri.thumbmesh.core.ToolMode
import com.sazeri.thumbmesh.gl.ViewportView
import com.sazeri.thumbmesh.ui.components.AxisRulerHud
import com.sazeri.thumbmesh.ui.components.BottomToolDock
import com.sazeri.thumbmesh.ui.components.MagnifierLoupe
import com.sazeri.thumbmesh.ui.components.MaterialSheet
import com.sazeri.thumbmesh.ui.components.MeshToolsSheet
import com.sazeri.thumbmesh.ui.components.ModifierInspectorCard
import com.sazeri.thumbmesh.ui.components.ModifierPillStrip
import com.sazeri.thumbmesh.ui.components.NumericPill
import com.sazeri.thumbmesh.ui.components.OutlinerSheet
import com.sazeri.thumbmesh.ui.components.RadialPieMenu
import com.sazeri.thumbmesh.ui.components.TopBar
import androidx.compose.runtime.rememberCoroutineScope
import com.sazeri.thumbmesh.ui.theme.StudioColors
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlin.math.abs
import kotlin.math.min

private val kGridSteps = listOf(0.10f, 0.25f, 0.50f, 1.00f)

@Composable
fun EditorScreen(
    repo: ProjectRepository,
    currentFileName: String,
    summary: SceneSummary,
    onRefreshSummary: () -> Unit,
    onOpenGallery: () -> Unit,
    onImportModel: () -> Unit
) {
    val lifecycleOwner = LocalLifecycleOwner.current
    val scope = rememberCoroutineScope()
    var glView by remember { mutableStateOf<ViewportView?>(null) }

    var activeTool by remember { mutableStateOf(ToolMode.Select) }
    var selectAction by remember { mutableStateOf(SelectAction.Replace) }
    var axisLock by remember { mutableStateOf(AxisLock.Free) }
    var shadingMode by remember { mutableStateOf(ShadingMode.PBR) }
    var showGrid by remember { mutableStateOf(true) }
    var wireOverlay by remember { mutableStateOf(true) }
    var showBackfaces by remember { mutableStateOf(false) }
    var snapSettings by remember { mutableStateOf(SnapSettings()) }
    var cameraBasis by remember { mutableStateOf(CameraBasis()) }

    var radialVisible by remember { mutableStateOf(false) }
    var radialX by remember { mutableFloatStateOf(0f) }
    var radialY by remember { mutableFloatStateOf(0f) }

    var loupeVisible by remember { mutableStateOf(false) }
    var loupeX by remember { mutableFloatStateOf(0f) }
    var loupeY by remember { mutableFloatStateOf(0f) }

    var boxRectVisible by remember { mutableStateOf(false) }
    var boxX0 by remember { mutableFloatStateOf(0f) }
    var boxY0 by remember { mutableFloatStateOf(0f) }
    var boxX1 by remember { mutableFloatStateOf(0f) }
    var boxY1 by remember { mutableFloatStateOf(0f) }

    var liveValueText by remember { mutableStateOf<String?>(null) }
    var modalOp by remember { mutableStateOf<ModalOpState?>(null) }

    var toastText by remember { mutableStateOf<String?>(null) }
    var showOutliner by remember { mutableStateOf(false) }
    var showMaterials by remember { mutableStateOf(false) }
    var showMeshTools by remember { mutableStateOf(false) }
    var editingModifierId by remember { mutableStateOf<Int?>(null) }

    val editingModIdx = summary.activeModifiers.indexOfFirst { it.id == editingModifierId }
    val editingModifier: ModifierDto? = summary.activeModifiers.getOrNull(editingModIdx)

    fun toast(msg: String) { toastText = msg }

    fun closeAllSheets() {
        showOutliner = false
        showMaterials = false
        showMeshTools = false
        editingModifierId = null
    }

    /**
     * Thread-safe GL executor: runs [glBlock] on GL thread, triggers render, then posts [onUiDone]
     * and summary refresh strictly onto the Android main thread (zero Compose thread-safety bugs!).
     */
    fun runGL(refreshSummary: Boolean = true, onUiDone: (() -> Unit)? = null, glBlock: () -> Unit) {
        val v = glView
        if (v != null) {
            v.runOnGLAndRender(refreshSummary = refreshSummary) {
                glBlock()
                if (onUiDone != null) v.post { onUiDone() }
            }
        } else {
            glBlock()
            onUiDone?.invoke()
            if (refreshSummary) onRefreshSummary()
        }
    }

    fun startModalOp(kind: ModalOpKind) {
        closeAllSheets()
        val initial = when (kind) {
            ModalOpKind.Extrude -> ModalOpState(kind, 0.40f, 0f, 0, false)
            ModalOpKind.Inset -> ModalOpState(kind, 0.28f, 0f, 0, false)
            ModalOpKind.Bevel -> ModalOpState(kind, 0.08f, 0.5f, 2, false)
            ModalOpKind.LoopCut -> ModalOpState(kind, 0.50f, 0f, 1, false)
            ModalOpKind.Poke -> ModalOpState(kind, 0.0f, 0f, 0, false)
        }
        val ax = axisLock.code
        var ok = false
        runGL(
            onUiDone = {
                if (ok) {
                    modalOp = initial
                    toast("Drag canvas or scrub pill, then ✓")
                } else {
                    toast("Select valid elements first")
                }
            }
        ) {
            if (NativeEngine.nativeBeginSession(kind.code, ax)) {
                ok = NativeEngine.nativeUpdateModalOp(initial.primary, initial.secondary, initial.intParam, initial.flagParam, ax)
                if (!ok) NativeEngine.nativeCancelSession()
            }
        }
    }

    fun updateModalOp(next: ModalOpState) {
        modalOp = next
        val ax = axisLock.code
        runGL(refreshSummary = false) {
            NativeEngine.nativeUpdateModalOp(next.primary, next.secondary, next.intParam, next.flagParam, ax)
        }
    }

    fun confirmModalOp() {
        val cur = modalOp ?: return
        modalOp = null
        runGL(onUiDone = { toast("${cur.kind.label} applied") }) {
            NativeEngine.nativeCommitSession()
        }
    }

    fun cancelModalOp() {
        if (modalOp == null) return
        modalOp = null
        runGL(onUiDone = { toast("Cancelled") }) {
            NativeEngine.nativeCancelSession()
        }
    }

    // Lifecycle integration: pause/resume GLSurfaceView cleanly AND auto-save when backgrounded!
    DisposableEffect(lifecycleOwner, glView, currentFileName) {
        val observer = LifecycleEventObserver { _, event ->
            when (event) {
                Lifecycle.Event.ON_RESUME -> glView?.onResume()
                Lifecycle.Event.ON_PAUSE -> {
                    scope.launch {
                        if (!withContext(Dispatchers.IO + kotlinx.coroutines.NonCancellable) { repo.saveCurrent(currentFileName) })
                            toast("Save failed. Keep this document open.")
                    }
                    glView?.onPause()
                }
                else -> Unit
            }
        }
        lifecycleOwner.lifecycle.addObserver(observer)
        onDispose { lifecycleOwner.lifecycle.removeObserver(observer) }
    }

    var savedRevision by remember(currentFileName) { mutableStateOf(summary.revision) }
    LaunchedEffect(currentFileName, summary.revision) {
        if (savedRevision != summary.revision) {
            delay(1500)
            if (withContext(Dispatchers.IO) { repo.saveCurrent(currentFileName) }) {
                savedRevision = summary.revision
            } else toast("Autosave failed. Save again before closing.")
        }
    }

    LaunchedEffect(toastText) {
        if (toastText != null) {
            delay(1700)
            toastText = null
        }
    }

    // Keep ViewportView synced with current UI tool/mode state
    LaunchedEffect(activeTool, summary.selectMode, selectAction, axisLock, snapSettings, modalOp, glView) {
        glView?.let { v ->
            v.activeTool = activeTool
            v.selectMode = summary.selectMode
            v.selectAction = selectAction
            v.axisLock = axisLock
            v.snapSettings = snapSettings
            v.modalOpActive = (modalOp != null)
        }
    }

    fun runMeshToolAction(id: String) {
        var msg = ""
        runGL(onUiDone = { if (msg.isNotEmpty()) toast(msg) }) {
            msg = when (id) {
                "bridge" -> if (NativeEngine.nativeBridgeEdges(1)) "Bridged loops" else "Select 2 edges / loops"
                "fill" -> if (NativeEngine.nativeFillSelection()) "Filled face" else "Select 3+ verts or edge loop"
                "poke" -> if (NativeEngine.nativePokeFaces(0f)) "Poked faces" else "Select faces first"
                "connect" -> if (NativeEngine.nativeConnectVertices()) "Connected vertices" else "Select 2 verts on a face"
                "dissolve" -> if (NativeEngine.nativeDissolveEdges()) "Dissolved edges" else "Select interior edges"
                "subdiv_cc" -> if (NativeEngine.nativeSubdivide(1, simple = false)) "Catmull-Clark subdivided" else "Empty mesh"
                "subdiv_simple" -> if (NativeEngine.nativeSubdivide(1, simple = true)) "Simple subdivided" else "Empty mesh"
                "quadrangulate" -> if (NativeEngine.nativeQuadrangulate(40f)) "Converted tris to quads" else "No coplanar tri pairs"
                "triangulate" -> if (NativeEngine.nativeTriangulate()) "Triangulated" else "Already triangles"
                "bisect_y" -> if (NativeEngine.nativeBisect(1, false, false, false)) "Sliced along Y plane" else "Nothing sliced"
                "bisect_x" -> if (NativeEngine.nativeBisect(0, false, false, false)) "Sliced along X plane" else "Nothing sliced"
                "smooth" -> if (NativeEngine.nativeSmoothSelection(3, 0.45f)) "Smoothed selection" else "Nothing selected"
                "flatten" -> if (NativeEngine.nativeFlattenSelection(axisLock.code)) "Flattened selection" else "Select 2+ elements"
                "merge" -> if (NativeEngine.nativeMergeVertices(-1f)) "Merged vertices" else "Select 2+ vertices"
                "weld" -> if (NativeEngine.nativeMergeVertices(0.02f)) "Welded nearby verts" else "No verts within 0.02m"
                "symmetrize_x" -> if (NativeEngine.nativeSymmetrize(0)) "Symmetrized across X" else "Symmetrize failed"
                "separate" -> if (NativeEngine.nativeSeparateSelection() != 0) "Separated to new object" else "Select subset of faces"
                "dup_faces" -> if (NativeEngine.nativeDuplicateFaces()) "Duplicated faces" else "Select faces first"
                "flip_normals" -> if (NativeEngine.nativeFlipNormals()) "Flipped normals" else "No faces"
                "recalc_normals" -> if (NativeEngine.nativeRecalculateNormals()) "Normals recalculated outside" else "No faces"
                "repair" -> "Repaired (${NativeEngine.nativeRepairMesh()} fixes)"
                "crease_full" -> if (NativeEngine.nativeSetEdgeCrease(1f)) "Set crease 1.0" else "Select edges first"
                "crease_half" -> if (NativeEngine.nativeSetEdgeCrease(0.5f)) "Set crease 0.5" else "Select edges first"
                "crease_clear" -> if (NativeEngine.nativeSetEdgeCrease(0f)) "Cleared crease" else "Select edges first"
                "sharp_on" -> if (NativeEngine.nativeSetEdgeSharp(true)) "Marked sharp edges" else "Select edges first"
                "sharp_off" -> if (NativeEngine.nativeSetEdgeSharp(false)) "Cleared sharp edges" else "Select edges first"
                "uv_box" -> if (NativeEngine.nativeProjectUVs(0, 1f)) "Box UVs projected" else "Failed"
                "uv_planar" -> if (NativeEngine.nativeProjectUVs(1, 1f)) "Planar UVs projected" else "Failed"
                "uv_cyl" -> if (NativeEngine.nativeProjectUVs(2, 1f)) "Cylindrical UVs projected" else "Failed"
                "uv_sphere" -> if (NativeEngine.nativeProjectUVs(3, 1f)) "Spherical UVs projected" else "Failed"
                "sel_all" -> { NativeEngine.nativeSelectAll(); "Selected all" }
                "sel_clear" -> { NativeEngine.nativeClearSelection(); "Selection cleared" }
                "sel_invert" -> { NativeEngine.nativeInvertSelection(); "Selection inverted" }
                "sel_grow" -> if (NativeEngine.nativeGrowSelection()) "Grew selection" else "Max selection"
                "sel_shrink" -> if (NativeEngine.nativeShrinkSelection()) "Shrank selection" else "Min selection"
                "sel_coplanar" -> if (NativeEngine.nativeSelectCoplanar(12f)) "Selected coplanar" else "Select seed face"
                "sel_boundary" -> if (NativeEngine.nativeSelectBoundary()) "Selected boundary edges" else "Mesh is closed"
                "sel_sharp" -> if (NativeEngine.nativeSelectSharp(35f)) "Selected sharp edges" else "No sharp edges"
                "sel_nonmanifold" -> if (NativeEngine.nativeSelectNonManifold()) "Selected non-manifold" else "Mesh is clean manifold!"
                else -> ""
            }
        }
    }

    Box(modifier = Modifier.fillMaxSize().background(StudioColors.BgDeep)) {
        // Full-bleed OpenGL ES 3.2 Studio Viewport
        AndroidView(
            modifier = Modifier.fillMaxSize(),
            factory = { ctx ->
                ViewportView(
                    context = ctx,
                    onStateChanged = { onRefreshSummary() },
                    onCameraChanged = { basis -> cameraBasis = basis },
                    onRadialMenu = { show, x, y ->
                        radialX = x; radialY = y; radialVisible = show
                    },
                    onLoupeChanged = { show, cx, cy ->
                        loupeX = cx; loupeY = cy; loupeVisible = show
                    },
                    onBoxSelectRect = { show, x0, y0, x1, y1 ->
                        boxRectVisible = show
                        boxX0 = x0; boxY0 = y0; boxX1 = x1; boxY1 = y1
                    },
                    onModalDrag = { dx, _ ->
                        val cur = modalOp ?: return@ViewportView
                        val nextPrimary = when (cur.kind) {
                            ModalOpKind.Extrude -> (cur.primary + dx * 0.005f).coerceIn(-3.0f, 3.0f)
                            ModalOpKind.Inset -> (cur.primary + dx * 0.0025f).coerceIn(0.02f, 0.90f)
                            ModalOpKind.Bevel -> (cur.primary + dx * 0.0012f).coerceIn(0.005f, 0.40f)
                            ModalOpKind.LoopCut -> (cur.primary + dx * 0.002f).coerceIn(0.05f, 0.95f)
                            ModalOpKind.Poke -> (cur.primary + dx * 0.004f).coerceIn(-2.0f, 2.0f)
                        }
                        val snapped = if (snapSettings.enabled && cur.kind == ModalOpKind.Extrude) {
                            GestureController.snapScalar(nextPrimary, snapSettings.gridStep * 0.5f)
                        } else {
                            nextPrimary
                        }
                        updateModalOp(cur.copy(primary = snapped))
                    },
                    onLiveValue = { txt -> liveValueText = txt },
                    onToast = { msg -> toast(msg) }
                ).also { glView = it }
            }
        )

        // Box / Marquee Selection overlay rectangle
        if (boxRectVisible) {
            Canvas(modifier = Modifier.fillMaxSize()) {
                val left = min(boxX0, boxX1)
                val top = min(boxY0, boxY1)
                val w = abs(boxX1 - boxX0)
                val h = abs(boxY1 - boxY0)
                drawRect(
                    color = StudioColors.AccentCyan.copy(alpha = 0.14f),
                    topLeft = Offset(left, top),
                    size = Size(w, h)
                )
                drawRect(
                    color = StudioColors.AccentCyan,
                    topLeft = Offset(left, top),
                    size = Size(w, h),
                    style = Stroke(width = 2.5f, pathEffect = PathEffect.dashPathEffect(floatArrayOf(12f, 8f)))
                )
            }
        }

        // Top HUD Stack
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .align(Alignment.TopCenter)
                .systemBarsPadding(),
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            TopBar(
                projectTitle = summary.name,
                canUndo = summary.canUndo,
                canRedo = summary.canRedo,
                shadingMode = shadingMode,
                wireOverlay = wireOverlay,
                showGrid = showGrid,
                showBackfaces = showBackfaces,
                onOpenGallery = {
                    cancelModalOp()
                    runGL(refreshSummary = false, onUiDone = onOpenGallery) {}
                },
                onUndo = {
                    cancelModalOp()
                    var undone = false
                    val lbl = summary.undoLabel
                    runGL(onUiDone = { if (undone) toast(if (lbl.isNotBlank()) "Undo: $lbl" else "Undo") }) {
                        undone = NativeEngine.nativeUndo()
                    }
                },
                onRedo = {
                    cancelModalOp()
                    var redone = false
                    val lbl = summary.redoLabel
                    runGL(onUiDone = { if (redone) toast(if (lbl.isNotBlank()) "Redo: $lbl" else "Redo") }) {
                        redone = NativeEngine.nativeRedo()
                    }
                },
                onCycleShading = {
                    val next = shadingMode.next()
                    shadingMode = next
                    runGL(refreshSummary = false) { NativeEngine.nativeSetShadingMode(next.code) }
                },
                onToggleWire = {
                    wireOverlay = !wireOverlay
                    runGL(refreshSummary = false) { NativeEngine.nativeSetViewportFlags(showGrid, wireOverlay, showBackfaces) }
                },
                onToggleGrid = {
                    showGrid = !showGrid
                    runGL(refreshSummary = false) { NativeEngine.nativeSetViewportFlags(showGrid, wireOverlay, showBackfaces) }
                },
                onToggleBackfaces = {
                    showBackfaces = !showBackfaces
                    runGL(refreshSummary = false) { NativeEngine.nativeSetViewportFlags(showGrid, wireOverlay, showBackfaces) }
                },
                onExportGLB = {
                    val exportName = summary.name
                    toast("Exporting GLB…")
                    scope.launch {
                        val res = withContext(Dispatchers.IO) { repo.exportToFile(exportName, "glb") }
                        if (res != null) { repo.shareExportedFile(res); toast("Exported GLB") } else toast("Export failed")
                    }
                },
                onExportOBJ = {
                    val exportName = summary.name
                    toast("Exporting OBJ + MTL…")
                    scope.launch {
                        val res = withContext(Dispatchers.IO) { repo.exportToFile(exportName, "obj") }
                        if (res != null) { repo.shareExportedFile(res); toast("Exported OBJ + MTL") } else toast("Export failed")
                    }
                },
                onExportSTL = {
                    val exportName = summary.name
                    toast("Exporting Binary STL…")
                    scope.launch {
                        val res = withContext(Dispatchers.IO) { repo.exportToFile(exportName, "stl") }
                        if (res != null) { repo.shareExportedFile(res); toast("Exported Binary STL") } else toast("Export failed")
                    }
                },
                onImportModel = onImportModel,
                onSave = {
                    scope.launch {
                        val ok = withContext(Dispatchers.IO) { repo.saveCurrent(currentFileName) }
                        toast(if (ok) "Committed edits saved" else "Save failed")
                    }
                }
            )

            ModifierPillStrip(
                modifiers = summary.activeModifiers,
                onAddModifier = { type ->
                    var addedId = 0
                    runGL(onUiDone = {
                        if (addedId != 0) {
                            closeAllSheets()
                            editingModifierId = addedId
                            toast("Added ${type.label}")
                        }
                    }) {
                        addedId = NativeEngine.nativeAddModifier(type.code)
                    }
                },
                onSelectModifier = { mod ->
                    val nextId = if (editingModifierId == mod.id) null else mod.id
                    closeAllSheets()
                    editingModifierId = nextId
                },
                onToggleModifier = { id, enabled ->
                    runGL { NativeEngine.nativeToggleModifier(id, enabled) }
                }
            )

            // Right-aligned live-rotating 3D orientation gizmo, Persp/Ortho & poly health readout
            Box(modifier = Modifier.fillMaxWidth().padding(end = 12.dp, top = 2.dp)) {
                AxisRulerHud(
                    cameraBasis = cameraBasis,
                    totalTriangles = summary.totalTriangles,
                    totalVertices = summary.totalVertices,
                    selectedCount = summary.selectedCount,
                    diagnostics = summary.diagnostics,
                    snapSettings = snapSettings,
                    onToggleSnap = {
                        val next = snapSettings.copy(enabled = !snapSettings.enabled)
                        snapSettings = next
                        runGL(refreshSummary = false) { NativeEngine.nativeSetSnapConfig(next.enabled, next.gridStep, next.angleStepDeg) }
                    },
                    onCycleSnapStep = {
                        val curIdx = kGridSteps.indexOfFirst { abs(it - snapSettings.gridStep) < 0.02f }
                        val nextStep = kGridSteps[(curIdx + 1) % kGridSteps.size]
                        val next = snapSettings.copy(gridStep = nextStep)
                        snapSettings = next
                        runGL(refreshSummary = false) { NativeEngine.nativeSetSnapConfig(next.enabled, next.gridStep, next.angleStepDeg) }
                        toast("Grid Snap: ${"%.2f".format(nextStep)} m")
                    },
                    onToggleOrtho = {
                        var isOrtho = false
                        runGL(onUiDone = { toast(if (isOrtho) "Orthographic" else "Perspective") }) {
                            isOrtho = NativeEngine.nativeToggleOrtho()
                        }
                    },
                    onViewPreset = { preset -> runGL(refreshSummary = false) { NativeEngine.nativeSetViewPreset(preset) } },
                    modifier = Modifier.align(Alignment.TopEnd)
                )
            }
        }

        // Transient Toast Feedback
        AnimatedVisibility(
            visible = toastText != null,
            enter = fadeIn(),
            exit = fadeOut(),
            modifier = Modifier.align(Alignment.TopCenter).padding(top = 152.dp)
        ) {
            Box(
                modifier = Modifier
                    .clip(RoundedCornerShape(18.dp))
                    .background(StudioColors.SurfaceElevated)
                    .padding(horizontal = 14.dp, vertical = 7.dp)
            ) {
                Text(toastText ?: "", color = StudioColors.AccentCyan, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
            }
        }

        // Bottom HUD Stack (Interactive Modal Pill + Sheets + Dock)
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .align(Alignment.BottomCenter)
                .systemBarsPadding(),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            // Live transform readout OR interactive modal operation HUD!
            val curModal = modalOp
            if (curModal != null || liveValueText != null) {
                val pillValue = when {
                    curModal != null -> {
                        val unit = if (curModal.kind.unit.isNotEmpty()) " ${curModal.kind.unit}" else ""
                        "${"%.2f".format(curModal.primary)}$unit"
                    }
                    else -> liveValueText ?: ""
                }
                NumericPill(
                    label = curModal?.kind?.label ?: activeTool.label,
                    valueText = pillValue,
                    modalOp = curModal,
                    onScrubDelta = { dx ->
                        if (curModal != null) {
                            val stepScale = when (curModal.kind) {
                                ModalOpKind.Bevel -> 0.001f
                                ModalOpKind.Inset, ModalOpKind.LoopCut -> 0.002f
                                else -> 0.004f
                            }
                            val nextVal = when (curModal.kind) {
                                ModalOpKind.Inset -> (curModal.primary + dx * stepScale).coerceIn(0.02f, 0.90f)
                                ModalOpKind.Bevel -> (curModal.primary + dx * stepScale).coerceIn(0.005f, 0.40f)
                                ModalOpKind.LoopCut -> (curModal.primary + dx * stepScale).coerceIn(0.05f, 0.95f)
                                else -> (curModal.primary + dx * stepScale).coerceIn(-3.0f, 3.0f)
                            }
                            updateModalOp(curModal.copy(primary = nextVal))
                        }
                    },
                    onCommitExact = { exact ->
                        if (curModal != null) {
                            updateModalOp(curModal.copy(primary = exact))
                            confirmModalOp()
                        } else if (activeTool.isTransform) {
                            val toolCode = activeTool.code
                            val ax = axisLock.code
                            runGL(onUiDone = { toast("${activeTool.label} $exact") }) {
                                if (toolCode == 1) {
                                    val dx = if (ax == 1 || ax == 0 || ax == 4 || ax == 5) exact else 0f
                                    val dy = if (ax == 2) exact else 0f
                                    val dz = if (ax == 3) exact else 0f
                                    NativeEngine.nativeTransformDelta(1, ax, dx, dy, dz)
                                } else {
                                    NativeEngine.nativeTransformDelta(toolCode, ax, exact, 0f, 0f)
                                }
                                NativeEngine.nativeCommitHistory(activeTool.label)
                            }
                        }
                    },
                    onUpdateModalParam = { updated -> updateModalOp(updated) },
                    onConfirmModal = { confirmModalOp() },
                    onCancelModal = { cancelModalOp() }
                )
            }

            if (editingModifier != null) {
                ModifierInspectorCard(
                    mod = editingModifier,
                    canMoveUp = editingModIdx > 0,
                    canMoveDown = editingModIdx in 0 until summary.activeModifiers.lastIndex,
                    sceneObjects = summary.objects,
                    activeObjectId = summary.activeObjectId,
                    onUpdate = { iA, iB, fA, fB, fC, bA, bB, bC ->
                        runGL {
                            NativeEngine.nativeUpdateModifierParams(editingModifier.id, iA, iB, fA, fB, fC, bA, bB, bC)
                        }
                    },
                    onToggle = { en -> runGL { NativeEngine.nativeToggleModifier(editingModifier.id, en) } },
                    onReorder = { delta -> runGL { NativeEngine.nativeReorderModifier(editingModifier.id, delta) } },
                    onApply = {
                        val id = editingModifier.id
                        runGL(onUiDone = { editingModifierId = null; toast("Modifier applied") }) {
                            NativeEngine.nativeApplyModifier(id)
                        }
                    },
                    onDelete = {
                        val id = editingModifier.id
                        runGL(onUiDone = { editingModifierId = null }) {
                            NativeEngine.nativeRemoveModifier(id)
                        }
                    },
                    onDismiss = { editingModifierId = null }
                )
            }

            if (showMeshTools) {
                MeshToolsSheet(
                    onAction = { id -> runMeshToolAction(id) },
                    onDismiss = { showMeshTools = false }
                )
            }

            if (showOutliner) {
                OutlinerSheet(
                    objects = summary.objects,
                    activeObjectId = summary.activeObjectId,
                    diagnostics = summary.diagnostics,
                    onSelect = { id -> runGL { NativeEngine.nativeSelectObject(id) } },
                    onRename = { id, newName -> runGL { NativeEngine.nativeRenameObject(id, newName) } },
                    onToggleVisible = { o -> runGL { NativeEngine.nativeSetObjectFlags(o.id, !o.visible, o.locked) } },
                    onToggleLocked = { o -> runGL { NativeEngine.nativeSetObjectFlags(o.id, o.visible, !o.locked) } },
                    onDuplicate = { id -> runGL(onUiDone = { toast("Duplicated") }) { NativeEngine.nativeDuplicateObject(id) } },
                    onDelete = { id -> runGL { NativeEngine.nativeDeleteObject(id) } },
                    onMergePair = { pId, sId ->
                        var ok = false
                        runGL(onUiDone = { if (ok) toast("Joined objects") }) { ok = NativeEngine.nativeMergeObjects(pId, sId) }
                    },
                    onSetParent = { cId, pId ->
                        var ok = false
                        runGL(onUiDone = { if (ok) toast(if (pId == 0) "Unparented" else "Parented") }) {
                            ok = NativeEngine.nativeSetParent(cId, pId)
                        }
                    },
                    onUpdateTransform = { id, px, py, pz, rx, ry, rz, sx, sy, sz ->
                        runGL { NativeEngine.nativeSetObjectTransform(id, px, py, pz, rx, ry, rz, sx, sy, sz) }
                    },
                    onSetSmoothShading = { smooth, angle ->
                        runGL { NativeEngine.nativeSetSmoothShading(smooth, angle) }
                    },
                    onSetOrigin = { mode ->
                        runGL(onUiDone = { toast("Origin updated") }) { NativeEngine.nativeSetOrigin(mode) }
                    },
                    onFreezeTransforms = {
                        runGL(onUiDone = { toast("Transforms frozen") }) { NativeEngine.nativeApplyTransforms() }
                    },
                    onRepairMesh = {
                        runMeshToolAction("repair")
                    },
                    onDismiss = { showOutliner = false }
                )
            }

            if (showMaterials) {
                MaterialSheet(
                    materials = summary.materials,
                    onAssignMaterial = { idx -> runGL(onUiDone = { toast("Material assigned") }) { NativeEngine.nativeAssignMaterial(idx) } },
                    onUpdateMaterial = { idx, r, g, b, met, rough ->
                        runGL { NativeEngine.nativeUpdateMaterial(idx, r, g, b, met, rough) }
                    },
                    onAddMaterial = { name, r, g, b, met, rough ->
                        runGL { NativeEngine.nativeAddMaterial(name, r, g, b, met, rough) }
                    },
                    onDeleteMaterial = { idx ->
                        runGL { NativeEngine.nativeDeleteMaterial(idx) }
                    },
                    onDismiss = { showMaterials = false }
                )
            }

            BottomToolDock(
                selectMode = summary.selectMode,
                selectAction = selectAction,
                activeTool = activeTool,
                axisLock = axisLock,
                orientation = summary.orientation,
                toolsOpen = showMeshTools,
                onSelectMode = { mode ->
                    cancelModalOp()
                    runGL { NativeEngine.nativeSetSelectMode(mode.code) }
                },
                onCycleSelectAction = {
                    val next = selectAction.next()
                    selectAction = next
                    toast("Select: ${next.label}")
                },
                onToolSelected = { tool ->
                    cancelModalOp()
                    activeTool = tool
                    runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(tool.code) }
                    if (tool == ToolMode.BoxSelect) toast("Drag box to marquee-select")
                },
                onCycleAxis = {
                    val next = axisLock.next()
                    axisLock = next
                    runGL(refreshSummary = false) { NativeEngine.nativeSetAxisGuide(next.code) }
                    toast("Axis: ${next.label}")
                },
                onCycleOrientation = {
                    val next = summary.orientation.next()
                    runGL(onUiDone = { toast("Space: ${next.label}") }) {
                        NativeEngine.nativeSetOrientationMode(next.code)
                    }
                },
                onFrameActive = { runGL(refreshSummary = false) { NativeEngine.nativeFrameActive() } },
                onExtrude = { startModalOp(ModalOpKind.Extrude) },
                onInset = { startModalOp(ModalOpKind.Inset) },
                onBevel = { startModalOp(ModalOpKind.Bevel) },
                onLoopCut = { startModalOp(ModalOpKind.LoopCut) },
                onToggleMeshTools = {
                    val next = !showMeshTools
                    closeAllSheets()
                    showMeshTools = next
                },
                onDelete = {
                    cancelModalOp()
                    var ok = false
                    runGL(onUiDone = { toast(if (ok) "Deleted" else "Nothing selected") }) {
                        ok = NativeEngine.nativeDeleteSelection()
                    }
                },
                onAddPrimitive = { p ->
                    cancelModalOp()
                    runGL(onUiDone = { toast("Added ${p.label}") }) {
                        NativeEngine.nativeAddPrimitive(p.code)
                    }
                },
                onOpenOutliner = {
                    val next = !showOutliner
                    closeAllSheets()
                    showOutliner = next
                },
                onOpenMaterials = {
                    val next = !showMaterials
                    closeAllSheets()
                    showMaterials = next
                }
            )
        }

        // Precision GPU-backed floating loupe viewfinder
        MagnifierLoupe(
            visible = loupeVisible,
            centerX = loupeX,
            centerY = loupeY
        )

        // Tap-and-hold radial pie gesture menu
        RadialPieMenu(
            visible = radialVisible,
            anchorX = radialX,
            anchorY = radialY,
            actions = GestureController.radialActionsForMode(summary.selectMode),
            onDismiss = { radialVisible = false },
            onActionSelected = { action ->
                radialVisible = false
                when (action.id) {
                    "extrude" -> startModalOp(ModalOpKind.Extrude)
                    "inset" -> startModalOp(ModalOpKind.Inset)
                    "bevel" -> startModalOp(ModalOpKind.Bevel)
                    "loopcut" -> startModalOp(ModalOpKind.LoopCut)
                    "subdivide" -> runMeshToolAction("subdiv_cc")
                    "bridge" -> runMeshToolAction("bridge")
                    "fill" -> runMeshToolAction("fill")
                    "dissolve" -> runMeshToolAction("dissolve")
                    "connect" -> runMeshToolAction("connect")
                    "smooth" -> runMeshToolAction("smooth")
                    "merge" -> runMeshToolAction("merge")
                    "delete" -> runGL(onUiDone = { toast("Deleted") }) { NativeEngine.nativeDeleteSelection() }
                    "material" -> { closeAllSheets(); showMaterials = true }
                    "select_all" -> runMeshToolAction("sel_all")
                    "move" -> { activeTool = ToolMode.Move; runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(1) } }
                    "rotate" -> { activeTool = ToolMode.Rotate; runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(2) } }
                    "scale" -> { activeTool = ToolMode.Scale; runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(3) } }
                    "duplicate" -> runGL(onUiDone = { toast("Duplicated") }) { NativeEngine.nativeDuplicateObject(summary.activeObjectId) }
                    "mirror" -> {
                        var id = 0
                        runGL(onUiDone = { if (id != 0) { closeAllSheets(); editingModifierId = id; toast("Added Mirror") } }) {
                            id = NativeEngine.nativeAddModifier(ModifierType.Mirror.code)
                        }
                    }
                }
            }
        )
    }
}
