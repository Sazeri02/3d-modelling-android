package com.sazeri.thumbmesh.ui

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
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
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import com.sazeri.thumbmesh.core.AxisLock
import com.sazeri.thumbmesh.core.GestureController
import com.sazeri.thumbmesh.core.ModifierDto
import com.sazeri.thumbmesh.core.ModifierType
import com.sazeri.thumbmesh.core.NativeEngine
import com.sazeri.thumbmesh.core.ProjectRepository
import com.sazeri.thumbmesh.core.SceneSummary
import com.sazeri.thumbmesh.core.SelectMode
import com.sazeri.thumbmesh.core.ShadingMode
import com.sazeri.thumbmesh.core.SnapSettings
import com.sazeri.thumbmesh.core.ToolMode
import com.sazeri.thumbmesh.gl.ViewportView
import com.sazeri.thumbmesh.ui.components.AxisRulerHud
import com.sazeri.thumbmesh.ui.components.BottomToolDock
import com.sazeri.thumbmesh.ui.components.MagnifierLoupe
import com.sazeri.thumbmesh.ui.components.MaterialSheet
import com.sazeri.thumbmesh.ui.components.ModifierInspectorCard
import com.sazeri.thumbmesh.ui.components.ModifierPillStrip
import com.sazeri.thumbmesh.ui.components.NumericPill
import com.sazeri.thumbmesh.ui.components.OutlinerSheet
import com.sazeri.thumbmesh.ui.components.RadialPieMenu
import com.sazeri.thumbmesh.ui.components.TopBar
import com.sazeri.thumbmesh.ui.theme.StudioColors
import kotlinx.coroutines.delay

