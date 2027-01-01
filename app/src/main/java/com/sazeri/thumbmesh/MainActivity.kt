package com.sazeri.thumbmesh

import androidx.activity.compose.BackHandler
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.saveable.rememberSaveable
import com.sazeri.thumbmesh.core.ProjectMeta
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import com.sazeri.thumbmesh.core.NativeEngine
import com.sazeri.thumbmesh.core.ProjectRepository
import com.sazeri.thumbmesh.core.SceneSummary
import com.sazeri.thumbmesh.ui.EditorScreen
import com.sazeri.thumbmesh.ui.GalleryScreen
import com.sazeri.thumbmesh.ui.theme.ThumbMeshTheme
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()

        setContent {
            ThumbMeshTheme {
                val context = LocalContext.current
                val scope = rememberCoroutineScope()
                val repo = remember { ProjectRepository(context) }

                var inGallery by rememberSaveable { mutableStateOf(false) }
                var requestedFile by rememberSaveable { mutableStateOf<String?>(null) }
                var current by remember { mutableStateOf<String?>(null) }
                var projects by remember { mutableStateOf(emptyList<ProjectMeta>()) }
                var summary by remember { mutableStateOf(SceneSummary()) }
                var busy by remember { mutableStateOf(true) }
                var problem by remember { mutableStateOf<String?>(null) }
                var recovery by remember { mutableStateOf<String?>(null) }
                var importTarget by rememberSaveable { mutableStateOf<String?>(null) }
                var pendingRefresh by remember { mutableStateOf<kotlinx.coroutines.Job?>(null) }

                suspend fun refreshGallery() {
                    projects = withContext(Dispatchers.IO) { repo.listProjects() }
                }

                fun refresh() {
                    pendingRefresh?.cancel()
                    pendingRefresh = scope.launch {
                        summary = withContext(Dispatchers.Default) { NativeEngine.getSummary() }
                    }
                }

                suspend fun bind(name: String) {
                    current = name
                    requestedFile = name
                    summary = withContext(Dispatchers.Default) { NativeEngine.getSummary() }
                    if (summary.historyDiscarded) problem = "The undo history did not match this project. A new history was started."
                }

                fun transition(action: suspend () -> Unit) {
                    if (busy) return
                    busy = true
                    pendingRefresh?.cancel()
                    scope.launch {
                        try {
                            action()
                        } catch (e: java.io.IOException) {
                            problem = "Storage unavailable. Check free space and try again."
                        } finally {
                            busy = false
                        }
                    }
                }

                suspend fun open(name: String) {
                    if (withContext(Dispatchers.IO) { repo.loadProject(name) }) {
                        bind(name)
                        inGallery = false
                    } else {
                        recovery = name
                        problem = "Could not open this project. Its files have been preserved. Try recovering a previous save as a new copy."
                        inGallery = true
                    }
                }

                var backupSource by rememberSaveable { mutableStateOf<String?>(null) }
                val backupPicker = rememberLauncherForActivityResult(
                    ActivityResultContracts.CreateDocument("application/octet-stream")
                ) { uri ->
                    val source = backupSource
                    backupSource = null
                    if (uri != null && source != null) transition {
                        if (!withContext(Dispatchers.IO) { repo.writeBackup(source, uri) })
                            problem = "Backup failed. The local project is unchanged."
                    }
                }
                val restorePicker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
                    if (uri != null) transition {
                        if (withContext(Dispatchers.IO) { repo.restoreBackup(uri) } == null)
                            problem = "This file could not be restored. Choose a ThumbMesh project."
                        refreshGallery()
                    }
                }

                val importLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { uris ->
                    val target = importTarget
                    importTarget = null
                    if (uris.isNotEmpty() && target != null && current == target) transition {
                        if (withContext(Dispatchers.IO) { repo.importSelection(target, uris) }) {
                            bind(target)
                            inGallery = false
                            if (!withContext(Dispatchers.IO) { repo.saveCurrent(target) }) problem = "Import succeeded but saving failed."
                        } else problem = "Import failed. Select one supported model and its companion files together. The project is unchanged."
                    }
                }

                fun pickModel() {
                    importTarget = current
                    if (current != null) importLauncher.launch(arrayOf("*/*"))
                    else problem = "Open or create a project before appending a model."
                }

                LaunchedEffect(Unit) {
                    val memory = context.getSystemService(android.app.ActivityManager::class.java)
                    withContext(Dispatchers.Default) {
                        NativeEngine.nativeSetMemoryBudget(if (memory.isLowRamDevice) 48 else memory.memoryClass/2)
                    }
                    val restoreGallery = inGallery
                    refreshGallery()
                    val name = requestedFile ?: projects.firstOrNull()?.fileName
                    if (name != null) {
                        open(name)
                        if (restoreGallery) inGallery = true
                    } else {
                        val created = withContext(Dispatchers.IO) { repo.createProject("Hero Prop", 0) }
                        if (created == null) {
                            problem = "Could not create a project. Check available storage."
                            inGallery = true
                        } else bind(created)
                    }
                    busy = false
                }

                val active = current
                BackHandler(enabled = busy || (inGallery && active != null)) { if (!busy) inGallery = false }
                if (busy) {
                    androidx.compose.material3.CircularProgressIndicator()
                } else if (inGallery || active == null) {
                    GalleryScreen(
                        projects = projects,
                        hasActive = active != null,
                        onBackup = { project ->
                            backupSource = project.fileName
                            val title = ProjectRepository.sanitizeFileName(project.title).ifBlank { "Project" }
                            backupPicker.launch("$title.tmesh")
                        },
                        onRestoreBackup = { restorePicker.launch(arrayOf("*/*")) },
                        onRestore = { transition {
                            if (!withContext(Dispatchers.IO) { repo.restoreLastDeleted() }) problem = "No project could be restored."
                            refreshGallery()
                        } },
                        onCreateNew = { title, templateId -> transition {
                            val created = withContext(Dispatchers.IO) { repo.createProject(title, templateId) }
                            if (created == null) {
                                current = null
                                problem = "Creation failed. Your previous project is still in the gallery."
                            } else {
                                bind(created)
                                inGallery = false
                            }
                        } },
                        onOpenProject = { transition { open(it.fileName) } },
                        onRenameProject = { meta, title -> transition {
                            if (withContext(Dispatchers.IO) { repo.renameProject(meta.fileName, title) } == null) {
                                problem = "Rename failed."
                            } else if (active == meta.fileName) bind(active)
                            refreshGallery()
                        } },
                        onDuplicateProject = { meta -> transition {
                            if (withContext(Dispatchers.IO) { repo.duplicateProject(meta.fileName) } == null) problem = "Copy failed."
                            refreshGallery()
                        } },
                        onDeleteProject = { meta -> transition {
                            if (!withContext(Dispatchers.IO) { repo.deleteProject(meta.fileName) }) {
                                problem = "Could not move project to trash."
                            } else if (active == meta.fileName) {
                                current = null
                                requestedFile = null
                            }
                            refreshGallery()
                        } },
                        onImportModel = ::pickModel,
                        onReturnToEditor = { if (active != null) inGallery = false }
                    )
                } else {
                    EditorScreen(
                        repo = repo,
                        currentFileName = active,
                        summary = summary,
                        onRefreshSummary = ::refresh,
                        onOpenGallery = {
                            transition {
                                if (withContext(Dispatchers.IO) { repo.saveCurrent(active) }) {
                                    refreshGallery()
                                    inGallery = true
                                } else problem = "Could not save. Your project remains open."
                            }
                        },
                        onImportModel = ::pickModel
                    )
                }

                problem?.let { message ->
                    val failed = recovery
                    fun close() { recovery = null; problem = null }
                    AlertDialog(
                        onDismissRequest = ::close,
                        title = { Text("Project storage") },
                        text = { Text(message) },
                        confirmButton = { TextButton(onClick = ::close) { Text("Close") } },
                        dismissButton = {
                            if (failed != null) TextButton(onClick = {
                                close()
                                transition {
                                    val copy = withContext(Dispatchers.IO) { repo.recover(failed) }
                                    if (copy == null) problem = "No readable prior save was found."
                                    else { bind(copy); inGallery = false }
                                }
                            }) { Text(androidx.compose.ui.res.stringResource(R.string.save_as_copy)) }
                        }
                    )
                }
            }
        }
    }
}
