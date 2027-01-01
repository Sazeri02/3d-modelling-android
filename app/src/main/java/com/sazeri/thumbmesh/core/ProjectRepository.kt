package com.sazeri.thumbmesh.core

import android.content.Context
import android.content.Intent
import androidx.core.content.FileProvider
import java.io.File

class ProjectRepository(private val context: Context) {
    private val projectsDir: File = File(context.filesDir, "projects").apply { mkdirs() }
    private val exportsDir: File = File(context.cacheDir, "exports").apply { mkdirs() }

    fun listProjects(): List<ProjectMeta> {
        return projectsDir.listFiles { f -> f.isFile && f.extension == "tmesh" }
            ?.sortedByDescending { it.lastModified() }
            ?.map { f ->
                ProjectMeta(
                    fileName = f.name,
                    title = f.nameWithoutExtension.replace('_', ' '),
                    lastModifiedMs = f.lastModified(),
                    sizeBytes = f.length()
                )
            } ?: emptyList()
    }

    fun projectFile(fileName: String): File = File(projectsDir, sanitizeFileName(fileName))

    fun createNewFileName(title: String): String {
        val base = sanitizeFileName(title).ifBlank { "Untitled" }.removeSuffix(".tmesh")
        var candidate = "$base.tmesh"
        var idx = 2
        while (File(projectsDir, candidate).exists()) {
            candidate = "${base}_$idx.tmesh"
            idx++
        }
        return candidate
    }

    fun saveCurrent(fileName: String): Boolean {
        val file = projectFile(fileName)
        return NativeEngine.nativeSaveProject(file.absolutePath)
    }

    fun loadProject(fileName: String): Boolean {
        val file = projectFile(fileName)
        return file.exists() && NativeEngine.nativeLoadProject(file.absolutePath)
    }

    fun duplicateProject(fileName: String): ProjectMeta? {
        val src = projectFile(fileName)
        if (!src.exists()) return null
        val newName = createNewFileName("${src.nameWithoutExtension} Copy")
        val dst = projectFile(newName)
        src.copyTo(dst, overwrite = true)
        return ProjectMeta(dst.name, dst.nameWithoutExtension.replace('_', ' '), dst.lastModified(), dst.length())
    }

    fun deleteProject(fileName: String): Boolean {
        val f = projectFile(fileName)
        File(f.absolutePath + ".hist").delete()
        return f.delete()
    }

    fun exportAndShare(title: String, format: String): Boolean {
        val safe = sanitizeFileName(title).removeSuffix(".tmesh").ifBlank { "thumbmesh_model" }
        val ext = if (format.equals("obj", true)) "obj" else "glb"
        val outFile = File(exportsDir, "$safe.$ext")
        val ok = if (ext == "obj") {
            NativeEngine.nativeExportOBJ(outFile.absolutePath)
        } else {
            NativeEngine.nativeExportGLB(outFile.absolutePath)
        }
        if (!ok || !outFile.exists()) return false

        val uri = FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", outFile)
        val mime = if (ext == "obj") "text/plain" else "model/gltf-binary"
        val intent = Intent(Intent.ACTION_SEND).apply {
            type = mime
            putExtra(Intent.EXTRA_STREAM, uri)
            putExtra(Intent.EXTRA_SUBJECT, "$safe.$ext")
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        context.startActivity(Intent.createChooser(intent, "Export $ext").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        return true
    }

    companion object {
        fun sanitizeFileName(raw: String): String {
            return raw.trim()
                .replace('/', ' ')
                .replace('\\', ' ')
                .replace(Regex("[^a-zA-Z0-9._ -]"), "")
                .replace(Regex("\\s+"), "_")
                .take(48)
        }
    }
}
