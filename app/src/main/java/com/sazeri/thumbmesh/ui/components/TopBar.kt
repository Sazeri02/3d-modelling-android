package com.sazeri.thumbmesh.ui.components

import androidx.compose.ui.semantics.Role
import androidx.compose.foundation.layout.sizeIn
import com.sazeri.thumbmesh.ui.localized
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import com.sazeri.thumbmesh.R
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.Redo
import androidx.compose.material.icons.automirrored.rounded.Undo
import androidx.compose.material.icons.rounded.Folder
import androidx.compose.material.icons.rounded.GridOn
import androidx.compose.material.icons.rounded.IosShare
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.ShadingMode
import com.sazeri.thumbmesh.ui.theme.StudioColors

@Composable
fun TopBar(
    projectTitle: String,
    canUndo: Boolean,
    canRedo: Boolean,
    shadingMode: ShadingMode,
    wireOverlay: Boolean,
    showGrid: Boolean,
    showBackfaces: Boolean,
    onOpenGallery: () -> Unit,
    onUndo: () -> Unit,
    onRedo: () -> Unit,
    onCycleShading: () -> Unit,
    onToggleWire: () -> Unit,
    onToggleGrid: () -> Unit,
    onToggleBackfaces: () -> Unit,
    onExportGLB: () -> Unit,
    onExportOBJ: () -> Unit,
    onExportSTL: () -> Unit,
    onImportModel: () -> Unit,
    onSave: () -> Unit,
    modifier: Modifier = Modifier
) {
    var showReport by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(false) }
    DiagnosticsDialog(showReport) { showReport = false }
    var menuOpen by remember { mutableStateOf(false) }
    val config = androidx.compose.ui.platform.LocalConfiguration.current
    val narrow = config.screenWidthDp < 360 || (config.fontScale > 1.3f && config.screenWidthDp < 480)

    Row(
        modifier = modifier
            .fillMaxWidth()
            .padding(horizontal = 10.dp, vertical = 6.dp)
            .clip(RoundedCornerShape(16.dp))
            .background(StudioColors.SurfaceGlass)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(16.dp))
            .padding(horizontal = 6.dp, vertical = 2.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(2.dp)
    ) {
        IconButton(onClick = onOpenGallery, modifier = Modifier.size(48.dp)) {
            Icon(Icons.Rounded.Folder, contentDescription = stringResource(R.string.projects), tint = StudioColors.TextPrimary, modifier = Modifier.size(20.dp))
        }

        Text(
            text = projectTitle,
            color = StudioColors.TextPrimary,
            fontSize = 14.sp,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f).padding(end = 4.dp)
        )

        IconButton(onClick = onUndo, enabled = canUndo, modifier = Modifier.size(48.dp)) {
            Icon(
                Icons.AutoMirrored.Rounded.Undo,
                contentDescription = stringResource(R.string.undo),
                tint = if (canUndo) StudioColors.TextPrimary else StudioColors.TextMuted.copy(alpha = 0.35f),
                modifier = Modifier.size(20.dp)
            )
        }
        IconButton(onClick = onRedo, enabled = canRedo, modifier = Modifier.size(48.dp)) {
            Icon(
                Icons.AutoMirrored.Rounded.Redo,
                contentDescription = stringResource(R.string.redo),
                tint = if (canRedo) StudioColors.TextPrimary else StudioColors.TextMuted.copy(alpha = 0.35f),
                modifier = Modifier.size(20.dp)
            )
        }

        if (!narrow) {
            Box(
                modifier = Modifier
                    .clip(RoundedCornerShape(10.dp))
                    .background(StudioColors.SurfaceElevated)
                    .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                    .clickable(role = Role.Button, onClick = onCycleShading)
                    .padding(horizontal = 9.dp, vertical = 6.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = shadingMode.localized(LocalContext.current),
                    color = StudioColors.AccentCyan,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold
                )
            }

            IconButton(onClick = onToggleWire, modifier = Modifier.size(48.dp)) {
                Icon(
                    Icons.Rounded.GridOn,
                    contentDescription = stringResource(R.string.wireframe),
                    tint = if (wireOverlay) StudioColors.AccentCyan else StudioColors.TextMuted,
                    modifier = Modifier.size(18.dp)
                )
            }
        }

        Box {
            IconButton(onClick = { menuOpen = true }, modifier = Modifier.size(48.dp)) {
                Icon(Icons.Rounded.IosShare, contentDescription = androidx.compose.ui.res.stringResource(com.sazeri.thumbmesh.R.string.file_menu), tint = StudioColors.AccentAmber, modifier = Modifier.size(20.dp))
            }
            DropdownMenu(expanded = menuOpen, onDismissRequest = { menuOpen = false }) {
                DropdownMenuItem(text = { Text(stringResource(R.string.save_project)) }, onClick = { menuOpen = false; onSave() })
                DropdownMenuItem(text = { Text(stringResource(R.string.export_glb)) }, onClick = { menuOpen = false; onExportGLB() })
                DropdownMenuItem(text = { Text(stringResource(R.string.export_obj)) }, onClick = { menuOpen = false; onExportOBJ() })
                DropdownMenuItem(text = { Text(stringResource(R.string.export_stl)) }, onClick = { menuOpen = false; onExportSTL() })
                DropdownMenuItem(text = { Text(stringResource(R.string.import_file)) }, onClick = { menuOpen = false; onImportModel() })
                DropdownMenuItem(text = { Text(stringResource(R.string.report_title)) },
                    onClick = { menuOpen = false; showReport = true })
                HorizontalDivider()
                if (narrow) {
                    DropdownMenuItem(text = { Text(stringResource(R.string.file_shading, shadingMode.localized(LocalContext.current))) },
                        onClick = { menuOpen = false; onCycleShading() })
                    DropdownMenuItem(text = { Text(stringResource(if (wireOverlay) R.string.hide_wire else R.string.show_wire)) },
                        onClick = { menuOpen = false; onToggleWire() })
                }
                DropdownMenuItem(
                    text = { Text(stringResource(if (showGrid) R.string.hide_grid else R.string.show_grid)) },
                    onClick = { menuOpen = false; onToggleGrid() }
                )
                DropdownMenuItem(
                    text = { Text(stringResource(if (showBackfaces) R.string.hide_backfaces else R.string.show_backfaces)) },
                    onClick = { menuOpen = false; onToggleBackfaces() }
                )
            }
        }
    }
}
