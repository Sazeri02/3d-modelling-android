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
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import com.sazeri.thumbmesh.core.NativeEngine
import com.sazeri.thumbmesh.core.ProjectRepository
import com.sazeri.thumbmesh.core.SceneSummary
import com.sazeri.thumbmesh.ui.EditorScreen
import com.sazeri.thumbmesh.ui.GalleryScreen
import com.sazeri.thumbmesh.ui.theme.ThumbMeshTheme
import java.io.File

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()

        setContent {
            ThumbMeshTheme {
                val context = LocalContext.current
                val repo = remember { ProjectRepository(context) }

                var inGallery by remember { mutableStateOf(false) }
                var projects by remember { mutableStateOf(repo.listProjects()) }
                var currentFileName by remember { mutableStateOf("Hero_Prop.tmesh") }
                var summary by remember { mutableStateOf(SceneSummary()) }

                fun refresh() {
                    summary = NativeEngine.getSummary()
                    projects = repo.listProjects()
                }

                // SAF file picker for importing external .glb / .obj models
                val importLauncher = rememberLauncherForActivityResult(
                    contract = ActivityResultContracts.OpenDocument()
                ) { uri: Uri? ->
                    if (uri != null) {
                        val tmp = File(context.cacheDir, "import_temp.glb")
                        val nameGuess = uri.lastPathSegment?.lowercase() ?: ""
                        val target = if (nameGuess.endsWith(".obj")) File(context.cacheDir, "import_temp.obj") else tmp
                        context.contentResolver.openInputStream(uri)?.use { input ->
                            target.outputStream().use { out -> input.copyTo(out) }
                        }
                        if (NativeEngine.nativeImportModel(target.absolutePath, append = true)) {
                            inGallery = false
                            refresh()
                        }
                    }
                }

                LaunchedEffect(Unit) {
                    val existing = repo.listProjects()
                    if (existing.isNotEmpty()) {
                        currentFileName = existing.first().fileName
                        repo.loadProject(currentFileName)
                    } else {
                        NativeEngine.nativeNewProject("Hero Prop")
                        currentFileName = repo.createNewFileName("Hero Prop")
                        repo.saveCurrent(currentFileName)
                    }
                    refresh()
                }

                if (inGallery) {
                    GalleryScreen(
                        projects = projects,
                        onCreateNew = { title ->
                            NativeEngine.nativeNewProject(title)
                            currentFileName = repo.createNewFileName(title)
                            repo.saveCurrent(currentFileName)
                            inGallery = false
                            refresh()
                        },
                        onOpenProject = { meta ->
                            if (repo.loadProject(meta.fileName)) {
                                currentFileName = meta.fileName
                                inGallery = false
                                refresh()
                            }
                        },
                        onDuplicateProject = { meta ->
                            repo.duplicateProject(meta.fileName)
                            refresh()
                        },
                        onDeleteProject = { meta ->
                            repo.deleteProject(meta.fileName)
                            refresh()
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
                            repo.saveCurrent(currentFileName)
                            projects = repo.listProjects()
                            inGallery = true
                        },
                        onImportModel = { importLauncher.launch(arrayOf("*/*")) }
                    )
                }
            }
        }
    }
}
