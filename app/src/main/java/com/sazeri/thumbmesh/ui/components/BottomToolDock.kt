package com.sazeri.thumbmesh.ui.components

import com.sazeri.thumbmesh.ui.localized
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import com.sazeri.thumbmesh.R
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.sizeIn
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.RotateRight
import androidx.compose.material.icons.rounded.AddBox
import androidx.compose.material.icons.rounded.Build
import androidx.compose.material.icons.rounded.CenterFocusStrong
import androidx.compose.material.icons.rounded.ContentCut
import androidx.compose.material.icons.rounded.CropFree
import androidx.compose.material.icons.rounded.DeleteOutline
import androidx.compose.material.icons.rounded.Layers
import androidx.compose.material.icons.rounded.OpenWith
import androidx.compose.material.icons.rounded.Palette
import androidx.compose.material.icons.rounded.RoundedCorner
import androidx.compose.material.icons.rounded.SelectAll
import androidx.compose.material.icons.rounded.TouchApp
import androidx.compose.material.icons.rounded.UnfoldMore
import androidx.compose.material.icons.rounded.ZoomOutMap
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.AxisLock
import com.sazeri.thumbmesh.core.PrimitiveType
import com.sazeri.thumbmesh.core.SelectAction
import com.sazeri.thumbmesh.core.SelectMode
import com.sazeri.thumbmesh.core.ToolMode
import com.sazeri.thumbmesh.core.TransformOrientation
import com.sazeri.thumbmesh.ui.theme.StudioColors

