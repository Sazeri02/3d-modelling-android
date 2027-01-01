package com.sazeri.thumbmesh.ui

import androidx.compose.ui.res.stringResource
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.rememberScrollState
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.modelValue
import com.sazeri.thumbmesh.core.bakePlan
import com.sazeri.thumbmesh.core.Quantity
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
import com.sazeri.thumbmesh.core.modelReadout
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
import com.sazeri.thumbmesh.ui.components.titleResource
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
    val context = androidx.compose.ui.platform.LocalContext.current
    val lifecycleOwner = LocalLifecycleOwner.current
    val scope = rememberCoroutineScope()
    var glView by remember { mutableStateOf<ViewportView?>(null) }

    var activeTool by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(ToolMode.Select) }
    var selectAction by remember { mutableStateOf(SelectAction.Replace) }
    var axisLock by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(AxisLock.Free) }
    var shadingMode by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(ShadingMode.PBR) }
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
    var dragStart by remember { mutableStateOf<ModalOpState?>(null) }
    var modalOp by remember { mutableStateOf<ModalOpState?>(null) }

    var toastText by remember { mutableStateOf<String?>(null) }
    var showViews by remember { mutableStateOf(false) }
    var showOutliner by remember { mutableStateOf(false) }
    var showMaterials by remember { mutableStateOf(false) }
    var showMeshTools by remember { mutableStateOf(false) }
    var editingModifierId by remember { mutableStateOf<Int?>(null) }

    val editingModIdx = summary.activeModifiers.indexOfFirst { it.id == editingModifierId }
    val editingModifier: ModifierDto? = summary.activeModifiers.getOrNull(editingModIdx)

    fun toast(msg: String) { toastText = msg }

    fun share(format: String) {
        if (modalOp != null) {
            toast("Confirm or cancel the preview first")
            return
        }
        val title = summary.name
        toast("Preparing ${format.uppercase()}…")
        scope.launch {
            val result = withContext(Dispatchers.IO) { repo.exportToFile(currentFileName, title, format) }
            if (result == null) {
                toast("Export failed. Check visible geometry, modifiers and free space.")
                return@launch
            }
            try {
                repo.shareExportedFile(result)
                toast("Choose where to save or send the file")
            } catch (e: android.content.ActivityNotFoundException) {
                toast("No compatible sharing app available")
            }
        }
    }

    fun closeAllSheets() {
        showOutliner = false
        showMaterials = false
        showMeshTools = false
        editingModifierId = null
    }

    /**
     * Thread-safe GL executor: runs [glBlock] on GL thread, triggers render, then posts [onUiDone]
     * and summary refresh strictly onto the Android main thread afterward.
     */
    fun runGL(refreshSummary: Boolean = true, onUiDone: (() -> Unit)? = null, glBlock: () -> Unit) {
        val v = glView
        if (v != null) {
            v.runOnGLAndRender(refreshSummary = refreshSummary) {
                glBlock()
                if (onUiDone != null) v.post { onUiDone() }
            }
        } else {
            toast("Viewport is starting. Try again in a moment.")
        }
    }

    fun editOrReport(failure: String, action: () -> Boolean) {
        var applied = false
        runGL(onUiDone = { if (!applied) toast(failure) }) { applied = action() }
    }

    fun checked(success: String, failure: String, action: () -> Boolean) {
        var ok = false
        runGL(onUiDone = { toast(if (ok) success else failure) }) { ok = action() }
    }

    val circularObject = summary.objects.firstOrNull { it.id == summary.circularObjectId }
    val stoppedReason = if (circularObject != null)
        androidx.compose.ui.res.stringResource(R.string.circular_object, circularObject.name)
    else if (summary.stoppedAtBudgetMiB > 0)
        androidx.compose.ui.res.stringResource(com.sazeri.thumbmesh.R.string.scene_limit, summary.stoppedAtBudgetMiB)
    else androidx.compose.ui.res.stringResource(com.sazeri.thumbmesh.R.string.modifier_failed)
    LaunchedEffect(summary.evaluationFailed, stoppedReason, summary.revision) {
        if (summary.evaluationFailed) toast(stoppedReason)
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
                    toast(if (kind == ModalOpKind.Extrude) context.getString(R.string.extrude_unavailable)
                        else "Select valid elements first")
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
        val view = glView ?: return
        view.preview {
            if (!NativeEngine.nativeUpdateModalOp(next.primary, next.secondary, next.intParam, next.flagParam, ax)) {
                view.post {
                    if (modalOp == next) toast(if (next.kind == ModalOpKind.Extrude)
                        context.getString(R.string.extrude_invalid) else "Invalid preview. Adjust the value or cancel.")
                }
            }
        }
    }

    fun confirmModalOp() {
        val cur = modalOp ?: return
        modalOp = null
        var applied = false
        runGL(onUiDone = { toast(if (applied) "${cur.kind.label} applied" else "Invalid preview. No changes applied.") }) {
            applied = NativeEngine.nativeCommitSession()
        }
    }

    fun cancelModalOp() {
        if (modalOp == null) return
        modalOp = null
        runGL(onUiDone = { toast("Cancelled") }) {
            NativeEngine.nativeCancelSession()
        }
    }

    androidx.activity.compose.BackHandler {
        when {
            showViews -> showViews = false
            modalOp != null -> cancelModalOp()
            radialVisible || showMeshTools || showMaterials || showOutliner || editingModifierId != null -> {
                radialVisible = false
                closeAllSheets()
            }
            else -> runGL(refreshSummary = false, onUiDone = onOpenGallery) {}
        }
    }

    // Lifecycle integration: pause/resume GLSurfaceView cleanly AND auto-save when backgrounded!
    DisposableEffect(lifecycleOwner, glView, currentFileName) {
        val observer = LifecycleEventObserver { _, event ->
            when (event) {
                Lifecycle.Event.ON_RESUME -> glView?.onResume()
                Lifecycle.Event.ON_PAUSE -> {
                    scope.launch(start = kotlinx.coroutines.CoroutineStart.UNDISPATCHED) {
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

    LaunchedEffect(glView, currentFileName, summary.revision) { glView?.requestRender() }
    var savedRevision by remember(currentFileName) { androidx.compose.runtime.mutableLongStateOf(summary.revision) }
    LaunchedEffect(currentFileName, summary.revision) {
        if (savedRevision != summary.revision) {
            delay(1500)
            if (withContext(Dispatchers.IO) { repo.saveCurrent(currentFileName) }) {
                savedRevision = summary.revision
            } else toast("Autosave failed. Save again before closing.")
        }
    }

    val accessibility = androidx.compose.ui.platform.LocalAccessibilityManager.current
    LaunchedEffect(toastText) {
        if (toastText != null) {
            val base = if (toastText == stoppedReason) 6000L else 2500L
            delay(accessibility?.calculateRecommendedTimeoutMillis(base, containsText = true) ?: base)
            toastText = null
        }
    }

    LaunchedEffect(glView, currentFileName) {
        glView?.runOnGLAndRender(refreshSummary = false) {
            NativeEngine.nativeSetActiveTool(activeTool.code)
            NativeEngine.nativeSetShadingMode(shadingMode.code)
            NativeEngine.nativeSetAxisGuide(axisLock.code)
            NativeEngine.nativeSetViewportFlags(showGrid, wireOverlay, showBackfaces)
            NativeEngine.nativeSetMoveSnap(snapSettings.moveSnap.code)
            NativeEngine.nativeSetSnapConfig(snapSettings.enabled, snapSettings.gridStep, snapSettings.angleStepDeg)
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

    var parameterTool by remember { mutableStateOf<String?>(null) }
    fun runMeshToolAction(id: String) {
        if (id == "poke") { startModalOp(ModalOpKind.Poke); return }
        if (id in listOf("bridge","weld","bisect_y","bisect_x","bisect_z")) {
            parameterTool = id
            return
        }
        var msg = ""
        runGL(onUiDone = { if (msg.isNotEmpty()) toast(msg) }) {
            msg = when (id) {
                "fill" -> if (NativeEngine.nativeFillSelection()) "Filled face" else "Select 3+ verts or edge loop"
                "connect" -> if (NativeEngine.nativeConnectVertices()) "Connected vertices" else "Select 2 verts on a face"
                "dissolve" -> if (NativeEngine.nativeDissolveEdges()) "Dissolved edges" else "Select interior edges"
                "subdiv_cc" -> if (NativeEngine.nativeSubdivide(1, simple = false)) "Catmull-Clark subdivided" else "Empty mesh"
                "subdiv_simple" -> if (NativeEngine.nativeSubdivide(1, simple = true)) "Simple subdivided" else "Empty mesh"
                "quadrangulate" -> if (NativeEngine.nativeQuadrangulate(40f)) "Converted tris to quads" else "No coplanar tri pairs"
                "triangulate" -> if (NativeEngine.nativeTriangulate()) "Triangulated" else "Already triangles"
                "smooth" -> if (NativeEngine.nativeSmoothSelection(3, 0.45f)) "Smoothed selection" else "Nothing selected"
                "flatten" -> if (NativeEngine.nativeFlattenSelection(axisLock.code)) "Flattened selection" else "Select 2+ elements"
                "merge" -> if (NativeEngine.nativeMergeVertices(-1f)) "Merged vertices" else "Select 2+ vertices"
                "symmetrize_x" -> if (NativeEngine.nativeSymmetrize(0)) "Symmetrized across X" else "Symmetrize failed"
                "separate" -> if (NativeEngine.nativeSeparateSelection() != 0) "Separated to new object" else "Select subset of faces"
                "dup_faces" -> if (NativeEngine.nativeDuplicateFaces()) "Duplicated faces" else "Select faces first"
                "flip_normals" -> if (NativeEngine.nativeFlipNormals()) "Flipped normals" else "No faces"
                "recalc_normals" -> context.getString(if (NativeEngine.nativeRecalculateNormals())
                    R.string.normals_updated else R.string.surface_no_change)
                "repair" -> context.getString(when (NativeEngine.nativeRepairMesh()) {
                    -2 -> R.string.surface_live_stack
                    -1 -> R.string.surface_no_change
                    0 -> R.string.surface_no_fixes
                    else -> R.string.surface_repaired
                })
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
                "sel_nonmanifold" -> if (NativeEngine.nativeSelectNonManifold()) "Selected non-manifold" else "No non-manifold edges selected"
                else -> ""
            }
        }
    }

    if (parameterTool == "weld") {
        com.sazeri.thumbmesh.ui.components.WeldDialog(summary, onDismiss = { parameterTool = null }) {
            parameterTool = null
            onRefreshSummary()
            glView?.requestRender()
        }
    } else parameterTool?.let { id ->
        var input by remember(id) { mutableStateOf(if (id=="bridge") "1" else "0.001") }
        var side by remember(id) { androidx.compose.runtime.mutableIntStateOf(0) }
        var cap by remember(id) { mutableStateOf(true) }
        val bisect = id.startsWith("bisect")
        val number = input.modelValue() ?: Float.NaN
        val valid = bisect || (number.isFinite() && number>0 &&
            (id!="bridge" || (number<=8 && number==number.toInt().toFloat())))
        androidx.compose.material3.AlertDialog(onDismissRequest = { parameterTool = null },
            title = { Text(if (bisect) "Bisect at bounds center" else "Bridge") },
            text = {
                if (bisect) Column {
                    androidx.compose.material3.TextButton(onClick = { side = (side+1)%3 }) {
                        Text(listOf("Keep both sides","Keep positive side","Keep negative side")[side])
                    }
                    if (side!=0) androidx.compose.material3.TextButton(onClick = { cap = !cap }) {
                        Text(if (cap) "Cap enabled" else "Cap disabled")
                    }
                } else androidx.compose.material3.OutlinedTextField(value = input, onValueChange = { input=it },
                    singleLine = true, isError = !valid, label = { Text("Segments (1–8)") })
            },
            confirmButton = { androidx.compose.material3.TextButton(enabled=valid, onClick = {
                parameterTool=null
                checked("Edit applied", "Check selection and parameters") {
                    when (id) {
                        "bridge" -> NativeEngine.nativeBridgeEdges(number.toInt())
                        else -> NativeEngine.nativeBisect("xyz".indexOf(id.last()), side==1, side==2, cap && side!=0)
                    }
                }
            }) { Text(stringResource(R.string.apply)) } },
            dismissButton = { androidx.compose.material3.TextButton(onClick = { parameterTool=null }) { Text(stringResource(R.string.cancel)) } })
    }

    val compact = androidx.compose.ui.platform.LocalConfiguration.current.screenHeightDp < 460
    LaunchedEffect(compact) { if (!compact) showViews = false }
    var showPivot by remember { mutableStateOf(false) }
    var showShortcuts by remember { mutableStateOf(false) }
    if (showShortcuts) androidx.compose.material3.AlertDialog(
        onDismissRequest = { showShortcuts = false }, title = { Text(stringResource(R.string.viewport_shortcuts)) },
        text = { Text(stringResource(R.string.shortcut_keys), modifier = Modifier.verticalScroll(rememberScrollState())) },
        confirmButton = { androidx.compose.material3.TextButton(onClick = { showShortcuts = false }) { Text(stringResource(R.string.close)) } })
    if (showPivot) PivotDialog(summary, { showPivot = false }, { mode ->
        showPivot = false
        runGL { NativeEngine.nativeSetPivotMode(mode.code) }
    }) { coords ->
        showPivot = false
        checked("Pivot updated", "Cannot update pivot") { NativeEngine.nativeSetPivotPoint(coords[0], coords[1], coords[2]) }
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
                    onModalStart = { dragStart = modalOp },
                    onModalCancel = { cancelModalOp() },
                    onModalDrag = { dx, _ ->
                        val start = dragStart ?: return@ViewportView
                        updateModalOp(start.copy(primary = GestureController.modalValue(start, dx, snapSettings)))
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
                onExportGLB = { share("glb") },
                onExportOBJ = { share("obj") },
                onExportSTL = { share("stl") },
                onImportModel = {
                    if (modalOp != null) toast("Confirm or cancel the preview first") else onImportModel()
                },
                onSave = {
                    scope.launch {
                        val ok = withContext(Dispatchers.IO) { repo.saveCurrent(currentFileName) }
                        toast(if (ok) "Committed edits saved" else "Save failed")
                    }
                }
            )

            if (!compact || (!showViews && modalOp == null && !activeTool.isTransform)) ModifierPillStrip(
                modifiers = summary.activeModifiers,
                onAddModifier = { type ->
                    var addedId = 0
                    runGL(onUiDone = {
                        if (addedId != 0) {
                            closeAllSheets()
                            editingModifierId = addedId
                            toast(context.getString(R.string.modifier_added, context.getString(type.titleResource())))
                        } else toast(context.getString(R.string.modifier_add_error))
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
                    editOrReport(context.getString(R.string.modifier_locked)) { NativeEngine.nativeToggleModifier(id, enabled) }
                }
            )

            // Right-aligned live-rotating 3D orientation gizmo, Persp/Ortho & poly health readout
            Box(modifier = Modifier.fillMaxWidth().padding(end = 12.dp, top = 2.dp)) {
                if (compact && showViews) androidx.compose.material3.TextButton(onClick = { showViews = false }) {
                    Text(stringResource(R.string.done))
                }
                if (!compact || showViews) AxisRulerHud(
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
                    modifier = Modifier.align(Alignment.TopEnd).padding(start = if (compact) 96.dp else 0.dp)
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
                Text(toastText ?: "", modifier = Modifier.semantics { liveRegion = LiveRegionMode.Polite }, color = StudioColors.AccentCyan, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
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
            if (!(compact && showViews) && (curModal != null || activeTool.isTransform)) {
                val pillValue = when {
                    curModal != null -> {
                        val unit = if (curModal.kind.unit.isNotEmpty()) " ${curModal.kind.unit}" else ""
                        remember(curModal.primary, unit, androidx.compose.ui.platform.LocalConfiguration.current.locales) {
                            curModal.primary.modelReadout() + unit
                        }
                    }
                    else -> liveValueText ?: when (activeTool) {
                        ToolMode.Move -> "0 m"
                        ToolMode.Rotate -> "0°"
                        else -> "1×"
                    }
                }
                NumericPill(
                    label = curModal?.kind?.label ?: activeTool.label + " " + when {
                        axisLock != AxisLock.Free -> axisLock.label
                        activeTool == ToolMode.Rotate -> "Y"
                        activeTool == ToolMode.Move -> "X"
                        else -> "XYZ"
                    },
                    valueText = pillValue,
                    quantity = when {
                        curModal != null -> if (curModal.kind.unit == "m") Quantity.Length else Quantity.Ratio
                        activeTool == ToolMode.Move -> Quantity.Length
                        activeTool == ToolMode.Rotate -> Quantity.Angle
                        else -> Quantity.Ratio
                    },
                    modalOp = curModal,
                    onScrubStart = { dragStart = modalOp },
                    onScrubDelta = { total ->
                        dragStart?.let { start ->
                            updateModalOp(start.copy(primary = GestureController.modalValue(start, total, snapSettings)))
                        }
                    },
                    onCommitExact = { exact ->
                        if (curModal != null) {
                            updateModalOp(curModal.copy(primary = exact))
                            confirmModalOp()
                        } else if (activeTool.isTransform) {
                            val toolCode = activeTool.code
                            val ax = axisLock.code
                            var applied = false
                            runGL(onUiDone = { toast(if (applied) "Transform applied" else "Cannot apply to this selection") }) {
                                val dx = if (toolCode != 1 || ax in listOf(0,1,4,5)) exact else 0f
                                val dy = if (ax in listOf(2,4,6)) exact else 0f
                                val dz = if (ax in listOf(3,5,6)) exact else 0f
                                applied = NativeEngine.nativeTransformDelta(toolCode, ax, dx, dy, dz)
                            }
                        }
                    },
                    onUpdateModalParam = { updated -> updateModalOp(updated) },
                    onConfirmModal = { confirmModalOp() },
                    onCancelModal = { cancelModalOp() }
                )
            }

            if (editingModifier != null) {
                var confirming by remember(summary.activeObjectId, summary.revision, editingModifier.id) {
                    mutableStateOf(false)
                }
                if (confirming) summary.bakePlan(editingModifier.id)?.let { plan ->
                    com.sazeri.thumbmesh.ui.components.BakeDialog(plan, dismiss = { confirming = false }) {
                        confirming = false
                        checked(context.getString(R.string.modifier_applied), context.getString(R.string.modifier_apply_error)) {
                            plan.allowed && NativeEngine.getSummary().bakePlan(plan.lastId) == plan &&
                                NativeEngine.nativeApplyModifier(plan.lastId)
                        }
                    }
                }
                ModifierInspectorCard(
                    mod = editingModifier,
                    canMoveUp = editingModIdx > 0,
                    canMoveDown = editingModIdx in 0 until summary.activeModifiers.lastIndex,
                    sceneObjects = summary.objects,
                    activeObjectId = summary.activeObjectId,
                    onUpdate = { iA, iB, fA, fB, fC, bA, bB, bC ->
                        editOrReport(context.getString(R.string.modifier_edit_error)) {
                            NativeEngine.nativeUpdateModifierParams(editingModifier.id, iA, iB, fA, fB, fC, bA, bB, bC)
                        }
                    },
                    onToggle = { en ->
                        val error = if (en && editingModifier.type == ModifierType.Boolean)
                            R.string.modifier_edit_error else R.string.modifier_locked
                        editOrReport(context.getString(error)) { NativeEngine.nativeToggleModifier(editingModifier.id, en) }
                    },
                    onReorder = { delta -> editOrReport(context.getString(R.string.modifier_reorder_error)) { NativeEngine.nativeReorderModifier(editingModifier.id, delta) } },
                    onApply = { confirming = true },
                    onDelete = {
                        val id = editingModifier.id
                        var removed = false
                        runGL(onUiDone = {
                            if (removed) editingModifierId = null else toast(context.getString(R.string.modifier_remove_error))
                        }) { removed = NativeEngine.nativeRemoveModifier(id) }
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
                    revision = summary.revision,
                    objects = summary.objects,
                    activeObjectId = summary.activeObjectId,
                    diagnostics = summary.diagnostics,
                    onSelect = { id -> runGL { NativeEngine.nativeSelectObject(id) } },
                    onRename = { id, newName -> editOrReport("Check object lock and name") { NativeEngine.nativeRenameObject(id, newName) } },
                    onToggleVisible = { o -> editOrReport("Cannot change object flags") { NativeEngine.nativeSetObjectFlags(o.id, !o.visible, o.locked) } },
                    onToggleLocked = { o -> editOrReport("Cannot change object flags") { NativeEngine.nativeSetObjectFlags(o.id, o.visible, !o.locked) } },
                    onDuplicate = { id -> checked("Duplicated", "Cannot duplicate") { NativeEngine.nativeDuplicateObject(id) != 0 } },
                    onDelete = { id -> checked("Object deleted", "Check locks and child transforms") { NativeEngine.nativeDeleteObject(id) } },
                    onMergePair = { pId, sId ->
                        checked("Joined objects", "Check modifiers, locks and child transforms") { NativeEngine.nativeMergeObjects(pId, sId) }
                    },
                    onSetParent = { cId, pId ->
                        var ok = false
                        runGL(onUiDone = { toast(if (!ok) "Cannot preserve transform. Check locks, shear and cycles." else if (pId == 0) "Unparented" else "Parented") }) {
                            ok = NativeEngine.nativeSetParent(cId, pId)
                        }
                    },
                    onUpdateTransform = { id, px, py, pz, rx, ry, rz, sx, sy, sz ->
                        checked("Transform updated", "Cannot edit transform") { NativeEngine.nativeSetObjectTransform(id, px, py, pz, rx, ry, rz, sx, sy, sz) }
                    },
                    onSetSmoothShading = { smooth, angle ->
                        editOrReport("Cannot update shading") { NativeEngine.nativeSetSmoothShading(smooth, angle) }
                    },
                    onSetOrigin = { mode ->
                        checked("Origin updated", "Cannot move origin. Check modifiers and locks.") { NativeEngine.nativeSetOrigin(mode) }
                    },
                    onFreezeTransforms = {
                        checked("Transforms frozen", "Cannot freeze. Check modifiers, locks and child transforms.") { NativeEngine.nativeApplyTransforms() }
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
                    onAssignMaterial = { idx -> checked("Material assigned", "Select editable faces or an object") { NativeEngine.nativeAssignMaterial(idx) } },
                    onUpdateMaterial = { idx, r, g, b, met, rough ->
                        editOrReport("Cannot update this material") { NativeEngine.nativeUpdateMaterial(idx, r, g, b, met, rough) }
                    },
                    onAddMaterial = { name, r, g, b, met, rough ->
                        editOrReport("Cannot add material") { NativeEngine.nativeAddMaterial(name, r, g, b, met, rough) >= 0 }
                    },
                    onDeleteMaterial = { idx ->
                        editOrReport("Cannot remove this material") { NativeEngine.nativeDeleteMaterial(idx) }
                    },
                    onDismiss = { showMaterials = false }
                )
            }

            if (!(compact && (showViews || showOutliner || showMeshTools || showMaterials || editingModifier != null || modalOp != null))) BottomToolDock(
                openViews = if (compact) ({ showViews = true }) else null,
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
                onFrameAll = { runGL(refreshSummary = false) { NativeEngine.nativeFrameAll() } },
                pivot = summary.pivotMode.label,
                onPivot = { showPivot = true },
                onShortcuts = { showShortcuts = true },
                snapTarget = snapSettings.moveSnap.label,
                cycleSnapTarget = {
                    val next = snapSettings.copy(enabled = true, moveSnap = snapSettings.moveSnap.next())
                    snapSettings = next
                    runGL(refreshSummary = false) {
                        NativeEngine.nativeSetSnapConfig(true, next.gridStep, next.angleStepDeg)
                        NativeEngine.nativeSetMoveSnap(next.moveSnap.code)
                    }
                    toast("Move snap · ${next.moveSnap.label}")
                },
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
                    checked("Added ${p.label}", "Could not add object") { NativeEngine.nativeAddPrimitive(p.code) != 0 }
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
                    "delete" -> checked("Deleted", "Nothing editable selected") { NativeEngine.nativeDeleteSelection() }
                    "material" -> { closeAllSheets(); showMaterials = true }
                    "select_all" -> runMeshToolAction("sel_all")
                    "move" -> { activeTool = ToolMode.Move; runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(1) } }
                    "rotate" -> { activeTool = ToolMode.Rotate; runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(2) } }
                    "scale" -> { activeTool = ToolMode.Scale; runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(3) } }
                    "duplicate" -> checked("Duplicated", "Cannot duplicate") { NativeEngine.nativeDuplicateObject(summary.activeObjectId) != 0 }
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
