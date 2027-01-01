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
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.MaterialDto
import com.sazeri.thumbmesh.ui.theme.StudioColors

private val kQuickPalette = listOf(
    Triple(0.86f, 0.88f, 0.92f), // White Clay
    Triple(0.18f, 0.20f, 0.24f), // Matte Obsidian
    Triple(0.92f, 0.30f, 0.28f), // Crimson
    Triple(0.95f, 0.62f, 0.18f), // Gold / Brass
    Triple(0.26f, 0.82f, 0.48f), // Emerald
    Triple(0.20f, 0.74f, 0.96f), // Studio Cyan
    Triple(0.58f, 0.42f, 0.95f), // Cobalt Violet
    Triple(0.88f, 0.56f, 0.44f)  // Terracotta
)

@Composable
fun MaterialSheet(
    materials: List<MaterialDto>,
    onAssignMaterial: (Int) -> Unit,
    onUpdateMaterial: (idx: Int, r: Float, g: Float, b: Float, metallic: Float, roughness: Float) -> Unit,
    onAddMaterial: (name: String, r: Float, g: Float, b: Float, metallic: Float, roughness: Float) -> Unit,
    onDeleteMaterial: (Int) -> Unit,
    onDismiss: () -> Unit
) {
    var selectedIdx by remember { mutableIntStateOf(0) }
    val active = materials.getOrNull(selectedIdx) ?: materials.firstOrNull()

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 6.dp)
            .clip(RoundedCornerShape(22.dp))
            .background(StudioColors.SurfaceElevated)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(22.dp))
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text("PBR Materials", color = StudioColors.TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
            TextButton(onClick = {
                val p = kQuickPalette[materials.size % kQuickPalette.size]
                onAddMaterial("Swatch ${materials.size + 1}", p.first, p.second, p.third, 0.18f, 0.35f)
                selectedIdx = materials.size
            }) { Text("+ New", color = StudioColors.AccentCyan) }
            if (materials.size > 1 && active != null) {
                TextButton(onClick = {
                    onDeleteMaterial(active.index)
                    selectedIdx = (selectedIdx - 1).coerceAtLeast(0)
                }) { Text("Del", color = StudioColors.AccentRed) }
            }
            TextButton(onClick = onDismiss) { Text("Close", color = StudioColors.TextMuted) }
        }

        Row(
            modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            materials.forEach { mat ->
                val isSel = mat.index == (active?.index ?: 0)
                Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Box(
                        modifier = Modifier
                            .size(38.dp)
                            .clip(CircleShape)
                            .background(Color(mat.r.coerceIn(0f, 1f), mat.g.coerceIn(0f, 1f), mat.b.coerceIn(0f, 1f)))
                            .border(if (isSel) 2.5.dp else 1.dp, if (isSel) StudioColors.AccentCyan else StudioColors.BorderSubtle, CircleShape)
                            .clickable { selectedIdx = mat.index }
                    )
                    Text(mat.name.take(8), color = StudioColors.TextMuted, fontSize = 10.sp)
                }
            }
        }

        if (active != null) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .heightIn(max = 220.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                // Quick preset colors
                Row(
                    modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(7.dp)
                ) {
                    kQuickPalette.forEach { (r, g, b) ->
                        Box(
                            modifier = Modifier
                                .size(24.dp)
                                .clip(RoundedCornerShape(6.dp))
                                .background(Color(r, g, b))
                                .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(6.dp))
                                .clickable { onUpdateMaterial(active.index, r, g, b, active.metallic, active.roughness) }
                        )
                    }
                }

                // RGB Albedo Color Sliders
                Text("Color RGB (${(active.r * 255).toInt()}, ${(active.g * 255).toInt()}, ${(active.b * 255).toInt()})", color = StudioColors.TextMuted, fontSize = 10.sp)
                CommitSlider(
                    value = active.r.coerceIn(0f, 1f),
                    onValueChange = { onUpdateMaterial(active.index, it, active.g, active.b, active.metallic, active.roughness) },
                    colors = SliderDefaults.colors(thumbColor = StudioColors.AxisX, activeTrackColor = StudioColors.AxisX)
                )
                CommitSlider(
                    value = active.g.coerceIn(0f, 1f),
                    onValueChange = { onUpdateMaterial(active.index, active.r, it, active.b, active.metallic, active.roughness) },
                    colors = SliderDefaults.colors(thumbColor = StudioColors.AxisY, activeTrackColor = StudioColors.AxisY)
                )
                CommitSlider(
                    value = active.b.coerceIn(0f, 1f),
                    onValueChange = { onUpdateMaterial(active.index, active.r, active.g, it, active.metallic, active.roughness) },
                    colors = SliderDefaults.colors(thumbColor = StudioColors.AxisZ, activeTrackColor = StudioColors.AxisZ)
                )

                Text("Metallic: ${"%.2f".format(active.metallic)}", color = StudioColors.TextMuted, fontSize = 10.sp)
                CommitSlider(
                    value = active.metallic.coerceIn(0f, 1f),
                    onValueChange = { onUpdateMaterial(active.index, active.r, active.g, active.b, it, active.roughness) },
                    valueRange = 0f..1f
                )
                Text("Roughness: ${"%.2f".format(active.roughness)}", color = StudioColors.TextMuted, fontSize = 10.sp)
                CommitSlider(
                    value = active.roughness.coerceIn(0.04f, 1f),
                    onValueChange = { onUpdateMaterial(active.index, active.r, active.g, active.b, active.metallic, it) },
                    valueRange = 0.04f..1f
                )
            }

            Button(
                onClick = { onAssignMaterial(active.index) },
                modifier = Modifier.fillMaxWidth(),
                colors = ButtonDefaults.buttonColors(containerColor = StudioColors.AccentCyan)
            ) {
                Text("Assign to Selection / Object", fontWeight = FontWeight.Bold)
            }
        }
    }
}
