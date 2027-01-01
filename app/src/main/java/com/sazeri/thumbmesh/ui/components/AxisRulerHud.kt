package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.toggleableState
import androidx.compose.ui.state.ToggleableState
import androidx.compose.ui.text.style.TextAlign
import com.sazeri.thumbmesh.R
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.CameraBasis
import com.sazeri.thumbmesh.core.MeshDiagnosticsDto
import com.sazeri.thumbmesh.core.SnapSettings
import com.sazeri.thumbmesh.ui.theme.StudioColors

@Composable
fun AxisRulerHud(
    cameraBasis: CameraBasis,
    totalTriangles: Int,
    totalVertices: Int,
    selectedCount: Int,
    diagnostics: MeshDiagnosticsDto,
    snapSettings: SnapSettings,
    onToggleSnap: () -> Unit,
    onCycleSnapStep: () -> Unit,
    onToggleOrtho: () -> Unit,
    onViewPreset: (Int) -> Unit,
    modifier: Modifier = Modifier
) {
    Column(
        modifier = modifier,
        horizontalAlignment = Alignment.End,
        verticalArrangement = Arrangement.spacedBy(5.dp)
    ) {
        // Live-rotating 3D Orientation Gizmo + Quick Orthographic View Presets
        Row(
            modifier = Modifier.horizontalScroll(rememberScrollState())
                .clip(RoundedCornerShape(14.dp))
                .background(StudioColors.SurfaceGlass)
                .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(14.dp))
                .padding(horizontal = 8.dp, vertical = 5.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(5.dp)
        ) {
            // Live 3D camera-basis axis projection sorted back-to-front by camera forward dot product!
            Canvas(modifier = Modifier.size(32.dp)) {
                val c = Offset(size.width * 0.5f, size.height * 0.5f)
                val r = size.minDimension * 0.40f

                data class AxisProj(val sx: Float, val sy: Float, val depth: Float, val col: Color)
                val axes = listOf(
                    // World +X projected onto camera (right, -up, forward)
                    AxisProj(cameraBasis.rightX, -cameraBasis.upX, cameraBasis.fwdX, StudioColors.AxisX),
                    // World +Y
                    AxisProj(cameraBasis.rightY, -cameraBasis.upY, cameraBasis.fwdY, StudioColors.AxisY),
                    // World +Z
                    AxisProj(cameraBasis.rightZ, -cameraBasis.upZ, cameraBasis.fwdZ, StudioColors.AxisZ)
                ).sortedByDescending { it.depth }

                drawCircle(StudioColors.BgDeep.copy(alpha = 0.65f), radius = size.minDimension * 0.48f, center = c)
                axes.forEach { a ->
                    val end = Offset(c.x + a.sx * r, c.y + a.sy * r)
                    drawLine(a.col, c, end, strokeWidth = 3.2f, cap = StrokeCap.Round)
                    drawCircle(a.col, radius = 3.8f, center = end)
                }
                drawCircle(StudioColors.TextPrimary, radius = 2.2f, center = c)
            }

            listOf("3D" to 0, "F" to 1, "R" to 2, "T" to 3).forEach { (label, preset) ->
                val fullName = stringResource(when (preset) {
                    1 -> R.string.front_view
                    2 -> R.string.right_view
                    3 -> R.string.top_view
                    else -> R.string.perspective_view
                })
                Text(
                    text = label,
                    textAlign = TextAlign.Center,
                    color = StudioColors.TextMuted,
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier
                        .clip(RoundedCornerShape(6.dp))
                        .semantics { contentDescription = fullName }
                        .clickable(role = Role.Button) { onViewPreset(preset) }
                        .defaultMinSize(minWidth = 48.dp, minHeight = 48.dp)
                        .padding(horizontal = 5.dp, vertical = 13.dp)
                )
            }

            Text(
                text = stringResource(if (cameraBasis.isOrtho) R.string.ortho else R.string.persp),
                color = if (cameraBasis.isOrtho) StudioColors.AccentAmber else StudioColors.AccentCyan,
                fontSize = 10.sp,
                fontWeight = FontWeight.Bold,
                modifier = Modifier
                    .clip(RoundedCornerShape(6.dp))
                    .background(StudioColors.SurfaceElevated)
                    .clickable(role = Role.Button, onClickLabel = stringResource(R.string.toggle_projection), onClick = onToggleOrtho)
                    .defaultMinSize(minWidth = 48.dp, minHeight = 48.dp)
                    .padding(horizontal = 6.dp, vertical = 13.dp)
            )
        }

        // Snap + Poly/Selection + Manifold Health Pill
        Row(
            modifier = Modifier.horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(5.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceGlass)
                    .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(10.dp))
                    .padding(horizontal = 7.dp, vertical = 3.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(5.dp)
            ) {
                Text(
                    text = stringResource(if (snapSettings.enabled) R.string.snap else R.string.off),
                    color = if (snapSettings.enabled) StudioColors.AccentGreen else StudioColors.TextMuted,
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.semantics { toggleableState = ToggleableState(snapSettings.enabled) }
                        .clickable(role = Role.Switch, onClickLabel = stringResource(R.string.snap_toggle), onClick = onToggleSnap)
                        .defaultMinSize(minWidth = 48.dp, minHeight = 48.dp)
                        .padding(vertical = 13.dp)
                )
                if (snapSettings.enabled) {
                    Text(
                        text = stringResource(R.string.grid_distance, snapSettings.gridStep),
                        color = StudioColors.TextPrimary,
                        fontSize = 10.sp,
                        fontWeight = FontWeight.Medium,
                        modifier = Modifier.clickable(role = Role.Button, onClickLabel = stringResource(R.string.snap_step), onClick = onCycleSnapStep)
                            .defaultMinSize(minWidth = 48.dp, minHeight = 48.dp)
                            .padding(vertical = 13.dp)
                    )
                }
            }

            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceGlass)
                    .padding(horizontal = 8.dp, vertical = 3.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(5.dp)
            ) {
                Box(
                    modifier = Modifier
                        .size(6.dp)
                        .clip(CircleShape)
                        .background(
                            when {
                                diagnostics.watertight -> StudioColors.TextMuted
                                diagnostics.manifold -> StudioColors.AccentAmber
                                else -> StudioColors.AccentRed
                            }
                        )
                )
                Text(
                    text = stringResource(R.string.viewport_counts, totalTriangles, totalVertices, selectedCount),
                    color = StudioColors.TextMuted,
                    fontSize = 10.sp
                )
            }
        }
    }
}
