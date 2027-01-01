package com.sazeri.thumbmesh.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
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
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.ContentCopy
import androidx.compose.material.icons.rounded.Delete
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
fun GalleryScreen(
    projects: List<ProjectMeta>,
    onCreateNew: (String) -> Unit,
    onOpenProject: (ProjectMeta) -> Unit,
    onDuplicateProject: (ProjectMeta) -> Unit,
    onDeleteProject: (ProjectMeta) -> Unit,
    onImportModel: () -> Unit,
    onReturnToEditor: () -> Unit
) {
    var showNewDialog by remember { mutableStateOf(false) }
    var newTitle by remember { mutableStateOf("Stylized Prop") }
    val dateFmt = remember { SimpleDateFormat("MMM d, HH:mm", Locale.getDefault()) }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(StudioColors.BgDeep)
            .systemBarsPadding()
            .padding(18.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Column(modifier = Modifier.weight(1f)) {
                Text("ThumbMesh", color = StudioColors.TextPrimary, fontSize = 26.sp, fontWeight = FontWeight.ExtraBold)
                Text("Offline 3D Studio · Game Assets & Props", color = StudioColors.TextMuted, fontSize = 12.sp)
            }
            TextButton(onClick = onReturnToEditor) {
                Text("Back to Canvas", color = StudioColors.AccentCyan)
            }
        }

        Row(horizontalArrangement = Arrangement.spacedBy(10.dp), modifier = Modifier.fillMaxWidth()) {
            Button(
                onClick = { showNewDialog = true },
                modifier = Modifier.weight(1f).height(50.dp),
                shape = RoundedCornerShape(14.dp),
                colors = ButtonDefaults.buttonColors(containerColor = StudioColors.AccentCyan)
            ) {
                Icon(Icons.Rounded.Add, contentDescription = null, modifier = Modifier.size(20.dp))
                Text(" New Project", fontWeight = FontWeight.Bold)
            }
            Button(
                onClick = onImportModel,
                modifier = Modifier.height(50.dp),
                shape = RoundedCornerShape(14.dp),
                colors = ButtonDefaults.buttonColors(containerColor = StudioColors.SurfaceElevated)
            ) {
                Icon(Icons.Rounded.FileUpload, contentDescription = null, tint = StudioColors.AccentAmber)
                Text(" Import", color = StudioColors.TextPrimary)
            }
        }

        Spacer(modifier = Modifier.height(4.dp))
        Text("Local Projects (${projects.size})", color = StudioColors.TextMuted, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)

        if (projects.isEmpty()) {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .weight(1f)
                    .clip(RoundedCornerShape(18.dp))
                    .background(StudioColors.SurfaceGlass)
                    .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(18.dp)),
                contentAlignment = Alignment.Center
            ) {
                Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Icon(Icons.Rounded.ViewInAr, contentDescription = null, tint = StudioColors.AccentCyan, modifier = Modifier.size(44.dp))
                    Text("No saved projects yet", color = StudioColors.TextPrimary, fontWeight = FontWeight.SemiBold)
                    Text("Tap New Project or jump back to the viewport.", color = StudioColors.TextMuted, fontSize = 12.sp)
                }
            }
        } else {
            LazyColumn(
                modifier = Modifier.weight(1f),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                items(projects, key = { it.fileName }) { proj ->
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(16.dp))
                            .background(StudioColors.SurfaceElevated)
                            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(16.dp))
                            .clickable { onOpenProject(proj) }
                            .padding(horizontal = 14.dp, vertical = 12.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Icon(Icons.Rounded.ViewInAr, contentDescription = null, tint = StudioColors.AccentCyan, modifier = Modifier.size(30.dp))
                        Column(modifier = Modifier.weight(1f).padding(horizontal = 12.dp)) {
                            Text(proj.title, color = StudioColors.TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
                            Text(
                                "${dateFmt.format(Date(proj.lastModifiedMs))} · ${(proj.sizeBytes / 1024).coerceAtLeast(1)} KB",
                                color = StudioColors.TextMuted,
                                fontSize = 11.sp
                            )
                        }
                        IconButton(onClick = { onDuplicateProject(proj) }) {
                            Icon(Icons.Rounded.ContentCopy, contentDescription = "Duplicate", tint = StudioColors.TextPrimary, modifier = Modifier.size(18.dp))
                        }
                        IconButton(onClick = { onDeleteProject(proj) }) {
                            Icon(Icons.Rounded.Delete, contentDescription = "Delete", tint = StudioColors.AccentRed, modifier = Modifier.size(18.dp))
                        }
                    }
                }
            }
        }
    }

    if (showNewDialog) {
        AlertDialog(
            onDismissRequest = { showNewDialog = false },
            title = { Text("Create New 3D Project") },
            text = {
                OutlinedTextField(
                    value = newTitle,
                    onValueChange = { newTitle = it },
                    singleLine = true,
                    label = { Text("Project name") }
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    val t = newTitle.trim().ifBlank { "Untitled Project" }
                    showNewDialog = false
                    onCreateNew(t)
                }) { Text("Create") }
            },
            dismissButton = {
                TextButton(onClick = { showNewDialog = false }) { Text("Cancel") }
            }
        )
    }
}
