package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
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
import com.sazeri.thumbmesh.ui.theme.StudioColors

/**
 * Organized Pro Modeling Toolkit drawer exposing full BMesh topology, deform,
 * crease/sharp, auto-UV, and selection tools without cluttering the viewport.
 */
@Composable
fun MeshToolsSheet(
    onAction: (String) -> Unit,
    onDismiss: () -> Unit
) {
    var tab by remember { mutableIntStateOf(0) }
    val tabs = listOf("Topology", "Deform", "Edge / UV", "Select")

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 6.dp)
            .clip(RoundedCornerShape(22.dp))
            .background(StudioColors.SurfaceElevated)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(22.dp))
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text("Pro Mesh Tools", color = StudioColors.TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
            TextButton(onClick = onDismiss) { Text("Close", color = StudioColors.TextMuted) }
        }

        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(12.dp))
                .background(StudioColors.BgDeep)
                .padding(3.dp),
            horizontalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            tabs.forEachIndexed { idx, label ->
                val sel = idx == tab
                Text(
                    text = label,
                    color = if (sel) StudioColors.BgDeep else StudioColors.TextMuted,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold,
                    modifier = Modifier
                        .weight(1f)
                        .clip(RoundedCornerShape(9.dp))
                        .background(if (sel) StudioColors.AccentCyan else Color.Transparent)
                        .clickable { tab = idx }
                        .padding(vertical = 6.dp)
                        .let { it },
                    textAlign = androidx.compose.ui.text.style.TextAlign.Center
                )
            }
        }

        when (tab) {
            0 -> {
                ToolChipRow(
                    listOf(
                        "Bridge" to "bridge",
                        "Fill Face" to "fill",
                        "Poke" to "poke",
                        "Connect" to "connect",
                        "Dissolve" to "dissolve"
                    ),
                    StudioColors.AccentCyan,
                    onAction
                )
                ToolChipRow(
                    listOf(
                        "Sub-D Smooth" to "subdiv_cc",
                        "Sub-D Simple" to "subdiv_simple",
                        "Tris → Quads" to "quadrangulate",
                        "Triangulate" to "triangulate",
                        "Bisect Y" to "bisect_y"
                    ),
                    Color(0xFFA78BFA),
                    onAction
                )
            }
            1 -> {
                ToolChipRow(
                    listOf(
                        "Smooth" to "smooth",
                        "Flatten" to "flatten",
                        "Merge Center" to "merge",
                        androidx.compose.ui.res.stringResource(com.sazeri.thumbmesh.R.string.weld) to "weld",
                        "Symmetrize X" to "symmetrize_x"
                    ),
                    StudioColors.AccentGreen,
                    onAction
                )
                ToolChipRow(
                    listOf(
                        "Separate" to "separate",
                        "Dup Faces" to "dup_faces",
                        "Flip Normals" to "flip_normals",
                        "Recalc Outside" to "recalc_normals",
                        "Repair" to "repair"
                    ),
                    StudioColors.AccentAmber,
                    onAction
                )
            }
            2 -> {
                ToolChipRow(
                    listOf(
                        "Crease 1.0" to "crease_full",
                        "Crease 0.5" to "crease_half",
                        "Clear Crease" to "crease_clear",
                        "Mark Sharp" to "sharp_on",
                        "Clear Sharp" to "sharp_off"
                    ),
                    Color(0xFFF472B6),
                    onAction
                )
                ToolChipRow(
                    listOf(
                        "UV Box" to "uv_box",
                        "UV Planar" to "uv_planar",
                        "UV Cylinder" to "uv_cyl",
                        "UV Sphere" to "uv_sphere",
                        "Bisect X" to "bisect_x", "Bisect Z" to "bisect_z"
                    ),
                    StudioColors.AccentCyan,
                    onAction
                )
            }
            3 -> {
                ToolChipRow(
                    listOf(
                        "All" to "sel_all",
                        "Clear" to "sel_clear",
                        "Invert" to "sel_invert",
                        "Grow +" to "sel_grow",
                        "Shrink −" to "sel_shrink"
                    ),
                    StudioColors.AccentCyan,
                    onAction
                )
                ToolChipRow(
                    listOf(
                        "Coplanar" to "sel_coplanar",
                        "Boundary" to "sel_boundary",
                        "Sharp >35°" to "sel_sharp",
                        "Non-Manifold" to "sel_nonmanifold"
                    ),
                    StudioColors.AccentAmber,
                    onAction
                )
            }
        }
    }
}

@Composable
private fun ToolChipRow(
    items: List<Pair<String, String>>,
    accent: Color,
    onAction: (String) -> Unit
) {
    Row(
        modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
        horizontalArrangement = Arrangement.spacedBy(7.dp)
    ) {
        items.forEach { (label, id) ->
            Text(
                text = label,
                color = StudioColors.TextPrimary,
                fontSize = 11.sp,
                fontWeight = FontWeight.SemiBold,
                modifier = Modifier
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.BgDeep)
                    .border(1.dp, accent.copy(alpha = 0.55f), RoundedCornerShape(10.dp))
                    .clickable { onAction(id) }
                    .padding(horizontal = 11.dp, vertical = 8.dp)
            )
        }
    }
}
