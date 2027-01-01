package com.sazeri.thumbmesh.core

import android.app.ActivityManager
import android.content.Context
import android.net.Uri
import android.os.Build
import android.system.Os
import android.system.OsConstants
import androidx.core.content.pm.PackageInfoCompat

// Process-local totals only. Never pass file names, URIs, exception text, or a scene to the counters.
internal object Diagnostics {
    enum class Operation { SAVE, LOAD, EXPORT }
    private val attempts = LongArray(Operation.entries.size)
    private val failed = LongArray(Operation.entries.size)

    @Synchronized
    fun record(operation: Operation, ok: Boolean) {
        attempts[operation.ordinal]++
        if (!ok) failed[operation.ordinal]++
    }

    @Synchronized
    fun snapshot(): String = Operation.entries.joinToString("\n") { op ->
        val key = op.name.lowercase()
        "${key}_requests=${attempts[op.ordinal]}\n${key}_failed=${failed[op.ordinal]}"
    }

    fun report(context: Context): String {
        val info = context.packageManager.getPackageInfo(context.packageName, 0)
        val memory = context.getSystemService(ActivityManager::class.java)
        val abi = Build.SUPPORTED_ABIS.firstOrNull { it == "arm64-v8a" || it == "x86_64" } ?: "other"
        return buildString {
            appendLine("ThumbMesh diagnostics v1")
            appendLine("build=${PackageInfoCompat.getLongVersionCode(info)}")
            appendLine("android_api=${Build.VERSION.SDK_INT}")
            appendLine("primary_supported_abi=$abi")
            appendLine("page_bytes=${Os.sysconf(OsConstants._SC_PAGESIZE)}")
            appendLine("memory_class_mib=${memory?.memoryClass ?: 0}")
            appendLine("scope=current_process")
            appendLine(snapshot())
        }
    }

    fun write(context: Context, uri: Uri, report: String): Boolean {
        if (uri.scheme != "content") return false
        return runCatching {
            val out = context.contentResolver.openOutputStream(uri, "wt") ?: return false
            out.use { it.write(report.toByteArray(Charsets.UTF_8)) }
        }.isSuccess
    }
}
