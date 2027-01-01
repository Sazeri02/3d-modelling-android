package com.sazeri.thumbmesh.core

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.OpenableColumns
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

    fun renameProject(oldFileName: String, newTitle: String): ProjectMeta? {
        val src = projectFile(oldFileName)
        if (!src.exists()) return null
        val newName = createNewFileName(newTitle)
        val dst = projectFile(newName)
        if (!src.renameTo(dst)) return null
        val oldHist = File(src.absolutePath + ".hist")
        if (oldHist.exists()) oldHist.renameTo(File(dst.absolutePath + ".hist"))
        return ProjectMeta(dst.name, dst.nameWithoutExtension.replace('_', ' '), dst.lastModified(), dst.length())
    }

    fun duplicateProject(fileName: String): ProjectMeta? {
        val src = projectFile(fileName)
        if (!src.exists()) return null
        val newName = createNewFileName("${src.nameWithoutExtension} Copy")
        val dst = projectFile(newName)
        runCatching {
            src.copyTo(dst, overwrite = true)
            val srcHist = File(src.absolutePath + ".hist")
            if (srcHist.exists()) srcHist.copyTo(File(dst.absolutePath + ".hist"), overwrite = true)
        }.onFailure { return null }
        return ProjectMeta(dst.name, dst.nameWithoutExtension.replace('_', ' '), dst.lastModified(), dst.length())
    }

    fun deleteProject(fileName: String): Boolean {
        val f = projectFile(fileName)
        File(f.absolutePath + ".hist").delete()
        return f.delete()
    }

    /**
     * Resolves real display filename from SAF content:// URIs and copies to a safe cache file
     * preserving extension so the native magic-byte + extension importer works reliably.
     */
    fun stageImportUri(uri: Uri): File? {
        var displayName: String? = null
        runCatching {
            context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
                if (c.moveToFirst()) displayName = c.getString(0)
            }
        }
        val rawName = displayName ?: uri.lastPathSegment ?: "import_model.glb"
        val safeName = sanitizeFileName(rawName).ifBlank { "import_model.glb" }
        val target = File(context.cacheDir, "import_$safeName")
        return runCatching {
            context.contentResolver.openInputStream(uri)?.use { input ->
                target.outputStream().use { out -> input.copyTo(out) }
            } ?: return null
            if (target.exists() && target.length() > 0L) target else null
        }.getOrNull()
    }

    data class ExportResult(val file: File, val ext: String, val safeBaseName: String)

    /** Performs CPU/native 3D serialization to app cache; safe to call on Dispatchers.IO. */
    fun exportToFile(title: String, format: String): ExportResult? {
        val safe = sanitizeFileName(title).removeSuffix(".tmesh").ifBlank { "thumbmesh_model" }
        val ext = when {
            format.equals("obj", true) -> "obj"
            format.equals("stl", true) -> "stl"
            else -> "glb"
        }
        val outFile = File(exportsDir, "$safe.$ext")
        val ok = when (ext) {
            "obj" -> NativeEngine.nativeExportOBJ(outFile.absolutePath)
            "stl" -> NativeEngine.nativeExportSTL(outFile.absolutePath, binary = true)
            else -> NativeEngine.nativeExportGLB(outFile.absolutePath)
        }
        if (!ok || !outFile.exists()) return null
        return ExportResult(outFile, ext, safe)
    }

    /** Launches the Android share sheet for a previously exported file; call on Main thread. */
    fun shareExportedFile(result: ExportResult) {
        val outFile = result.file
        val ext = result.ext
        val safe = result.safeBaseName
        val authority = "${context.packageName}.fileprovider"
        if (ext == "obj") {
            val mtlFile = File(exportsDir, "$safe.mtl")
            if (mtlFile.exists()) {
                val uris = arrayListOf(
                    FileProvider.getUriForFile(context, authority, outFile),
                    FileProvider.getUriForFile(context, authority, mtlFile)
                )
                val intent = Intent(Intent.ACTION_SEND_MULTIPLE).apply {
                    type = "*/*"
                    putParcelableArrayListExtra(Intent.EXTRA_STREAM, uris)
                    putExtra(Intent.EXTRA_SUBJECT, "$safe.obj + $safe.mtl")
                    addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                }
                context.startActivity(Intent.createChooser(intent, "Export OBJ + MTL").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
                return
            }
        }

        val uri = FileProvider.getUriForFile(context, authority, outFile)
        val mime = when (ext) {
            "obj" -> "text/plain"
            "stl" -> "model/stl"
            else -> "model/gltf-binary"
        }
        val intent = Intent(Intent.ACTION_SEND).apply {
            type = mime
            putExtra(Intent.EXTRA_STREAM, uri)
            putExtra(Intent.EXTRA_SUBJECT, "$safe.$ext")
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        context.startActivity(Intent.createChooser(intent, "Export ${ext.uppercase()}").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
    }

    fun exportAndShare(title: String, format: String): Boolean {
        val exported = exportToFile(title, format) ?: return false
        shareExportedFile(exported)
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
