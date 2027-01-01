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
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Slider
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

@Composable
fun MaterialSheet(
    materials: List<MaterialDto>,
    onAssignMaterial: (Int) -> Unit,
    onUpdateMaterial: (idx: Int, r: Float, g: Float, b: Float, metallic: Float, roughness: Float) -> Unit,
    onAddMaterial: (name: String, r: Float, g: Float, b: Float, metallic: Float, roughness: Float) -> Unit,
    onDismiss: () -> Unit
) {
    var selectedIdx by remember { mutableIntStateOf(0) }
    val active = materials.getOrNull(selectedIdx) ?: materials.firstOrNull()

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 8.dp)
            .clip(RoundedCornerShape(22.dp))
            .background(StudioColors.SurfaceElevated)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(22.dp))
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text("PBR Color Swatches", color = StudioColors.TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
            TextButton(onClick = {
                onAddMaterial("Swatch ${materials.size + 1}", 0.45f, 0.72f, 0.92f, 0.25f, 0.35f)
            }) { Text("+ New", color = StudioColors.AccentCyan) }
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
                            .size(40.dp)
                            .clip(CircleShape)
                            .background(Color(mat.r, mat.g, mat.b))
                            .border(if (isSel) 2.5.dp else 1.dp, if (isSel) StudioColors.AccentCyan else StudioColors.BorderSubtle, CircleShape)
                            .clickable { selectedIdx = mat.index }
                    )
                    Text(mat.name.take(8), color = StudioColors.TextMuted, fontSize = 10.sp)
                }
            }
        }

        if (active != null) {
            Text("Metallic: ${"%.2f".format(active.metallic)}", color = StudioColors.TextMuted, fontSize = 11.sp)
            Slider(
                value = active.metallic,
                onValueChange = { onUpdateMaterial(active.index, active.r, active.g, active.b, it, active.roughness) },
                valueRange = 0f..1f
            )
            Text("Roughness: ${"%.2f".format(active.roughness)}", color = StudioColors.TextMuted, fontSize = 11.sp)
            Slider(
                value = active.roughness,
                onValueChange = { onUpdateMaterial(active.index, active.r, active.g, active.b, active.metallic, it) },
                valueRange = 0.05f..1f
            )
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