@Composable
fun BottomToolDock(
    selectMode: SelectMode,
    selectAction: SelectAction,
    activeTool: ToolMode,
    axisLock: AxisLock,
    orientation: TransformOrientation,
    toolsOpen: Boolean,
    openViews: (() -> Unit)?,
    onSelectMode: (SelectMode) -> Unit,
    onCycleSelectAction: () -> Unit,
    onToolSelected: (ToolMode) -> Unit,
    onCycleAxis: () -> Unit,
    onCycleOrientation: () -> Unit,
    onFrameActive: () -> Unit,
    onFrameAll: () -> Unit,
    pivot: String,
    onPivot: () -> Unit,
    onShortcuts: () -> Unit,
    snapTarget: String,
    cycleSnapTarget: () -> Unit,
    onExtrude: () -> Unit,
    onInset: () -> Unit,
    onBevel: () -> Unit,
    onLoopCut: () -> Unit,
    onToggleMeshTools: () -> Unit,
    onDelete: () -> Unit,
    onAddPrimitive: (PrimitiveType) -> Unit,
    onOpenOutliner: () -> Unit,
    onOpenMaterials: () -> Unit,
    modifier: Modifier = Modifier
) {
    val modeAction = stringResource(R.string.mode_action, selectAction.localized(LocalContext.current))
    val axisAction = stringResource(R.string.axis_action, axisLock.localized(LocalContext.current))
    val orientationAction = stringResource(R.string.orientation_action, orientation.localized(LocalContext.current))
    var addOpen by remember { mutableStateOf(false) }

    Column(
        modifier = modifier
            .fillMaxWidth()
            .padding(horizontal = 10.dp, vertical = 8.dp)
            .clip(RoundedCornerShape(22.dp))
            .background(StudioColors.SurfaceGlass)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(22.dp))
            .padding(horizontal = 10.dp, vertical = 8.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        // Row 1: Selection modes + Multi-Select action + Axis lock + Orientation + Frame
        Row(
            modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(5.dp)
        ) {
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(12.dp))
                    .background(StudioColors.BgDeep)
                    .padding(3.dp),
                horizontalArrangement = Arrangement.spacedBy(2.dp)
            ) {
                SelectMode.entries.forEach { mode ->
                    val isCurrent = mode == selectMode
                    val fullName = stringResource(when (mode) {
                        SelectMode.Object -> R.string.element_object
                        SelectMode.Vertex -> R.string.element_vertex
                        SelectMode.Edge -> R.string.element_edge
                        SelectMode.Face -> R.string.element_face
                    })
                    Box(
                        modifier = Modifier
                            .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                            .clip(RoundedCornerShape(9.dp))
                            .background(if (isCurrent) StudioColors.AccentCyan else Color.Transparent)
                            .semantics { selected = isCurrent; contentDescription = fullName }
                            .clickable(role = Role.Tab) { onSelectMode(mode) }
                            .padding(horizontal = 7.dp, vertical = 7.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = stringResource(when (mode) {
                                SelectMode.Object -> R.string.tab_obj
                                SelectMode.Vertex -> R.string.tab_vert
                                SelectMode.Edge -> R.string.tab_edge
                                SelectMode.Face -> R.string.tab_face
                            }), maxLines = 1,
                            color = if (isCurrent) StudioColors.BgDeep else StudioColors.TextMuted,
                            fontSize = 11.sp,
                            fontWeight = FontWeight.Bold
                        )
                    }
                }
            }

            if (openViews != null) {
                Box(Modifier.sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                    .clip(RoundedCornerShape(10.dp)).background(StudioColors.SurfaceElevated)
                    .clickable(role = Role.Button, onClick = openViews).padding(horizontal = 9.dp),
                    contentAlignment = Alignment.Center) {
                    Text(stringResource(R.string.views), color = StudioColors.TextPrimary, fontSize = 11.sp, maxLines = 1)
                }
            }

            // Multi-select mode chip (1x Replace / +Add / -Sub)
            val actColor = when (selectAction) {
                SelectAction.Replace -> StudioColors.TextMuted
                SelectAction.Add -> StudioColors.AccentGreen
                SelectAction.Subtract -> StudioColors.AccentRed
                SelectAction.Toggle -> StudioColors.AccentCyan
            }
            Box(
                modifier = Modifier
                    .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceElevated)
                    .border(1.dp, actColor.copy(alpha = 0.65f), RoundedCornerShape(10.dp))
                    .semantics { contentDescription = modeAction }
                    .clickable(role = Role.Button, onClick = onCycleSelectAction)
                    .padding(horizontal = 8.dp, vertical = 7.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(if (selectAction == SelectAction.Replace) "1×" else selectAction.localized(LocalContext.current), color = actColor, fontSize = 10.sp, fontWeight = FontWeight.Bold)
            }

            val axisColor = when (axisLock) {
                AxisLock.X, AxisLock.YZ -> StudioColors.AxisX
                AxisLock.Y, AxisLock.XZ -> StudioColors.AxisY
                AxisLock.Z, AxisLock.XY -> StudioColors.AxisZ
                AxisLock.Free -> StudioColors.TextPrimary
            }
            Box(
                modifier = Modifier
                    .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceElevated)
                    .border(1.dp, axisColor.copy(alpha = 0.65f), RoundedCornerShape(10.dp))
                    .semantics { contentDescription = axisAction }
                    .clickable(role = Role.Button, onClick = onCycleAxis)
                    .padding(horizontal = 9.dp, vertical = 7.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(axisLock.localized(LocalContext.current), color = axisColor, fontSize = 10.sp, fontWeight = FontWeight.Bold)
            }

            Box(
                modifier = Modifier
                    .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceElevated)
                    .semantics { contentDescription = orientationAction }
                    .clickable(role = Role.Button, onClick = onCycleOrientation)
                    .padding(horizontal = 7.dp, vertical = 7.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(orientation.localized(LocalContext.current), color = StudioColors.TextMuted, fontSize = 10.sp, fontWeight = FontWeight.Bold)
            }

            Box(
                modifier = Modifier
                    .size(48.dp)
                    .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceElevated)
                    .clickable(onClick = onFrameActive),
                contentAlignment = Alignment.Center
            ) {
                Icon(Icons.Rounded.CenterFocusStrong, contentDescription = stringResource(R.string.frame), tint = StudioColors.TextPrimary, modifier = Modifier.size(17.dp))
            }
            listOf(stringResource(R.string.frame_all) to onFrameAll, stringResource(R.string.pivot_value, pivot) to onPivot, stringResource(R.string.snap_value, snapTarget) to cycleSnapTarget, stringResource(R.string.shortcuts) to onShortcuts).forEach { (label, action) ->
                Box(Modifier.sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                    .clip(RoundedCornerShape(10.dp)).background(StudioColors.SurfaceElevated)
                    .clickable(onClick = action).padding(horizontal = 10.dp), contentAlignment = Alignment.Center) {
                    Text(label, color = StudioColors.TextPrimary, fontSize = 12.sp, maxLines = 1)
                }
            }
        }

        // Row 2: One-handed scrollable thumb studio dock
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            DockButton(stringResource(R.string.select), Icons.Rounded.TouchApp, activeTool == ToolMode.Select) { onToolSelected(ToolMode.Select) }
            DockButton(stringResource(R.string.box), Icons.Rounded.CropFree, activeTool == ToolMode.BoxSelect, StudioColors.AccentCyan) { onToolSelected(ToolMode.BoxSelect) }
            DockButton(stringResource(R.string.move), Icons.Rounded.OpenWith, activeTool == ToolMode.Move, StudioColors.AccentAmber) { onToolSelected(ToolMode.Move) }
            DockButton(stringResource(R.string.rotate), Icons.AutoMirrored.Rounded.RotateRight, activeTool == ToolMode.Rotate, StudioColors.AccentAmber) { onToolSelected(ToolMode.Rotate) }
            DockButton(stringResource(R.string.scale), Icons.Rounded.ZoomOutMap, activeTool == ToolMode.Scale, StudioColors.AccentAmber) { onToolSelected(ToolMode.Scale) }
            if (selectMode == SelectMode.Edge || selectMode == SelectMode.Face) DockButton(stringResource(R.string.extrude), Icons.Rounded.UnfoldMore, false, StudioColors.AccentCyan, onExtrude)
            if (selectMode == SelectMode.Face) DockButton(stringResource(R.string.inset), Icons.Rounded.SelectAll, false, StudioColors.AccentGreen, onInset)
            if (selectMode != SelectMode.Object) DockButton(stringResource(R.string.bevel), Icons.Rounded.RoundedCorner, false, StudioColors.AccentAmber, onBevel)
            DockButton(stringResource(R.string.loop), Icons.Rounded.ContentCut, false, StudioColors.AccentCyan, onLoopCut)
            DockButton(stringResource(R.string.tools), Icons.Rounded.Build, toolsOpen, Color(0xFFA78BFA), onToggleMeshTools)

            Box {
                DockButton(stringResource(R.string.add), Icons.Rounded.AddBox, false, StudioColors.AccentGreen) { addOpen = true }
                DropdownMenu(expanded = addOpen, onDismissRequest = { addOpen = false }) {
                    PrimitiveType.entries.forEach { p ->
                        DropdownMenuItem(text = { Text(p.localized(LocalContext.current)) }, onClick = { addOpen = false; onAddPrimitive(p) })
                    }
                }
            }

            DockButton(stringResource(R.string.scene), Icons.Rounded.Layers, false, StudioColors.TextPrimary, onOpenOutliner)
            DockButton(stringResource(R.string.color), Icons.Rounded.Palette, false, Color(0xFFFB923C), onOpenMaterials)
            DockButton(stringResource(R.string.delete), Icons.Rounded.DeleteOutline, false, StudioColors.AccentRed, onDelete)
        }
    }
}

@Composable
private fun DockButton(
    label: String,
    icon: ImageVector,
    active: Boolean,
    tint: Color = StudioColors.AccentCyan,
    onClick: () -> Unit
) {
    val bg = if (active) tint.copy(alpha = 0.22f) else StudioColors.SurfaceElevated.copy(alpha = 0.85f)
    val border = if (active) tint else Color.Transparent
    val iconColor = if (active) tint else StudioColors.TextPrimary

    Column(
        modifier = Modifier
            .sizeIn(minWidth = 56.dp, minHeight = 52.dp)
            .clip(RoundedCornerShape(14.dp))
            .background(bg)
            .border(1.5.dp, border, RoundedCornerShape(14.dp))
            .semantics { if (active) selected = true }
            .clickable(role = Role.Button, onClick = onClick)
            .padding(horizontal = 7.dp, vertical = 3.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center
    ) {
        Icon(icon, contentDescription = null, tint = iconColor, modifier = Modifier.size(19.dp))
        Text(label, maxLines = 1, color = if (active) tint else StudioColors.TextMuted, fontSize = 10.sp, fontWeight = FontWeight.Medium)
    }
}
