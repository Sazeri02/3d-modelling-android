package com.sazeri.thumbmesh.ui.components

import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.Role
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.layout.sizeIn
import androidx.compose.ui.res.stringResource
import com.sazeri.thumbmesh.R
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
    val tabs = listOf(stringResource(R.string.mesh_topology), stringResource(R.string.mod_deform), stringResource(R.string.mesh_edge_uv), stringResource(R.string.select))

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 6.dp)
            .clip(RoundedCornerShape(22.dp))
            .background(StudioColors.SurfaceElevated)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(22.dp))
            .verticalScroll(rememberScrollState())
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text(stringResource(R.string.mesh_title), color = StudioColors.TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
            TextButton(onClick = onDismiss) { Text(stringResource(R.string.close), color = StudioColors.TextMuted) }
        }

        Row(
            modifier = Modifier
                .fillMaxWidth()
                .horizontalScroll(rememberScrollState())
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
                        .clip(RoundedCornerShape(9.dp))
                        .background(if (sel) StudioColors.AccentCyan else Color.Transparent)
                        .semantics { selected = sel }
                        .clickable(role = Role.Tab) { tab = idx }
                        .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                        .padding(horizontal = 12.dp, vertical = 14.dp),
                    textAlign = androidx.compose.ui.text.style.TextAlign.Center
                )
            }
        }

        when (tab) {
            0 -> {
                ToolChipRow(
                    listOf(
                        stringResource(R.string.bridge) to "bridge",
                        stringResource(R.string.fill_face) to "fill",
                        stringResource(R.string.poke) to "poke",
                        stringResource(R.string.connect) to "connect",
                        stringResource(R.string.dissolve) to "dissolve"
                    ),
                    StudioColors.AccentCyan,
                    onAction
                )
                ToolChipRow(
                    listOf(
                        stringResource(R.string.subdivide_smooth) to "subdiv_cc",
                        stringResource(R.string.subdivide_simple) to "subdiv_simple",
                        stringResource(R.string.to_quads) to "quadrangulate",
                        stringResource(R.string.triangulate) to "triangulate",
                        stringResource(R.string.bisect_y) to "bisect_y"
                    ),
                    Color(0xFFA78BFA),
                    onAction
                )
            }
            1 -> {
                ToolChipRow(
                    listOf(
                        stringResource(R.string.smooth) to "smooth",
                        stringResource(R.string.flatten) to "flatten",
                        stringResource(R.string.merge_center) to "merge",
                        androidx.compose.ui.res.stringResource(com.sazeri.thumbmesh.R.string.weld) to "weld",
                        stringResource(R.string.symmetrize_x) to "symmetrize_x"
                    ),
                    StudioColors.AccentGreen,
                    onAction
                )
                ToolChipRow(
                    listOf(
                        stringResource(R.string.separate) to "separate",
                        stringResource(R.string.dup_faces) to "dup_faces",
                        stringResource(R.string.flip_normals) to "flip_normals",
                        stringResource(R.string.recalc_outside) to "recalc_normals",
                        stringResource(R.string.repair) to "repair"
                    ),
                    StudioColors.AccentAmber,
                    onAction
                )
            }
            2 -> {
                ToolChipRow(
                    listOf(
                        stringResource(R.string.crease_full) to "crease_full",
                        stringResource(R.string.crease_half) to "crease_half",
                        stringResource(R.string.crease_clear) to "crease_clear",
                        stringResource(R.string.mark_sharp) to "sharp_on",
                        stringResource(R.string.clear_sharp) to "sharp_off"
                    ),
                    Color(0xFFF472B6),
                    onAction
                )
                ToolChipRow(
                    listOf(
                        stringResource(R.string.uv_box) to "uv_box",
                        stringResource(R.string.uv_planar) to "uv_planar",
                        stringResource(R.string.uv_cylinder) to "uv_cyl",
                        stringResource(R.string.uv_sphere) to "uv_sphere",
                        stringResource(R.string.bisect_x) to "bisect_x", stringResource(R.string.bisect_z) to "bisect_z"
                    ),
                    StudioColors.AccentCyan,
                    onAction
                )
            }
            3 -> {
                ToolChipRow(
                    listOf(
                        stringResource(R.string.sel_all) to "sel_all",
                        stringResource(R.string.sel_clear) to "sel_clear",
                        stringResource(R.string.sel_invert) to "sel_invert",
                        stringResource(R.string.sel_grow) to "sel_grow",
                        stringResource(R.string.sel_shrink) to "sel_shrink"
                    ),
                    StudioColors.AccentCyan,
                    onAction
                )
                ToolChipRow(
                    listOf(
                        stringResource(R.string.sel_coplanar) to "sel_coplanar",
                        stringResource(R.string.sel_boundary) to "sel_boundary",
                        stringResource(R.string.sel_sharp) to "sel_sharp",
                        stringResource(R.string.sel_nonmanifold) to "sel_nonmanifold"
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
                    .clickable(role = Role.Button) { onAction(id) }
                    .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                    .padding(horizontal = 11.dp, vertical = 14.dp)
            )
        }
    }
}
