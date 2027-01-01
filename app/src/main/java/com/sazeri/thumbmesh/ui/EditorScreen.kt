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
import com.sazeri.thumbmesh.ui.components.BakeDialog
import com.sazeri.thumbmesh.ui.components.StackTransform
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
            toast(context.getString(R.string.finish_preview))
            return
        }
        val title = summary.name
        toast(context.getString(R.string.preparing_export, format.uppercase()))
        scope.launch {
            val result = withContext(Dispatchers.IO) { repo.exportToFile(currentFileName, title, format) }
            if (result == null) {
                toast(context.getString(R.string.export_failed))
                return@launch
            }
            try {
                repo.shareExportedFile(result)
                toast(context.getString(R.string.share_target))
            } catch (e: android.content.ActivityNotFoundException) {
                toast(context.getString(R.string.share_unavailable))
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
            toast(context.getString(R.string.viewport_starting))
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
                    toast(context.getString(R.string.scrub_hint))
                } else {
                    toast(if (kind == ModalOpKind.Extrude) context.getString(R.string.extrude_unavailable)
                        else context.getString(R.string.select_first))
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
                        context.getString(R.string.extrude_invalid) else context.getString(R.string.preview_adjust))
                }
            }
        }
    }

    fun confirmModalOp() {
        val cur = modalOp ?: return
        modalOp = null
        var applied = false
        runGL(onUiDone = { toast(if (applied) context.getString(R.string.operation_applied, cur.kind.localized(context)) else context.getString(R.string.preview_rejected)) }) {
            applied = NativeEngine.nativeCommitSession()
        }
    }

    fun cancelModalOp() {
        if (modalOp == null) return
        modalOp = null
        runGL(onUiDone = { toast(context.getString(R.string.cancelled)) }) {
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
                            toast(context.getString(R.string.keep_open))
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
            } else toast(context.getString(R.string.autosave_failed))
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
                "fill" -> if (NativeEngine.nativeFillSelection()) context.getString(R.string.face_filled) else context.getString(R.string.fill_selection)
                "connect" -> if (NativeEngine.nativeConnectVertices()) context.getString(R.string.connected) else context.getString(R.string.connect_selection)
                "dissolve" -> if (NativeEngine.nativeDissolveEdges()) context.getString(R.string.dissolved) else context.getString(R.string.interior_selection)
                "subdiv_cc" -> if (NativeEngine.nativeSubdivide(1, simple = false)) context.getString(R.string.subdivided) else context.getString(R.string.empty_mesh)
                "subdiv_simple" -> if (NativeEngine.nativeSubdivide(1, simple = true)) context.getString(R.string.subdivided_simple) else context.getString(R.string.empty_mesh)
                "quadrangulate" -> if (NativeEngine.nativeQuadrangulate(40f)) context.getString(R.string.quads_created) else context.getString(R.string.no_pairs)
                "triangulate" -> if (NativeEngine.nativeTriangulate()) context.getString(R.string.triangulated) else context.getString(R.string.already_triangles)
                "smooth" -> if (NativeEngine.nativeSmoothSelection(3, 0.45f)) context.getString(R.string.smoothed) else context.getString(R.string.none_selected)
                "flatten" -> if (NativeEngine.nativeFlattenSelection(axisLock.code)) context.getString(R.string.flattened) else context.getString(R.string.two_elements)
                "merge" -> if (NativeEngine.nativeMergeVertices(-1f)) context.getString(R.string.merged) else context.getString(R.string.two_vertices)
                "symmetrize_x" -> if (NativeEngine.nativeSymmetrize(0)) context.getString(R.string.symmetrized) else context.getString(R.string.symmetry_failed)
                "separate" -> if (NativeEngine.nativeSeparateSelection() != 0) context.getString(R.string.separated) else context.getString(R.string.subset_required)
                "dup_faces" -> if (NativeEngine.nativeDuplicateFaces()) context.getString(R.string.faces_duplicated) else context.getString(R.string.faces_required)
                "flip_normals" -> if (NativeEngine.nativeFlipNormals()) context.getString(R.string.normals_flipped) else context.getString(R.string.no_faces)
                "recalc_normals" -> context.getString(if (NativeEngine.nativeRecalculateNormals())
                    R.string.normals_updated else R.string.surface_no_change)
                "repair" -> context.getString(when (NativeEngine.nativeRepairMesh()) {
                    -2 -> R.string.surface_live_stack
                    -1 -> R.string.surface_no_change
                    0 -> R.string.surface_no_fixes
                    else -> R.string.surface_repaired
                })
                "crease_full" -> if (NativeEngine.nativeSetEdgeCrease(1f)) context.getString(R.string.crease_full_done) else context.getString(R.string.edges_required)
                "crease_half" -> if (NativeEngine.nativeSetEdgeCrease(0.5f)) context.getString(R.string.crease_half_done) else context.getString(R.string.edges_required)
                "crease_clear" -> if (NativeEngine.nativeSetEdgeCrease(0f)) context.getString(R.string.crease_removed) else context.getString(R.string.edges_required)
                "sharp_on" -> if (NativeEngine.nativeSetEdgeSharp(true)) context.getString(R.string.sharp_marked) else context.getString(R.string.edges_required)
                "sharp_off" -> if (NativeEngine.nativeSetEdgeSharp(false)) context.getString(R.string.sharp_removed) else context.getString(R.string.edges_required)
                "uv_box" -> if (NativeEngine.nativeProjectUVs(0, 1f)) context.getString(R.string.uv_box_done) else context.getString(R.string.operation_failed)
                "uv_planar" -> if (NativeEngine.nativeProjectUVs(1, 1f)) context.getString(R.string.uv_planar_done) else context.getString(R.string.operation_failed)
                "uv_cyl" -> if (NativeEngine.nativeProjectUVs(2, 1f)) context.getString(R.string.uv_cylinder_done) else context.getString(R.string.operation_failed)
                "uv_sphere" -> if (NativeEngine.nativeProjectUVs(3, 1f)) context.getString(R.string.uv_sphere_done) else context.getString(R.string.operation_failed)
                "sel_all" -> { NativeEngine.nativeSelectAll(); context.getString(R.string.selected_all) }
                "sel_clear" -> { NativeEngine.nativeClearSelection(); context.getString(R.string.selected_none) }
                "sel_invert" -> { NativeEngine.nativeInvertSelection(); context.getString(R.string.inverted) }
                "sel_grow" -> if (NativeEngine.nativeGrowSelection()) context.getString(R.string.expanded) else context.getString(R.string.max_selection)
                "sel_shrink" -> if (NativeEngine.nativeShrinkSelection()) context.getString(R.string.shrunk) else context.getString(R.string.min_selection)
                "sel_coplanar" -> if (NativeEngine.nativeSelectCoplanar(12f)) context.getString(R.string.selected_plane) else context.getString(R.string.seed_required)
                "sel_boundary" -> if (NativeEngine.nativeSelectBoundary()) context.getString(R.string.selected_boundary) else context.getString(R.string.closed_mesh)
                "sel_sharp" -> if (NativeEngine.nativeSelectSharp(35f)) context.getString(R.string.selected_sharp) else context.getString(R.string.no_sharp)
                "sel_nonmanifold" -> if (NativeEngine.nativeSelectNonManifold()) context.getString(R.string.selected_nonmanifold) else context.getString(R.string.no_nonmanifold)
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
            title = { Text(if (bisect) context.getString(R.string.bisect_title) else context.getString(R.string.bridge)) },
            text = {
                if (bisect) Column {
                    androidx.compose.material3.TextButton(onClick = { side = (side+1)%3 }) {
                        Text(listOf(context.getString(R.string.keep_both),context.getString(R.string.keep_positive),context.getString(R.string.keep_negative))[side])
                    }
                    if (side!=0) androidx.compose.material3.TextButton(onClick = { cap = !cap }) {
                        Text(if (cap) context.getString(R.string.cap_on) else context.getString(R.string.cap_off))
                    }
                } else androidx.compose.material3.OutlinedTextField(value = input, onValueChange = { input=it },
                    singleLine = true, isError = !valid, label = { Text(context.getString(R.string.segment_range)) })
            },
            confirmButton = { androidx.compose.material3.TextButton(enabled=valid, onClick = {
                parameterTool=null
                checked(context.getString(R.string.edit_done), context.getString(R.string.check_selection)) {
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
        checked(context.getString(R.string.pivot_done), context.getString(R.string.pivot_failed)) { NativeEngine.nativeSetPivotPoint(coords[0], coords[1], coords[2]) }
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
                    runGL(onUiDone = { if (undone) toast(if (lbl.isNotBlank()) context.getString(R.string.undo_step, lbl.localizedHistory(context)) else context.getString(R.string.undo)) }) {
                        undone = NativeEngine.nativeUndo()
                    }
                },
                onRedo = {
                    cancelModalOp()
                    var redone = false
                    val lbl = summary.redoLabel
                    runGL(onUiDone = { if (redone) toast(if (lbl.isNotBlank()) context.getString(R.string.redo_step, lbl.localizedHistory(context)) else context.getString(R.string.redo)) }) {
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
                    if (modalOp != null) toast(context.getString(R.string.finish_preview)) else onImportModel()
                },
                onSave = {
                    scope.launch {
                        val ok = withContext(Dispatchers.IO) { repo.saveCurrent(currentFileName) }
                        toast(if (ok) context.getString(R.string.saved_edits) else context.getString(R.string.save_failed))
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
                        toast(context.getString(R.string.snap_step_value, nextStep))
                    },
                    onToggleOrtho = {
                        var isOrtho = false
                        runGL(onUiDone = { toast(if (isOrtho) context.getString(R.string.orthographic) else context.getString(R.string.perspective)) }) {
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
            val panelOpen = showOutliner || showMeshTools || showMaterials || editingModifier != null
            if (!panelOpen && !(compact && showViews) && (curModal != null || activeTool.isTransform)) {
                val pillValue = when {
                    curModal != null -> {
                        val unit = if (curModal.kind.unit.isNotEmpty()) " ${curModal.kind.unit}" else ""
                        remember(curModal.primary, unit, androidx.compose.ui.platform.LocalConfiguration.current.locales) {
                            curModal.primary.modelReadout(context.resources.configuration.locales[0]) + unit
                        }
                    }
                    else -> liveValueText ?: when (activeTool) {
                        ToolMode.Move -> "0 m"
                        ToolMode.Rotate -> "0°"
                        else -> "1×"
                    }
                }
                NumericPill(
                    label = curModal?.kind?.localized(context) ?: activeTool.localized(context) + " " + when {
                        axisLock != AxisLock.Free -> axisLock.localized(context)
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
                            runGL(onUiDone = { toast(if (applied) context.getString(R.string.transform_applied) else context.getString(R.string.cannot_apply)) }) {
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
                    BakeDialog(plan, dismiss = { confirming = false }) {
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
                var pending by remember(summary.activeObjectId, summary.revision) {
                    mutableStateOf<StackTransform?>(null)
                }
                val active = summary.activeObject
                val fullStack = summary.activeModifiers.lastOrNull()?.let { summary.bakePlan(it.id) }
                fun requestTransform(action: StackTransform) {
                    val freeze = action == StackTransform.Freeze
                    when {
                        active == null || active.locked -> toast(context.getString(R.string.bake_transform_error))
                        active.modifierCount > 0 || fullStack != null -> {
                            if (fullStack != null && fullStack.steps.size == active.modifierCount) pending = action
                            else toast(context.getString(R.string.bake_transform_error))
                        }
                        freeze -> checked(context.getString(R.string.frozen), context.getString(R.string.freeze_error)) {
                            NativeEngine.nativeApplyTransforms()
                        }
                        else -> checked(context.getString(R.string.origin_done), context.getString(R.string.origin_error)) {
                            NativeEngine.nativeSetOrigin(action.originMode)
                        }
                    }
                }
                if (active != null && fullStack != null) pending?.let { action ->
                    BakeDialog(fullStack, dismiss = { pending = null }, transform = action, objectName = active.name) {
                        pending = null
                        val success = if (action == StackTransform.Freeze) R.string.frozen else R.string.origin_done
                        checked(context.getString(success), context.getString(R.string.bake_transform_error)) {
                            fullStack.allowed && NativeEngine.nativeBakeAndTransform(
                                fullStack.objectId, fullStack.revision, fullStack.lastId, action.originMode
                            )
                        }
                    }
                }
                OutlinerSheet(
                    revision = summary.revision,
                    objects = summary.objects,
                    activeObjectId = summary.activeObjectId,
                    diagnostics = summary.diagnostics,
                    onSelect = { id -> runGL { NativeEngine.nativeSelectObject(id) } },
                    onRename = { id, newName -> editOrReport(context.getString(R.string.check_name)) { NativeEngine.nativeRenameObject(id, newName) } },
                    onToggleVisible = { o -> editOrReport(context.getString(R.string.flags_error)) { NativeEngine.nativeSetObjectFlags(o.id, !o.visible, o.locked) } },
                    onToggleLocked = { o -> editOrReport(context.getString(R.string.flags_error)) { NativeEngine.nativeSetObjectFlags(o.id, o.visible, !o.locked) } },
                    onDuplicate = { id -> checked(context.getString(R.string.duplicated), context.getString(R.string.duplicate_error)) { NativeEngine.nativeDuplicateObject(id) != 0 } },
                    onDelete = { id -> checked(context.getString(R.string.object_deleted), context.getString(R.string.child_locks)) { NativeEngine.nativeDeleteObject(id) } },
                    onMergePair = { pId, sId ->
                        checked(context.getString(R.string.joined), context.getString(R.string.join_error)) { NativeEngine.nativeMergeObjects(pId, sId) }
                    },
                    onSetParent = { cId, pId ->
                        var ok = false
                        runGL(onUiDone = { toast(if (!ok) context.getString(R.string.parent_error) else if (pId == 0) context.getString(R.string.unparented) else context.getString(R.string.parented)) }) {
                            ok = NativeEngine.nativeSetParent(cId, pId)
                        }
                    },
                    onUpdateTransform = { id, px, py, pz, rx, ry, rz, sx, sy, sz ->
                        checked(context.getString(R.string.transform_updated), context.getString(R.string.transform_error)) { NativeEngine.nativeSetObjectTransform(id, px, py, pz, rx, ry, rz, sx, sy, sz) }
                    },
                    onSetSmoothShading = { smooth, angle ->
                        editOrReport(context.getString(R.string.shading_error)) { NativeEngine.nativeSetSmoothShading(smooth, angle) }
                    },
                    onTransform = ::requestTransform,
                    onRepairMesh = {
                        runMeshToolAction("repair")
                    },
                    onDismiss = { showOutliner = false }
                )
            }

            if (showMaterials) {
                MaterialSheet(
                    materials = summary.materials,
                    onAssignMaterial = { idx -> checked(context.getString(R.string.assigned), context.getString(R.string.material_required)) { NativeEngine.nativeAssignMaterial(idx) } },
                    onUpdateMaterial = { idx, r, g, b, met, rough ->
                        editOrReport(context.getString(R.string.update_material_error)) { NativeEngine.nativeUpdateMaterial(idx, r, g, b, met, rough) }
                    },
                    onAddMaterial = { name, r, g, b, met, rough ->
                        editOrReport(context.getString(R.string.add_material_error)) { NativeEngine.nativeAddMaterial(name, r, g, b, met, rough) >= 0 }
                    },
                    onDeleteMaterial = { idx ->
                        editOrReport(context.getString(R.string.delete_material_error)) { NativeEngine.nativeDeleteMaterial(idx) }
                    },
                    onDismiss = { showMaterials = false }
                )
            }

            if (!panelOpen && !(compact && (showViews || modalOp != null))) BottomToolDock(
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
                    toast(context.getString(R.string.mode_action, next.localized(context)))
                },
                onToolSelected = { tool ->
                    cancelModalOp()
                    activeTool = tool
                    runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(tool.code) }
                    if (tool == ToolMode.BoxSelect) toast(context.getString(R.string.box_hint))
                },
                onCycleAxis = {
                    val next = axisLock.next()
                    axisLock = next
                    runGL(refreshSummary = false) { NativeEngine.nativeSetAxisGuide(next.code) }
                    toast(context.getString(R.string.axis_action, next.localized(context)))
                },
                onCycleOrientation = {
                    val next = summary.orientation.next()
                    runGL(onUiDone = { toast(context.getString(R.string.orientation_action, next.localized(context))) }) {
                        NativeEngine.nativeSetOrientationMode(next.code)
                    }
                },
                onFrameActive = { runGL(refreshSummary = false) { NativeEngine.nativeFrameActive() } },
                onFrameAll = { runGL(refreshSummary = false) { NativeEngine.nativeFrameAll() } },
                pivot = summary.pivotMode.localized(context),
                onPivot = { showPivot = true },
                onShortcuts = { showShortcuts = true },
                snapTarget = snapSettings.moveSnap.localized(context),
                cycleSnapTarget = {
                    val next = snapSettings.copy(enabled = true, moveSnap = snapSettings.moveSnap.next())
                    snapSettings = next
                    runGL(refreshSummary = false) {
                        NativeEngine.nativeSetSnapConfig(true, next.gridStep, next.angleStepDeg)
                        NativeEngine.nativeSetMoveSnap(next.moveSnap.code)
                    }
                    toast(context.getString(R.string.snap_value, next.moveSnap.localized(context)))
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
                    runGL(onUiDone = { toast(if (ok) context.getString(R.string.deleted) else context.getString(R.string.none_selected)) }) {
                        ok = NativeEngine.nativeDeleteSelection()
                    }
                },
                onAddPrimitive = { p ->
                    cancelModalOp()
                    checked(context.getString(R.string.primitive_added, p.localized(context)), context.getString(R.string.primitive_error)) { NativeEngine.nativeAddPrimitive(p.code) != 0 }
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
                    "delete" -> checked(context.getString(R.string.deleted), context.getString(R.string.nothing_editable)) { NativeEngine.nativeDeleteSelection() }
                    "material" -> { closeAllSheets(); showMaterials = true }
                    "select_all" -> runMeshToolAction("sel_all")
                    "move" -> { activeTool = ToolMode.Move; runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(1) } }
                    "rotate" -> { activeTool = ToolMode.Rotate; runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(2) } }
                    "scale" -> { activeTool = ToolMode.Scale; runGL(refreshSummary = false) { NativeEngine.nativeSetActiveTool(3) } }
                    "duplicate" -> checked(context.getString(R.string.duplicated), context.getString(R.string.duplicate_error)) { NativeEngine.nativeDuplicateObject(summary.activeObjectId) != 0 }
                    "mirror" -> {
                        var id = 0
                        runGL(onUiDone = { if (id != 0) { closeAllSheets(); editingModifierId = id; toast(context.getString(R.string.mirror_added)) } }) {
                            id = NativeEngine.nativeAddModifier(ModifierType.Mirror.code)
                        }
                    }
                }
            }
        )
    }
}
