package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.ui.theme.StudioColors
import kotlin.math.roundToInt

/**
 * Precision viewfinder reticle aligned over the live 2.6x OpenGL ES magnified loupe viewport.
 */
@Composable
fun MagnifierLoupe(
    visible: Boolean,
    centerX: Float,
    centerY: Float,
    modifier: Modifier = Modifier
) {
    if (!visible) return
    val density = LocalDensity.current
    val loupeSizePx = with(density) { 104.dp.toPx() }

    Box(
        modifier = modifier
            .offset {
                IntOffset(
                    x = (centerX - loupeSizePx * 0.5f).roundToInt(),
                    y = (centerY - loupeSizePx * 0.5f).roundToInt()
                )
            }
            .size(104.dp)
            .clip(RoundedCornerShape(12.dp))
            .border(2.dp, StudioColors.AccentCyan, RoundedCornerShape(12.dp))
    ) {
        Canvas(modifier = Modifier.matchParentSize()) {
            val c = Offset(size.width * 0.5f, size.height * 0.5f)
            drawLine(StudioColors.AccentCyan.copy(alpha = 0.8f), Offset(0f, c.y), Offset(c.x - 10f, c.y), strokeWidth = 1.8f)
            drawLine(StudioColors.AccentCyan.copy(alpha = 0.8f), Offset(c.x + 10f, c.y), Offset(size.width, c.y), strokeWidth = 1.8f)
            drawLine(StudioColors.AccentCyan.copy(alpha = 0.8f), Offset(c.x, 0f), Offset(c.x, c.y - 10f), strokeWidth = 1.8f)
            drawLine(StudioColors.AccentCyan.copy(alpha = 0.8f), Offset(c.x, c.y + 10f), Offset(c.x, size.height), strokeWidth = 1.8f)
            drawCircle(StudioColors.AccentAmber, radius = 3.5f, center = c)
            drawCircle(
                StudioColors.AccentCyan.copy(alpha = 0.5f),
                radius = 15f,
                center = c,
                style = androidx.compose.ui.graphics.drawscope.Stroke(width = 1.4f)
            )
        }
        Text(
            text = "2.6×",
            color = StudioColors.AccentCyan,
            fontSize = 9.sp,
            fontWeight = FontWeight.Bold,
            modifier = Modifier
                .align(Alignment.TopEnd)
                .padding(4.dp)
                .clip(RoundedCornerShape(4.dp))
                .background(Color(0xAA0A0E15))
                .padding(horizontal = 4.dp, vertical = 1.dp)
        )
    }
}
