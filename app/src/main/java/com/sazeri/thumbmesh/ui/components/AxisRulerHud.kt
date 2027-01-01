package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.SnapSettings
import com.sazeri.thumbmesh.ui.theme.StudioColors

@Composable
fun AxisRulerHud(
    totalTriangles: Int,
    totalVertices: Int,
    snapSettings: SnapSettings,
    onToggleSnap: () -> Unit,
    onViewPreset: (Int) -> Unit,
    modifier: Modifier = Modifier
) {
    Column(
        modifier = modifier,
        horizontalAlignment = Alignment.End,
        verticalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        // Compact axis gizmo + quick view chips
        Row(
            modifier = Modifier
                .clip(RoundedCornerShape(14.dp))
                .background(StudioColors.SurfaceGlass)
                .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(14.dp))
                .padding(horizontal = 8.dp, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            Canvas(modifier = Modifier.size(28.dp)) {
                val c = Offset(size.width * 0.42f, size.height * 0.58f)
                drawLine(StudioColors.AxisX, c, Offset(c.x + 16f, c.y + 4f), strokeWidth = 3.5f, cap = StrokeCap.Round)
                drawLine(StudioColors.AxisY, c, Offset(c.x, c.y - 16f), strokeWidth = 3.5f, cap = StrokeCap.Round)
                drawLine(StudioColors.AxisZ, c, Offset(c.x - 11f, c.y + 7f), strokeWidth = 3.5f, cap = StrokeCap.Round)
            }
            listOf("3D", "F", "R", "T").forEachIndexed { idx, label ->
                Text(
                    text = label,
                    color = StudioColors.TextMuted,
                    fontSize = 10.sp,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier
                        .clip(RoundedCornerShape(6.dp))
                        .clickable { onViewPreset(idx) }
                        .padding(horizontal = 5.dp, vertical = 3.dp)
                )
            }
        }

        // Poly/Vert readout + Snap badge
        Row(
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = if (snapSettings.enabled) "Snap ${"%.2f".format(snapSettings.gridStep)}m" else "Snap Off",
                color = if (snapSettings.enabled) StudioColors.AccentGreen else StudioColors.TextMuted,
                fontSize = 10.sp,
                fontWeight = FontWeight.SemiBold,
                modifier = Modifier
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceGlass)
                    .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(10.dp))
                    .clickable(onClick = onToggleSnap)
                    .padding(horizontal = 8.dp, vertical = 4.dp)
            )
            Text(
                text = "$totalTriangles tris · $totalVertices v",
                color = StudioColors.TextMuted,
                fontSize = 10.sp,
                modifier = Modifier
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceGlass)
                    .padding(horizontal = 8.dp, vertical = 4.dp)
            )
        }
    }
}
