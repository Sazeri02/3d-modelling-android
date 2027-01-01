package com.sazeri.thumbmesh.ui.components

import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.Role
import com.sazeri.thumbmesh.ui.localized
import androidx.compose.ui.res.stringResource
import com.sazeri.thumbmesh.R
import androidx.compose.ui.platform.LocalContext
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.TextButton
import androidx.compose.ui.AbsoluteAlignment
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.absoluteOffset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.RadialAction
import com.sazeri.thumbmesh.ui.theme.StudioColors
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.roundToInt
import kotlin.math.sin

/**
 * Tap-and-hold context-sensitive radial gesture menu centered safely within screen bounds.
 */
@Composable
fun RadialPieMenu(
    visible: Boolean,
    anchorX: Float,
    anchorY: Float,
    actions: List<RadialAction>,
    onActionSelected: (RadialAction) -> Unit,
    onDismiss: () -> Unit,
    modifier: Modifier = Modifier
) {
    if (!visible || actions.isEmpty()) return
    val closeLabel = stringResource(R.string.close)
    val density = LocalDensity.current
    val radiusPx = with(density) { 86.dp.toPx() }

    // Touch coordinates are relative to the physical left edge in either locale.
    BoxWithConstraints(
        contentAlignment = AbsoluteAlignment.TopLeft,
        modifier = modifier
            .fillMaxSize()
            .background(Color(0x66080B10))
            .clickable(
                onClickLabel = closeLabel,
                indication = null,
                interactionSource = remember { MutableInteractionSource() },
                onClick = onDismiss
            )
    ) {
        if (maxWidth < 252.dp || maxHeight < 252.dp || density.fontScale > 1.2f) {
            AlertDialog(
                onDismissRequest = onDismiss,
                text = {
                    Column(Modifier.verticalScroll(rememberScrollState())) {
                        actions.forEach { action ->
                            TextButton(modifier = Modifier.fillMaxWidth(), onClick = { onActionSelected(action) }) {
                                Text(action.localized(LocalContext.current))
                            }
                        }
                    }
                },
                confirmButton = { TextButton(onClick = onDismiss) { Text(closeLabel) } }
            )
            return@BoxWithConstraints
        }
        val marginPx = with(density) { 126.dp.toPx() }
        val maxW = constraints.maxWidth.toFloat()
        val maxH = constraints.maxHeight.toFloat()
        val cx = anchorX.coerceIn(marginPx, (maxW - marginPx).coerceAtLeast(marginPx))
        val cy = anchorY.coerceIn(marginPx, (maxH - marginPx).coerceAtLeast(marginPx))

        // Center close hub
        Box(
            modifier = Modifier
                .absoluteOffset { IntOffset((cx - with(density) { 26.dp.toPx() }).roundToInt(), (cy - with(density) { 26.dp.toPx() }).roundToInt()) }
                .size(52.dp)
                .clip(CircleShape)
                .background(StudioColors.SurfaceElevated)
                .border(1.5.dp, StudioColors.BorderSubtle, CircleShape)
                .semantics { contentDescription = closeLabel }
                .clickable(role = Role.Button, onClick = onDismiss),
            contentAlignment = Alignment.Center
        ) {
            Text("✕", color = StudioColors.TextMuted, fontSize = 16.sp, fontWeight = FontWeight.Bold)
        }

        val itemHalfW = with(density) { 38.dp.toPx() }
        val itemHalfH = with(density) { 24.dp.toPx() }

        actions.forEachIndexed { i, action ->
            val angle = (-90.0 + (360.0 / actions.size) * i) * PI / 180.0
            val px = cx + (cos(angle) * radiusPx).toFloat()
            val py = cy + (sin(angle) * radiusPx).toFloat()

            Box(
                modifier = Modifier
                    .absoluteOffset { IntOffset((px - itemHalfW).roundToInt(), (py - itemHalfH).roundToInt()) }
                    .size(width = 76.dp, height = 48.dp)
                    .clip(RoundedCornerShape(22.dp))
                    .background(StudioColors.SurfaceGlass)
                    .border(1.5.dp, Color(action.accentHex), RoundedCornerShape(22.dp))
                    .clickable(role = Role.Button) { onActionSelected(action) }
                    .padding(horizontal = 4.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = action.localized(LocalContext.current),
                    color = StudioColors.TextPrimary,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold
                )
            }
        }
    }
}
