package com.sazeri.thumbmesh.ui

import androidx.compose.ui.res.stringResource
import com.sazeri.thumbmesh.R
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.selection.selectable
import androidx.compose.ui.semantics.Role
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.ContentCopy
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material.icons.rounded.Edit
import androidx.compose.material.icons.rounded.FileUpload
import androidx.compose.material.icons.rounded.ViewInAr
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.ProjectMeta
import com.sazeri.thumbmesh.ui.theme.StudioColors
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

@Composable
private fun templates() = listOf(
    Triple(0, stringResource(R.string.hero_cube), stringResource(R.string.quad_starter)),
    Triple(1, stringResource(R.string.scifi_crate), stringResource(R.string.beveled_surface)),
    Triple(2, stringResource(R.string.sculpt_bust), stringResource(R.string.mirror_subd)),
    Triple(3, stringResource(R.string.terrain_patch), stringResource(R.string.landscape))
)

@Composable
fun GalleryScreen(
    projects: List<ProjectMeta>,
    hasActive: Boolean,
    onRestore: () -> Unit,
    onRestoreBackup: () -> Unit,
    onBackup: (ProjectMeta) -> Unit,
    onCreateNew: (title: String, templateId: Int) -> Unit,
    onOpenProject: (ProjectMeta) -> Unit,
    onRenameProject: (ProjectMeta, String) -> Unit,
    onDuplicateProject: (ProjectMeta) -> Unit,
    onDeleteProject: (ProjectMeta) -> Unit,
    onImportModel: () -> Unit,
    onReturnToEditor: () -> Unit
) {
    var showNewDialog by remember { mutableStateOf(false) }
    val projectTemplates = templates()
    val initialTitle = stringResource(R.string.default_title)
    val fallbackTitle = stringResource(R.string.untitled)
    var newTitle by remember { mutableStateOf(initialTitle) }
    var selectedTemplate by remember { mutableIntStateOf(0) }
    var deleting by remember { mutableStateOf<ProjectMeta?>(null) }
    var renameTarget by remember { mutableStateOf<ProjectMeta?>(null) }
    var renameTitle by remember { mutableStateOf("") }
    val dateFmt = remember { SimpleDateFormat("MMM d, HH:mm", Locale.getDefault()) }

    LazyColumn(
        modifier = Modifier
            .fillMaxSize()
            .background(StudioColors.BgDeep)
            .systemBarsPadding()
            .padding(18.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        item {
        Column(modifier = Modifier.fillMaxWidth()) {
            Column {
                Text("ThumbMesh Studio", color = StudioColors.TextPrimary, fontSize = 24.sp, fontWeight = FontWeight.ExtraBold)
                Text(stringResource(R.string.project_formats), color = StudioColors.TextMuted, fontSize = 12.sp)
            }
            Row(modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())) {
            TextButton(onClick = onRestoreBackup) { Text(stringResource(R.string.restore_backup)) }
            TextButton(onClick = onRestore) { Text(stringResource(R.string.undo_trash)) }
            TextButton(enabled = hasActive, onClick = onReturnToEditor) {
                Text(stringResource(R.string.canvas), color = StudioColors.AccentCyan, fontWeight = FontWeight.Bold)
            }
            }
        }

        Row(horizontalArrangement = Arrangement.spacedBy(10.dp), modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())) {
            Button(
                onClick = { showNewDialog = true },
                modifier = Modifier.heightIn(min = 48.dp),
                shape = RoundedCornerShape(14.dp),
                colors = ButtonDefaults.buttonColors(containerColor = StudioColors.AccentCyan)
            ) {
                Icon(Icons.Rounded.Add, contentDescription = null, modifier = Modifier.size(20.dp))
                Text(stringResource(R.string.new_project), fontWeight = FontWeight.Bold)
            }
            Button(
                enabled = hasActive,
                onClick = onImportModel,
                modifier = Modifier.heightIn(min = 48.dp),
                shape = RoundedCornerShape(14.dp),
                colors = ButtonDefaults.buttonColors(containerColor = StudioColors.SurfaceElevated)
            ) {
                Icon(Icons.Rounded.FileUpload, contentDescription = null, tint = StudioColors.AccentAmber)
                Text(stringResource(R.string.append), color = StudioColors.TextPrimary)
            }
        }

        // Quick-start studio templates
        Text(stringResource(R.string.templates), color = StudioColors.TextMuted, fontSize = 11.sp, fontWeight = FontWeight.SemiBold)
        Row(
            modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            projectTemplates.forEach { (id, title, subtitle) ->
                Column(
                    modifier = Modifier
                        .clip(RoundedCornerShape(14.dp))
                        .background(StudioColors.SurfaceElevated)
                        .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(14.dp))
                        .clickable { onCreateNew(title, id) }
                        .padding(horizontal = 12.dp, vertical = 10.dp),
                    verticalArrangement = Arrangement.spacedBy(2.dp)
                ) {
                    Text(title, color = StudioColors.AccentCyan, fontSize = 12.sp, fontWeight = FontWeight.Bold)
                    Text(subtitle, color = StudioColors.TextMuted, fontSize = 10.sp)
                }
            }
        }

        Spacer(modifier = Modifier.height(2.dp))
        Text(stringResource(R.string.local_projects, projects.size), color = StudioColors.TextMuted, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)

        }
        if (projects.isEmpty()) {
            item {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(18.dp))
                    .background(StudioColors.SurfaceGlass)
                    .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(18.dp)),
                contentAlignment = Alignment.Center
            ) {
                Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Icon(Icons.Rounded.ViewInAr, contentDescription = null, tint = StudioColors.AccentCyan, modifier = Modifier.size(44.dp))
                    Text(stringResource(R.string.no_projects), color = StudioColors.TextPrimary, fontWeight = FontWeight.SemiBold)
                    Text(stringResource(R.string.choose_template), color = StudioColors.TextMuted, fontSize = 12.sp)
                }
            }
            }
        } else {
                items(projects, key = { it.fileName }) { proj ->
                    Column(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(16.dp))
                            .background(StudioColors.SurfaceElevated)
                            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(16.dp))
                            .clickable { onOpenProject(proj) }
                            .padding(horizontal = 14.dp, vertical = 12.dp)
                    ) {
                        Column {
                            Text(proj.title, color = StudioColors.TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
                            Text(
                                stringResource(R.string.project_details, dateFmt.format(Date(proj.lastModifiedMs)), (proj.sizeBytes / 1024).coerceAtLeast(1)),
                                color = StudioColors.TextMuted,
                                fontSize = 11.sp
                            )
                        }
                        Row(modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())) {
                        TextButton(onClick = { onBackup(proj) }) { Text(stringResource(R.string.project_backup)) }
                        IconButton(onClick = { renameTarget = proj; renameTitle = proj.title }, modifier = Modifier.size(48.dp)) {
                            Icon(Icons.Rounded.Edit, contentDescription = stringResource(R.string.rename_item, proj.title), tint = StudioColors.TextMuted, modifier = Modifier.size(17.dp))
                        }
                        IconButton(onClick = { onDuplicateProject(proj) }, modifier = Modifier.size(48.dp)) {
                            Icon(Icons.Rounded.ContentCopy, contentDescription = stringResource(R.string.duplicate_item, proj.title), tint = StudioColors.TextPrimary, modifier = Modifier.size(17.dp))
                        }
                        IconButton(onClick = { deleting = proj }, modifier = Modifier.size(48.dp)) {
                            Icon(Icons.Rounded.Delete, contentDescription = stringResource(R.string.delete_item, proj.title), tint = StudioColors.AccentRed, modifier = Modifier.size(17.dp))
                        }
                        }
                    }
                }
        }
    }

    deleting?.let { project ->
        AlertDialog(onDismissRequest = { deleting = null },
            title = { Text(stringResource(R.string.trash_title)) },
            text = { Text(project.title) },
            confirmButton = { TextButton(onClick = {
                deleting = null
                onDeleteProject(project)
            }) { Text(stringResource(R.string.trash_move)) } },
            dismissButton = { TextButton(onClick = { deleting = null }) { Text(stringResource(R.string.cancel)) } })
    }

    if (showNewDialog) {
        AlertDialog(
            onDismissRequest = { showNewDialog = false },
            title = { Text(stringResource(R.string.create_title)) },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    OutlinedTextField(
                        value = newTitle,
                        onValueChange = { newTitle = it },
                        singleLine = true,
                        label = { Text(stringResource(R.string.project_name)) }
                    )
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.horizontalScroll(rememberScrollState())) {
                        projectTemplates.forEach { (id, title, _) ->
                            val sel = selectedTemplate == id
                            Text(
                                text = title,
                                fontSize = 11.sp,
                                fontWeight = FontWeight.Bold,
                                color = if (sel) StudioColors.BgDeep else StudioColors.TextPrimary,
                                modifier = Modifier
                                    .clip(RoundedCornerShape(8.dp))
                                    .background(if (sel) StudioColors.AccentCyan else StudioColors.BgDeep)
                                    .heightIn(min = 48.dp)
                                    .selectable(selected = sel, role = Role.RadioButton) { selectedTemplate = id }
                                    .padding(horizontal = 10.dp, vertical = 6.dp)
                            )
                        }
                    }
                }
            },
            confirmButton = {
                TextButton(onClick = {
                    val t = newTitle.trim().ifBlank { fallbackTitle }
                    showNewDialog = false
                    onCreateNew(t, selectedTemplate)
                }) { Text(stringResource(R.string.create)) }
            },
            dismissButton = {
                TextButton(onClick = { showNewDialog = false }) { Text(stringResource(R.string.cancel)) }
            }
        )
    }

    if (renameTarget != null) {
        AlertDialog(
            onDismissRequest = { renameTarget = null },
            title = { Text(stringResource(R.string.rename_project)) },
            text = {
                OutlinedTextField(
                    value = renameTitle,
                    onValueChange = { renameTitle = it },
                    singleLine = true,
                    label = { Text(stringResource(R.string.new_name)) }
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    val t = renameTitle.trim()
                    if (t.isNotEmpty()) onRenameProject(renameTarget!!, t)
                    renameTarget = null
                }) { Text(stringResource(R.string.rename)) }
            },
            dismissButton = {
                TextButton(onClick = { renameTarget = null }) { Text(stringResource(R.string.cancel)) }
            }
        )
    }
}
