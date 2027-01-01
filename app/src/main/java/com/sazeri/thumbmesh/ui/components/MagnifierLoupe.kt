package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import com.sazeri.thumbmesh.ui.theme.StudioColors
import kotlin.math.roundToInt

/**
 * Floating finger-offset precision loupe rendered above the thumb during Vertex/Edge selection.
 */
@Composable
fun MagnifierLoupe(
    visible: Boolean,
    touchX: Float,
    touchY: Float,
    modifier: Modifier = Modifier
) {
    if (!visible) return
    val density = LocalDensity.current
    val loupeSizePx = with(density) { 88.dp.toPx() }
    val offsetY = with(density) { 108.dp.toPx() }

    Box(
        modifier = modifier
            .offset {
                IntOffset(
                    x = (touchX - loupeSizePx * 0.5f).roundToInt(),
                    y = (touchY - offsetY - loupeSizePx * 0.5f).coerceAtLeast(16f).roundToInt()
                )
            }
            .size(88.dp)
            .clip(CircleShape)
            .background(Color(0x55141A26))
            .border(2.dp, StudioColors.AccentCyan, CircleShape)
    ) {
        Canvas(modifier = Modifier.matchParentSize()) {
            val c = Offset(size.width * 0.5f, size.height * 0.5f)
            // Precision crosshair lines
            drawLine(StudioColors.AccentCyan, Offset(0f, c.y), Offset(c.x - 10f, c.y), strokeWidth = 2f)
            drawLine(StudioColors.AccentCyan, Offset(c.x + 10f, c.y), Offset(size.width, c.y), strokeWidth = 2f)
            drawLine(StudioColors.AccentCyan, Offset(c.x, 0f), Offset(c.x, c.y - 10f), strokeWidth = 2f)
            drawLine(StudioColors.AccentCyan, Offset(c.x, c.y + 10f), Offset(c.x, size.height), strokeWidth = 2f)
            drawCircle(StudioColors.AccentAmber, radius = 4f, center = c)
            drawCircle(StudioColors.AccentCyan.copy(alpha = 0.45f), radius = 16f, center = c, style = androidx.compose.ui.graphics.drawscope.Stroke(width = 1.5f))
        }
    }
}