@Composable
fun EditorScreen(
    repo: ProjectRepository,
    currentFileName: String,
    summary: SceneSummary,
    onRefreshSummary: () -> Unit,
    onOpenGallery: () -> Unit,
    onImportModel: () -> Unit
) {
    val context = LocalContext.current
    var glView by remember { mutableStateOf<ViewportView?>(null) }

    var activeTool by remember { mutableStateOf(ToolMode.Select) }
    var axisLock by remember { mutableStateOf(AxisLock.Free) }
    var shadingMode by remember { mutableStateOf(ShadingMode.PBR) }
    var wireOverlay by remember { mutableStateOf(true) }
    var snapSettings by remember { mutableStateOf(SnapSettings()) }

    var radialVisible by remember { mutableStateOf(false) }
    var radialX by remember { mutableFloatStateOf(0f) }
    var radialY by remember { mutableFloatStateOf(0f) }

    var loupeVisible by remember { mutableStateOf(false) }
    var loupeX by remember { mutableFloatStateOf(0f) }
    var loupeY by remember { mutableFloatStateOf(0f) }

    var liveValueText by remember { mutableStateOf<String?>(null) }
    var activeOpValue by remember { mutableFloatStateOf(0.45f) }
    var activeOpLabel by remember { mutableStateOf<String?>(null) }

    var toastText by remember { mutableStateOf<String?>(null) }
    var showOutliner by remember { mutableStateOf(false) }
    var showMaterials by remember { mutableStateOf(false) }
    var editingModifierId by remember { mutableStateOf<Int?>(null) }

    val editingModifier: ModifierDto? = summary.activeModifiers.firstOrNull { it.id == editingModifierId }

    fun toast(msg: String) { toastText = msg }

    fun runGL(block: () -> Unit) {
        val v = glView
        if (v != null) {
            v.queueEvent {
                block()
                v.post { onRefreshSummary() }
            }
        } else {
            block()
            onRefreshSummary()
        }
    }

    LaunchedEffect(toastText) {
        if (toastText != null) {
            delay(1700)
            toastText = null
        }
    }

    // Keep ViewportView synced with current UI tool/mode state
    LaunchedEffect(activeTool, summary.selectMode, axisLock, snapSettings, glView) {
        glView?.let { v ->
            v.activeTool = activeTool
            v.selectMode = summary.selectMode
            v.axisLock = axisLock
            v.snapSettings = snapSettings
        }
    }

    Box(modifier = Modifier.fillMaxSize().background(StudioColors.BgDeep)) {
        // Full-bleed OpenGL ES 3.2 Viewport
        AndroidView(
            modifier = Modifier.fillMaxSize(),
            factory = { ctx ->
                ViewportView(
                    context = ctx,
                    onStateChanged = { onRefreshSummary() },
                    onRadialMenu = { show, x, y ->
                        radialX = x; radialY = y; radialVisible = show
                    },
                    onLoupeChanged = { show, x, y ->
                        loupeX = x; loupeY = y; loupeVisible = show
                    },
                    onLiveValue = { txt -> liveValueText = txt },
                    onToast = { msg -> toast(msg) }
                ).also { glView = it }
            }
        )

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
                onOpenGallery = {
                    runGL { repo.saveCurrent(currentFileName) }
                    onOpenGallery()
                },
                onUndo = { runGL { if (NativeEngine.nativeUndo()) toast("Undo") } },
                onRedo = { runGL { if (NativeEngine.nativeRedo()) toast("Redo") } },
                onCycleShading = {
                    val next = shadingMode.next()
                    shadingMode = next
                    runGL { NativeEngine.nativeSetShadingMode(next.code) }
                },
                onToggleWire = {
                    wireOverlay = !wireOverlay
                    runGL { NativeEngine.nativeSetViewportFlags(true, wireOverlay, false) }
                },
                onExportGLB = {
                    val ok = repo.exportAndShare(summary.name, "glb")
                    toast(if (ok) "Exported GLB" else "Export failed")
                },
                onExportOBJ = {
                    val ok = repo.exportAndShare(summary.name, "obj")
                    toast(if (ok) "Exported OBJ + MTL" else "Export failed")
                },
                onImportModel = onImportModel,
                onSave = {
                    runGL {
                        val ok = repo.saveCurrent(currentFileName)
                        toast(if (ok) "Saved locally" else "Save failed")
                    }
                }
            )

            ModifierPillStrip(
                modifiers = summary.activeModifiers,
                onAddModifier = { type ->
                    runGL {
                        val id = NativeEngine.nativeAddModifier(type.code)
                        if (id != 0) editingModifierId = id
                        toast("Added ${type.label}")
                    }
                },
                onSelectModifier = { mod ->
                    editingModifierId = if (editingModifierId == mod.id) null else mod.id
                    showOutliner = false
                    showMaterials = false
                },
                onToggleModifier = { id, enabled ->
                    runGL { NativeEngine.nativeToggleModifier(id, enabled) }
                }
            )

            // Right-aligned mini axis gizmo & poly readout
            Box(modifier = Modifier.fillMaxWidth().padding(end = 12.dp, top = 2.dp)) {
                AxisRulerHud(
                    totalTriangles = summary.totalTriangles,
                    totalVertices = summary.totalVertices,
                    snapSettings = snapSettings,
                    onToggleSnap = {
                        val next = snapSettings.copy(enabled = !snapSettings.enabled)
                        snapSettings = next
                        runGL { NativeEngine.nativeSetSnapConfig(next.enabled, next.gridStep, next.angleStepDeg) }
                    },
                    onViewPreset = { preset -> runGL { NativeEngine.nativeSetViewPreset(preset) } },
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

        // Bottom HUD Stack (Numeric pill + sheets + dock)
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .align(Alignment.BottomCenter)
                .systemBarsPadding(),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            // Live drag readout OR scrubbable op numeric pill
            if (liveValueText != null || activeOpLabel != null) {
                NumericPill(
                    label = activeOpLabel ?: activeTool.label,
                    valueText = liveValueText ?: "%.2f".format(activeOpValue),
                    onScrubDelta = { dx ->
                        val next = (activeOpValue + dx * 0.005f).coerceIn(0.05f, 3.0f)
                        activeOpValue = next
                    },
                    onCommitExact = { exact ->
                        activeOpValue = exact
                        when (activeOpLabel) {
                            "Extrude" -> runGL { NativeEngine.nativeExtrude(exact, axisLock.code) }
                            "Inset" -> runGL { NativeEngine.nativeInset(exact.coerceIn(0.05f, 0.9f)) }
                            "Bevel" -> runGL { NativeEngine.nativeBevel(exact.coerceIn(0.01f, 0.4f), 2) }
                            else -> runGL { NativeEngine.nativeTransformDelta(activeTool.code, axisLock.code, exact, 0f, 0f) }
                        }
                        activeOpLabel = null
                    }
                )
            }

            if (editingModifier != null) {
                ModifierInspectorCard(
                    mod = editingModifier,
                    sceneObjects = summary.objects,
                    activeObjectId = summary.activeObjectId,
                    onUpdate = { iA, iB, fA, fB, bA, bB, bC ->
                        runGL { NativeEngine.nativeUpdateModifierParams(editingModifier.id, iA, iB, fA, fB, bA, bB, bC) }
                    },
                    onToggle = { en -> runGL { NativeEngine.nativeToggleModifier(editingModifier.id, en) } },
                    onApply = {
                        runGL {
                            NativeEngine.nativeApplyModifier(editingModifier.id)
                            editingModifierId = null
                            toast("Modifier applied")
                        }
                    },
                    onDelete = {
                        runGL {
                            NativeEngine.nativeRemoveModifier(editingModifier.id)
                            editingModifierId = null
                        }
                    },
                    onDismiss = { editingModifierId = null }
                )
            }

            if (showOutliner) {
                OutlinerSheet(
                    objects = summary.objects,
                    activeObjectId = summary.activeObjectId,
                    onSelect = { id -> runGL { NativeEngine.nativeSelectObject(id) } },
                    onToggleVisible = { o -> runGL { NativeEngine.nativeSetObjectFlags(o.id, !o.visible, o.locked) } },
                    onToggleLocked = { o -> runGL { NativeEngine.nativeSetObjectFlags(o.id, o.visible, !o.locked) } },
                    onDuplicate = { id -> runGL { NativeEngine.nativeDuplicateObject(id); toast("Duplicated") } },
                    onDelete = { id -> runGL { NativeEngine.nativeDeleteObject(id) } },
                    onMergeActive = { id -> runGL { if (NativeEngine.nativeMergeWithNext(id)) toast("Merged objects") } },
                    onDismiss = { showOutliner = false }
                )
            }

            if (showMaterials) {
                MaterialSheet(
                    materials = summary.materials,
                    onAssignMaterial = { idx -> runGL { NativeEngine.nativeAssignMaterial(idx); toast("Color assigned") } },
                    onUpdateMaterial = { idx, r, g, b, met, rough ->
                        runGL { NativeEngine.nativeUpdateMaterial(idx, r, g, b, met, rough) }
                    },
                    onAddMaterial = { name, r, g, b, met, rough ->
                        runGL { NativeEngine.nativeAddMaterial(name, r, g, b, met, rough) }
                    },
                    onDismiss = { showMaterials = false }
                )
            }

            BottomToolDock(
                selectMode = summary.selectMode,
                activeTool = activeTool,
                axisLock = axisLock,
                onSelectMode = { mode ->
                    runGL { NativeEngine.nativeSetSelectMode(mode.code) }
                    if (activeTool.isTransform && mode == SelectMode.Object) {
                        toast("Drag canvas to ${activeTool.label.lowercase()} object")
                    }
                },
                onToolSelected = { tool ->
                    activeTool = tool
                    activeOpLabel = if (tool.isTransform) tool.label else null
                },
                onCycleAxis = {
                    val next = axisLock.next()
                    axisLock = next
                    runGL { NativeEngine.nativeSetAxisGuide(next.code) }
                    toast("Axis: ${next.label}")
                },
                onFrameActive = { runGL { NativeEngine.nativeFrameActive() } },
                onExtrude = {
                    activeOpLabel = "Extrude"
                    runGL { toast(if (NativeEngine.nativeExtrude(activeOpValue, axisLock.code)) "Extruded" else "Select faces/edges") }
                },
                onInset = {
                    activeOpLabel = "Inset"
                    runGL { toast(if (NativeEngine.nativeInset(0.32f)) "Inset faces" else "Select faces first") }
                },
                onBevel = {
                    activeOpLabel = "Bevel"
                    runGL { toast(if (NativeEngine.nativeBevel(0.08f, 2)) "Beveled" else "Select edges/faces") }
                },
                onLoopCut = {
                    runGL { toast(if (NativeEngine.nativeLoopCut(0.5f)) "Loop cut added" else "Pick quad edge") }
                },
                onSubdivide = {
                    runGL { toast(if (NativeEngine.nativeSubdivide(1)) "Subdivided" else "Empty mesh") }
                },
                onDelete = {
                    runGL { toast(if (NativeEngine.nativeDeleteSelection()) "Deleted" else "Nothing selected") }
                },
                onAddPrimitive = { p ->
                    runGL {
                        NativeEngine.nativeAddPrimitive(p.code)
                        toast("Added ${p.label}")
                    }
                },
                onOpenOutliner = {
                    showOutliner = !showOutliner
                    showMaterials = false
                    editingModifierId = null
                },
                onOpenMaterials = {
                    showMaterials = !showMaterials
                    showOutliner = false
                    editingModifierId = null
                }
            )
        }

        // Precision floating offset loupe (vertex/edge selection hold)
        MagnifierLoupe(
            visible = loupeVisible,
            touchX = loupeX,
            touchY = loupeY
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
                    "extrude" -> runGL { NativeEngine.nativeExtrude(0.45f, axisLock.code); toast("Extruded") }
                    "inset" -> runGL { NativeEngine.nativeInset(0.32f); toast("Inset") }
                    "bevel" -> runGL { NativeEngine.nativeBevel(0.08f, 2); toast("Beveled") }
                    "loopcut" -> runGL { NativeEngine.nativeLoopCut(0.5f); toast("Loop cut") }
                    "subdivide" -> runGL { NativeEngine.nativeSubdivide(1); toast("Subdivided") }
                    "bridge" -> runGL { toast(if (NativeEngine.nativeBridgeEdges()) "Bridged" else "Select 2 edges") }
                    "merge" -> runGL { toast(if (NativeEngine.nativeMergeVertices()) "Merged verts" else "Select 2+ verts") }
                    "delete" -> runGL { NativeEngine.nativeDeleteSelection(); toast("Deleted") }
                    "material" -> { showMaterials = true; showOutliner = false }
                    "select_all" -> runGL { NativeEngine.nativeSelectAll(); toast("Selected all") }
                    "move" -> activeTool = ToolMode.Move
                    "rotate" -> activeTool = ToolMode.Rotate
                    "scale" -> activeTool = ToolMode.Scale
                    "duplicate" -> runGL { NativeEngine.nativeDuplicateObject(summary.activeObjectId); toast("Duplicated") }
                    "mirror" -> runGL {
                        val id = NativeEngine.nativeAddModifier(ModifierType.Mirror.code)
                        editingModifierId = id
                        toast("Added Mirror")
                    }
                }
            }
        )
    }

    // Keep context referenced cleanly
    @Suppress("UNUSED_EXPRESSION")
    context
}
