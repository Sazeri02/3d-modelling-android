package com.sazeri.thumbmesh.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

object StudioColors {
    val BgDeep = Color(0xFF0F131A)
    val SurfaceGlass = Color(0xE61A212E)
    val SurfaceElevated = Color(0xFF232C3D)
    val BorderSubtle = Color(0x3394A3B8)
    val TextPrimary = Color(0xFFF1F5F9)
    val TextMuted = Color(0xFF94A3B8)
    val AccentCyan = Color(0xFF34D3FF)
    val AccentAmber = Color(0xFFFBBF24)
    val AccentGreen = Color(0xFF4ADE80)
    val AccentRed = Color(0xFFF87171)
    val AxisX = Color(0xFFEF4444)
    val AxisY = Color(0xFF22C55E)
    val AxisZ = Color(0xFF3B82F6)
}

private val ThumbMeshColorScheme = darkColorScheme(
    primary = StudioColors.AccentCyan,
    onPrimary = Color(0xFF07131A),
    secondary = StudioColors.AccentAmber,
    background = StudioColors.BgDeep,
    surface = StudioColors.SurfaceElevated,
    onBackground = StudioColors.TextPrimary,
    onSurface = StudioColors.TextPrimary
)

@Composable
fun ThumbMeshTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = ThumbMeshColorScheme,
        content = content
    )
}
