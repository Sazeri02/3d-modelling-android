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

    private val owner = Any()
    private val trash = File(context.filesDir, "trash")
    private val backup = File(context.filesDir, "previous")

    private fun meta(f: File): ProjectMeta? {
        // Read only the length-prefixed UTF-8 title, including legacy names which lost their suffix.
        val title = runCatching {
            java.io.DataInputStream(f.inputStream().buffered()).use { stream ->
                fun word() = Integer.reverseBytes(stream.readInt())
                require(stream.readInt() == 0x544d5348)
                if (word() == 3) {
                    word()
                    require(stream.readInt() == 0x544d5348 && word() == 2)
                }
                val length = word()
                require(length in 0..65536)
                String(ByteArray(length).also(stream::readFully), Charsets.UTF_8)
            }
        }.getOrNull()
        if (title == null && f.extension != "tmesh") return null
        return ProjectMeta(f.name, title?.takeIf { it.isNotBlank() } ?: f.nameWithoutExtension.replace('_', ' '),
            f.lastModified(), f.length())
    }

    fun listProjects(): List<ProjectMeta> = projectsDir.listFiles().orEmpty()
        .filter { it.isFile && (it.extension == "tmesh" || it.name.length <= 48) && it.extension !in setOf("hist", "tmp") }
        .sortedByDescending { it.lastModified() }.mapNotNull(::meta)

    fun projectFile(fileName: String): File {
        require(fileName.isNotBlank() && File(fileName).name == fileName && fileName !in listOf(".", ".."))
        return File(projectsDir, fileName)
    }

    // Display names live in the document, never in the storage key.
    @Suppress("UNUSED_PARAMETER")
    fun createNewFileName(title: String): String = java.util.UUID.randomUUID().toString() + ".tmesh"

    fun createProject(title: String, template: Int): String? = synchronized(documents) {
        val name = createNewFileName(title)
        NativeEngine.nativeNewTemplate(template, title)
        activeOwner = owner
        activeFile = name
        if (saveCurrent(name)) name else {
            activeFile = null
            null
        }
    }

    private fun preserve(file: File): Boolean {
        if (!file.isFile) return true
        return runCatching {
            backup.mkdirs()
            // A hard link pins the previous inode across atomic rename without copying its contents.
            val link = File(backup, file.name + ".next")
            java.nio.file.Files.deleteIfExists(link.toPath())
            java.nio.file.Files.createLink(link.toPath(), file.toPath())
            java.nio.file.Files.move(link.toPath(), File(backup, file.name).toPath(),
                java.nio.file.StandardCopyOption.ATOMIC_MOVE, java.nio.file.StandardCopyOption.REPLACE_EXISTING)
            true
        }.getOrDefault(false)
    }

    fun saveCurrent(fileName: String): Boolean = synchronized(documents) {
        if (activeOwner !== owner || activeFile != fileName) return false
        val file = projectFile(fileName)
        preserve(file) && NativeEngine.nativeSaveProject(file.absolutePath)
    }

    fun loadProject(fileName: String): Boolean = synchronized(documents) {
        val file = projectFile(fileName)
        if (!file.isFile || !NativeEngine.nativeLoadProject(file.absolutePath)) return false
        activeOwner = owner
        activeFile = fileName
        true
    }

    fun recover(fileName: String): String? = synchronized(documents) {
        val previous = File(backup, projectFile(fileName).name)
        val title = meta(previous)?.title ?: return null
        val dest = projectFile(createNewFileName(title))
        if (NativeEngine.nativeCopyDocument(previous.path, dest.path, "$title Recovered") &&
            loadProject(dest.name)) dest.name else null
    }

    fun importInto(fileName: String, staged: File): Boolean = synchronized(documents) {
        activeOwner === owner && activeFile == fileName &&
            NativeEngine.nativeImportModel(staged.absolutePath, append = true)
    }

    fun renameProject(oldFileName: String, newTitle: String): ProjectMeta? = synchronized(documents) {
        val file = projectFile(oldFileName)
        if (!file.exists() || newTitle.isBlank() || !preserve(file)) return null
        if (!NativeEngine.nativeCopyDocument(file.absolutePath, file.absolutePath, newTitle)) return null
        if (activeOwner === owner && activeFile == oldFileName) NativeEngine.nativeRenameProject(newTitle)
        meta(file)
    }

    fun duplicateProject(fileName: String): ProjectMeta? = synchronized(documents) {
        val src = projectFile(fileName)
        val title = (meta(src)?.title ?: return null) + " Copy"
        val dst = projectFile(createNewFileName(title))
        if (NativeEngine.nativeCopyDocument(src.path, dst.path, title)) meta(dst) else null
    }

    private fun movePair(from: File, to: File): Boolean {
        if (!from.isFile || to.exists()) return false
        val old = File(from.path + ".hist")
        val new = File(to.path + ".hist")
        if (old.exists() && (new.exists() || !old.renameTo(new))) return false
        if (from.renameTo(to)) return true
        if (new.exists()) new.renameTo(old)
        return false
    }

    fun deleteProject(fileName: String): Boolean = synchronized(documents) {
        trash.mkdirs()
        if (!movePair(projectFile(fileName), File(trash, fileName))) return false
        File(trash, fileName).setLastModified(System.currentTimeMillis())
        if (activeFile == fileName) activeFile = null
        true
    }

    fun restoreLastDeleted(): Boolean = synchronized(documents) {
        val file = trash.listFiles()?.filter { it.isFile && it.extension != "hist" }
            ?.maxByOrNull { it.lastModified() } ?: return false
        movePair(file, projectFile(file.name))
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
        val suffix = rawName.substringAfterLast('.', "").lowercase()
        if (suffix !in setOf("obj", "stl", "glb", "gltf", "tmesh")) return null
        val target = runCatching { File.createTempFile("import_", ".$suffix", context.cacheDir) }.getOrNull() ?: return null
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
        private val documents = Any()
        private var activeOwner: Any? = null
        private var activeFile: String? = null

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
