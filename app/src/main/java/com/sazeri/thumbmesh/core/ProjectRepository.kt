package com.sazeri.thumbmesh.core

import com.sazeri.thumbmesh.R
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
    private var savedRevision = Long.MIN_VALUE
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
                    require(stream.readInt() == 0x544d5348 && word() in listOf(2, 4))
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
            val previous = File(backup, file.name)
            // A 2.0 scene and its undo file must reach recovery as one generation.
            // After migration a leftover sidecar must not override embedded history.
            if (file.resolveSibling(file.name + ".hist").isFile) {
                val embedded = java.io.DataInputStream(file.inputStream()).use {
                    require(it.readInt() == 0x544d5348)
                    Integer.reverseBytes(it.readInt()) == 3
                }
                if (!embedded) {
                    val title = meta(file)?.title ?: return@runCatching false
                    return@runCatching NativeEngine.nativeCopyDocument(file.path, previous.path, title)
                }
            }
            // Some Android filesystems disallow hard links. Sync the previous
            // generation before atomically replacing its backup on the same volume.
            val temp = File.createTempFile("backup_", ".tmp", backup)
            try {
                temp.outputStream().use { output ->
                    file.inputStream().use { input -> check(input.copyTo(output) == file.length()) }
                    output.fd.sync()
                }
                temp.renameTo(previous)
            } finally {
                temp.delete()
            }
        }.getOrDefault(false)
    }

    fun saveCurrent(fileName: String): Boolean =
        saveBound(fileName).also { Diagnostics.record(Diagnostics.Operation.SAVE, it) }

    private fun saveBound(fileName: String): Boolean = synchronized(documents) {
        if (activeOwner !== owner || activeFile != fileName) return false
        val file = projectFile(fileName)
        // Duplicate lifecycle callbacks must not rotate the only good backup.
        // Sample before saving so an edit racing serialization is retried.
        val revision = NativeEngine.nativeDocumentRevision()
        if (file.isFile && savedRevision == revision) return true
        if (!preserve(file) || !NativeEngine.nativeSaveProject(file.absolutePath)) return false
        savedRevision = revision
        true
    }

    fun loadProject(fileName: String): Boolean =
        loadAndBind(fileName).also { Diagnostics.record(Diagnostics.Operation.LOAD, it) }

    private fun loadAndBind(fileName: String): Boolean = synchronized(documents) {
        val file = projectFile(fileName)
        if (!file.isFile || !NativeEngine.nativeLoadProject(file.absolutePath)) {
            if (activeFile == fileName) activeFile = null
            return false
        }
        activeOwner = owner
        activeFile = fileName
        savedRevision = NativeEngine.nativeDocumentRevision()
        true
    }

    fun recover(fileName: String): String? = synchronized(documents) {
        val previous = File(backup, projectFile(fileName).name)
        val title = meta(previous)?.title ?: return null
        val dest = projectFile(createNewFileName(title))
        if (NativeEngine.nativeCopyDocument(previous.path, dest.path, context.getString(R.string.recovered_title, title)) &&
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
        val title = context.getString(R.string.copy_title, meta(src)?.title ?: return null)
        val dst = projectFile(createNewFileName(title))
        if (NativeEngine.nativeCopyDocument(src.path, dst.path, title)) meta(dst) else null
    }

    private fun movePair(from: File, to: File): Boolean {
        if (!from.isFile || to.exists()) return false
        val old = File(from.path + ".hist")
        val new = File(to.path + ".hist")
        val movedSidecar = old.exists()
        if (movedSidecar && (new.exists() || !old.renameTo(new))) return false
        if (from.renameTo(to)) return true
        if (movedSidecar) new.renameTo(old)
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

    private fun displayName(uri: Uri): String =
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
            ?.use { if (it.moveToFirst()) it.getString(0) else null }
            ?: uri.lastPathSegment?.substringAfterLast('/') ?: "model.glb"

    /** One private staging directory per selection, with the original sibling names. */
    fun importSelection(fileName: String, uris: List<Uri>): Boolean {
        val folder = File(context.cacheDir, java.util.UUID.randomUUID().toString())
        if (!folder.mkdir()) return false
        return try {
            val staged = uris.map { uri ->
                val name = displayName(uri)
                require(name.isNotBlank() && name == File(name).name && name !in listOf(".", ".."))
                val file = File(folder, name)
                require(file.createNewFile())
                context.contentResolver.openInputStream(uri)!!.use { input ->
                    file.outputStream().use { output -> input.copyTo(output) }
                }
                file
            }
            val model = staged.singleOrNull { it.extension.lowercase() in setOf("obj","glb","gltf","stl") }
            model != null && importInto(fileName, model)
        } catch (e: Exception) {
            false
        } finally {
            folder.deleteRecursively()
        }
    }

    /** Gallery actions operate on a saved file, independent of the active editor. */
    fun writeBackup(fileName: String, target: Uri): Boolean = synchronized(documents) {
        runCatching {
            val file = projectFile(fileName)
            val bundle = File.createTempFile("portable_", ".tmesh", context.cacheDir)
            try {
                val title = meta(file)?.title ?: return false
                if (!NativeEngine.nativeCopyDocument(file.path, bundle.path, title)) return false
                context.contentResolver.openOutputStream(target, "wt")?.use { output ->
                    bundle.inputStream().use { input -> input.copyTo(output) == bundle.length() }
                } == true
            } finally {
                bundle.delete()
            }
        }.getOrDefault(false)
    }

    fun restoreBackup(uri: Uri): ProjectMeta? = synchronized(documents) {
        val source = File.createTempFile("portable_", ".tmesh", context.cacheDir)
        try {
            context.contentResolver.openInputStream(uri)?.use { input ->
                source.outputStream().use { output -> input.copyTo(output) }
            } ?: return null
            val title = meta(source)?.title ?: return null
            val copy = projectFile(createNewFileName(title))
            if (NativeEngine.nativeCopyDocument(source.path, copy.path, title)) meta(copy) else null
        } catch (e: Exception) {
            null
        } finally {
            source.delete()
        }
    }

    data class ExportResult(val file: File, val ext: String, val safeBaseName: String)

    /** Performs CPU/native 3D serialization to app cache; safe to call on Dispatchers.IO. */
    fun exportToFile(fileName: String, title: String, format: String): ExportResult? =
        exportBound(fileName, title, format).also { Diagnostics.record(Diagnostics.Operation.EXPORT, it != null) }

    private fun exportBound(fileName: String, title: String, format: String): ExportResult? = synchronized(documents) {
        if (activeOwner !== owner || activeFile != fileName) return null
        val safe = sanitizeFileName(title).removeSuffix(".tmesh").ifBlank { "thumbmesh_model" } + "_" + java.util.UUID.randomUUID().toString().take(8)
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
                context.startActivity(Intent.createChooser(intent, context.getString(R.string.export_obj)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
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
        context.startActivity(Intent.createChooser(intent, context.getString(R.string.export_type, ext.uppercase())).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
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
