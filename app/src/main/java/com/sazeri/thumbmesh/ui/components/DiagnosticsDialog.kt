package com.sazeri.thumbmesh.ui.components

import android.widget.Toast
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.Diagnostics
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@Composable
internal fun DiagnosticsDialog(open: Boolean, dismiss: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var report by rememberSaveable { mutableStateOf<String?>(null) }
    var waiting by rememberSaveable { mutableStateOf(false) }
    fun notifyResult(ok: Boolean) {
        val message = if (ok) R.string.report_saved else R.string.report_failed
        Toast.makeText(context, message, Toast.LENGTH_LONG).show()
    }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { uri ->
        waiting = false
        val reviewed = report
        if (uri != null && reviewed != null) {
            scope.launch {
                val ok = withContext(Dispatchers.IO) { Diagnostics.write(context, uri, reviewed) }
                notifyResult(ok)
                if (ok) dismiss()
            }
        }
    }
    LaunchedEffect(open) {
        if (!open) report = null
        else if (report == null) {
            report = withContext(Dispatchers.IO) { runCatching { Diagnostics.report(context) }.getOrNull() }
            if (report == null) {
                notifyResult(false)
                dismiss()
            }
        }
    }
    val preview = report ?: return
    if (open) AlertDialog(
        onDismissRequest = dismiss,
        title = { Text(stringResource(R.string.report_title)) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Text(stringResource(R.string.report_scope))
                Text(preview, fontFamily = FontFamily.Monospace, style = MaterialTheme.typography.bodySmall)
            }
        },
        confirmButton = {
            TextButton(enabled = !waiting, onClick = {
                waiting = true
                runCatching { picker.launch("ThumbMesh-diagnostics.txt") }.onFailure {
                    waiting = false
                    notifyResult(false)
                }
            }) { Text(stringResource(R.string.save)) }
        },
        dismissButton = { TextButton(onClick = dismiss) { Text(stringResource(R.string.cancel)) } }
    )
}
