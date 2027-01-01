package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.RotateRight
import androidx.compose.material.icons.rounded.AddBox
import androidx.compose.material.icons.rounded.CenterFocusStrong
import androidx.compose.material.icons.rounded.ContentCut
import androidx.compose.material.icons.rounded.DeleteOutline
import androidx.compose.material.icons.rounded.Grain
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
import com.sazeri.thumbmesh.core.SelectMode
import com.sazeri.thumbmesh.core.ToolMode
import com.sazeri.thumbmesh.ui.theme.StudioColors

@Composable
fun BottomToolDock(
    selectMode: SelectMode,
    activeTool: ToolMode,
    axisLock: AxisLock,
    onSelectMode: (SelectMode) -> Unit,
    onToolSelected: (ToolMode) -> Unit,
    onCycleAxis: () -> Unit,
    onFrameActive: () -> Unit,
    onExtrude: () -> Unit,
    onInset: () -> Unit,
    onBevel: () -> Unit,
    onLoopCut: () -> Unit,
    onSubdivide: () -> Unit,
    onDelete: () -> Unit,
    onAddPrimitive: (PrimitiveType) -> Unit,
    onOpenOutliner: () -> Unit,
    onOpenMaterials: () -> Unit,
    modifier: Modifier = Modifier
) {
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
        // Row 1: Selection modes + Axis lock + Frame active
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            Row(
                modifier = Modifier
                    .weight(1f)
                    .clip(RoundedCornerShape(12.dp))
                    .background(StudioColors.BgDeep)
                    .padding(3.dp),
                horizontalArrangement = Arrangement.spacedBy(2.dp)
            ) {
                SelectMode.entries.forEach { mode ->
                    val selected = mode == selectMode
                    Box(
                        modifier = Modifier
                            .weight(1f)
                            .clip(RoundedCornerShape(9.dp))
                            .background(if (selected) StudioColors.AccentCyan else Color.Transparent)
                            .clickable { onSelectMode(mode) }
                            .padding(vertical = 7.dp),
                        contentAlignment = Alignment.Center
                    ) {
                        Text(
                            text = mode.label,
                            color = if (selected) StudioColors.BgDeep else StudioColors.TextMuted,
                            fontSize = 11.sp,
                            fontWeight = FontWeight.Bold
                        )
                    }
                }
            }

            val axisColor = when (axisLock) {
                AxisLock.X -> StudioColors.AxisX
                AxisLock.Y -> StudioColors.AxisY
                AxisLock.Z -> StudioColors.AxisZ
                AxisLock.Free -> StudioColors.TextPrimary
            }
            Box(
                modifier = Modifier
                    .clip(RoundedCornerShape(12.dp))
                    .background(StudioColors.SurfaceElevated)
                    .border(1.dp, axisColor.copy(alpha = 0.65f), RoundedCornerShape(12.dp))
                    .clickable(onClick = onCycleAxis)
                    .padding(horizontal = 12.dp, vertical = 8.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(axisLock.label, color = axisColor, fontSize = 11.sp, fontWeight = FontWeight.Bold)
            }

            Box(
                modifier = Modifier
                    .size(34.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceElevated)
                    .clickable(onClick = onFrameActive),
                contentAlignment = Alignment.Center
            ) {
                Icon(Icons.Rounded.CenterFocusStrong, contentDescription = "Frame", tint = StudioColors.TextPrimary, modifier = Modifier.size(18.dp))
            }
        }

        // Row 2: One-handed scrollable thumb action dock
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            DockButton("Select", Icons.Rounded.TouchApp, activeTool == ToolMode.Select) { onToolSelected(ToolMode.Select) }
            DockButton("Move", Icons.Rounded.OpenWith, activeTool == ToolMode.Move, StudioColors.AccentAmber) { onToolSelected(ToolMode.Move) }
            DockButton("Rotate", Icons.AutoMirrored.Rounded.RotateRight, activeTool == ToolMode.Rotate, StudioColors.AccentAmber) { onToolSelected(ToolMode.Rotate) }
            DockButton("Scale", Icons.Rounded.ZoomOutMap, activeTool == ToolMode.Scale, StudioColors.AccentAmber) { onToolSelected(ToolMode.Scale) }
            DockButton("Extrude", Icons.Rounded.UnfoldMore, false, StudioColors.AccentCyan, onExtrude)
            DockButton("Inset", Icons.Rounded.SelectAll, false, StudioColors.AccentGreen, onInset)
            DockButton("Bevel", Icons.Rounded.RoundedCorner, false, StudioColors.AccentAmber, onBevel)
            DockButton("Loop", Icons.Rounded.ContentCut, false, StudioColors.AccentCyan, onLoopCut)
            DockButton("Sub-D", Icons.Rounded.Grain, false, Color(0xFFA78BFA), onSubdivide)

            Box {
                DockButton("Add", Icons.Rounded.AddBox, false, StudioColors.AccentGreen) { addOpen = true }
                DropdownMenu(expanded = addOpen, onDismissRequest = { addOpen = false }) {
                    PrimitiveType.entries.forEach { p ->
                        DropdownMenuItem(text = { Text(p.label) }, onClick = { addOpen = false; onAddPrimitive(p) })
                    }
                }
            }

            DockButton("Scene", Icons.Rounded.Layers, false, StudioColors.TextPrimary, onOpenOutliner)
            DockButton("Color", Icons.Rounded.Palette, false, Color(0xFFFB923C), onOpenMaterials)
            DockButton("Delete", Icons.Rounded.DeleteOutline, false, StudioColors.AccentRed, onDelete)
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
            .size(width = 58.dp, height = 54.dp)
            .clip(RoundedCornerShape(14.dp))
            .background(bg)
            .border(1.5.dp, border, RoundedCornerShape(14.dp))
            .clickable(onClick = onClick),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center
    ) {
        Icon(icon, contentDescription = label, tint = iconColor, modifier = Modifier.size(20.dp))
        Text(label, color = if (active) tint else StudioColors.TextMuted, fontSize = 10.sp, fontWeight = FontWeight.Medium)
    }
}
