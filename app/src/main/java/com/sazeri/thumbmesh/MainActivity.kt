package com.sazeri.thumbmesh

import android.net.Uri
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

                var inGallery by remember { mutableStateOf(false) }
                var projects by remember { mutableStateOf(repo.listProjects()) }
                var currentFileName by remember { mutableStateOf("Hero_Prop.tmesh") }
                var summary by remember { mutableStateOf(SceneSummary()) }

                fun refresh() {
                    summary = NativeEngine.getSummary()
                    projects = repo.listProjects()
                }

                // Async SAF file picker for importing external .glb / .gltf / .obj / .stl models
                val importLauncher = rememberLauncherForActivityResult(
                    contract = ActivityResultContracts.OpenDocument()
                ) { uri: Uri? ->
                    if (uri != null) {
                        scope.launch {
                            val ok = withContext(Dispatchers.IO) {
                                val staged = repo.stageImportUri(uri) ?: return@withContext false
                                val imported = NativeEngine.nativeImportModel(staged.absolutePath, append = true)
                                staged.delete()
                                imported
                            }
                            if (ok) {
                                inGallery = false
                                refresh()
                            }
                        }
                    }
                }

                LaunchedEffect(Unit) {
                    withContext(Dispatchers.IO) {
                        val existing = repo.listProjects()
                        if (existing.isNotEmpty()) {
                            currentFileName = existing.first().fileName
                            repo.loadProject(currentFileName)
                        } else {
                            NativeEngine.nativeNewProject("Hero Prop")
                            currentFileName = repo.createNewFileName("Hero Prop")
                            repo.saveCurrent(currentFileName)
                        }
                    }
                    refresh()
                }

                if (inGallery) {
                    GalleryScreen(
                        projects = projects,
                        onCreateNew = { title, templateId ->
                            scope.launch {
                                val fileName = withContext(Dispatchers.IO) {
                                    NativeEngine.nativeNewTemplate(templateId, title)
                                    val fn = repo.createNewFileName(title)
                                    repo.saveCurrent(fn)
                                    fn
                                }
                                currentFileName = fileName
                                inGallery = false
                                refresh()
                            }
                        },
                        onOpenProject = { meta ->
                            scope.launch {
                                val ok = withContext(Dispatchers.IO) { repo.loadProject(meta.fileName) }
                                if (ok) {
                                    currentFileName = meta.fileName
                                    inGallery = false
                                    refresh()
                                }
                            }
                        },
                        onRenameProject = { meta, newTitle ->
                            scope.launch {
                                val renamed = withContext(Dispatchers.IO) {
                                    val res = repo.renameProject(meta.fileName, newTitle)
                                    if (res != null && currentFileName == meta.fileName) {
                                        NativeEngine.nativeRenameProject(newTitle)
                                        currentFileName = res.fileName
                                    }
                                    res
                                }
                                if (renamed != null) refresh()
                            }
                        },
                        onDuplicateProject = { meta ->
                            scope.launch {
                                withContext(Dispatchers.IO) { repo.duplicateProject(meta.fileName) }
                                refresh()
                            }
                        },
                        onDeleteProject = { meta ->
                            scope.launch {
                                withContext(Dispatchers.IO) { repo.deleteProject(meta.fileName) }
                                refresh()
                            }
                        },
                        onImportModel = { importLauncher.launch(arrayOf("*/*")) },
                        onReturnToEditor = { inGallery = false }
                    )
                } else {
                    EditorScreen(
                        repo = repo,
                        currentFileName = currentFileName,
                        summary = summary,
                        onRefreshSummary = { refresh() },
                        onOpenGallery = {
                            scope.launch {
                                withContext(Dispatchers.IO) { repo.saveCurrent(currentFileName) }
                                projects = repo.listProjects()
                                inGallery = true
                            }
                        },
                        onImportModel = { importLauncher.launch(arrayOf("*/*")) }
                    )
                }
            }
        }
    }
}
