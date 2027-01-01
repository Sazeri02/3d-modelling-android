package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.MeshDiagnosticsDto
import com.sazeri.thumbmesh.core.NativeEngine
import com.sazeri.thumbmesh.core.SurfaceReport
import com.sazeri.thumbmesh.core.SurfaceStatus
import com.sazeri.thumbmesh.ui.theme.StudioColors
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** A new object or revision discards both the report and its coroutine. */
@Composable
internal fun SurfaceInspection(id: Int, revision: Long, mesh: MeshDiagnosticsDto, repair: () -> Unit) {
    key(id, revision) {
        var report by remember { mutableStateOf<SurfaceReport?>(null) }
        var busy by remember { mutableStateOf(false) }
        val scope = rememberCoroutineScope()
        val result = report
        val message = when (result?.status) {
            null -> when {
                mesh.watertight -> stringResource(R.string.surface_unchecked)
                mesh.manifold -> stringResource(R.string.surface_boundary, mesh.boundaryEdges)
                else -> stringResource(R.string.surface_invalid)
            }
            SurfaceStatus.Clear -> stringResource(R.string.surface_clear, result.shells)
            SurfaceStatus.Open -> stringResource(R.string.surface_open, result.first)
            SurfaceStatus.BadEdge -> stringResource(R.string.surface_edge, result.first, result.second)
            SurfaceStatus.SplitFan -> stringResource(R.string.surface_fan)
            SurfaceStatus.Degenerate -> stringResource(R.string.surface_flat, result.first)
            SurfaceStatus.Contact -> stringResource(R.string.surface_contact, result.first, result.second)
            SurfaceStatus.Winding -> stringResource(R.string.surface_winding, result.first)
            SurfaceStatus.Limit -> stringResource(R.string.surface_limit)
            SurfaceStatus.Changed -> stringResource(R.string.surface_changed)
            SurfaceStatus.Incomplete -> stringResource(R.string.surface_unknown)
        }
        Column(
            modifier = Modifier.fillMaxWidth().background(StudioColors.BgDeep, RoundedCornerShape(10.dp)).padding(10.dp),
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            Text(
                message, modifier = Modifier.semantics { liveRegion = LiveRegionMode.Polite },
                color = when {
                    result?.status?.problem == true -> StudioColors.AccentRed
                    result?.status == SurfaceStatus.Clear -> StudioColors.TextPrimary
                    else -> StudioColors.AccentAmber
                },
                fontSize = 12.sp, fontWeight = FontWeight.SemiBold
            )
            Text(stringResource(R.string.surface_summary, mesh.quads, mesh.ngons, mesh.surfaceArea),
                color = StudioColors.TextMuted, fontSize = 11.sp)
            if (result?.status == SurfaceStatus.Clear && mesh.watertight && mesh.volume.isFinite()) {
                Text(stringResource(R.string.surface_volume, mesh.volume), color = StudioColors.TextPrimary, fontSize = 12.sp)
            }
            Row(Modifier.horizontalScroll(rememberScrollState())) {
                TextButton(enabled = !busy, onClick = {
                    busy = true
                    scope.launch {
                        try {
                            report = withContext(Dispatchers.Default) {
                                SurfaceReport.parse(NativeEngine.nativeInspectSurface(id, revision))
                            }
                        } finally {
                            busy = false
                        }
                    }
                }) {
                    Text(stringResource(if (busy) R.string.surface_busy else R.string.surface_check))
                }
                TextButton(enabled = !busy, onClick = { report = null; repair() }) {
                    Text(stringResource(R.string.surface_repair))
                }
            }
            Text(stringResource(R.string.surface_scope), color = StudioColors.TextMuted, fontSize = 11.sp)
        }
    }
}
