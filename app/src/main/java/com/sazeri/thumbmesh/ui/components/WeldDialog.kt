package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.NativeEngine
import com.sazeri.thumbmesh.core.Quantity
import com.sazeri.thumbmesh.core.SceneSummary
import com.sazeri.thumbmesh.core.modelValue
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@Composable
fun WeldDialog(summary: SceneSummary, onDismiss: () -> Unit, onApplied: () -> Unit) {
    var all by remember { mutableStateOf(false) }
    var text by remember { mutableStateOf("1 mm") }
    var busy by remember { mutableStateOf(false) }
    var report by remember(text, all, summary.activeObjectId, summary.revision, summary.selectMode, summary.selectedCount) {
        mutableStateOf<IntArray?>(null)
    }
    val distance = text.modelValue(Quantity.Length)?.takeIf { it > 0 }
    val scope = rememberCoroutineScope()
    val focus = androidx.compose.ui.platform.LocalFocusManager.current
    val scroll = rememberScrollState()
    LaunchedEffect(report, scroll.maxValue) {
        if (report != null) scroll.scrollTo(scroll.maxValue)
    }
    val ticket = report?.firstOrNull()?.takeIf { it > 0 } ?: 0
    AlertDialog(
        onDismissRequest = { if (!busy) onDismiss() },
        title = { Text(stringResource(R.string.weld)) },
        text = {
            Column(Modifier.verticalScroll(scroll), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Column(Modifier.selectableGroup()) {
                    for (option in listOf(false, true)) {
                        Row(
                            Modifier.fillMaxWidth().heightIn(min = 48.dp)
                                .selectable(option == all, enabled = !busy, role = Role.RadioButton) { all = option },
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            RadioButton(selected = option == all, onClick = null, enabled = !busy)
                            Spacer(Modifier.width(8.dp))
                            Text(stringResource(if (option) R.string.weld_all else R.string.weld_selected))
                        }
                    }
                }
                OutlinedTextField(value = text, onValueChange = { text = it }, enabled = !busy,
                    singleLine = true, isError = distance == null, label = { Text(stringResource(R.string.weld_distance)) })
                if (busy) LinearProgressIndicator(Modifier.fillMaxWidth())
                report?.let { r ->
                    if (r[0] < 0) Text(stringResource(when (r[0]) {
                        -1 -> R.string.weld_changed
                        -2 -> R.string.weld_selection
                        -3 -> R.string.weld_none
                        -4 -> R.string.weld_empty
                        else -> R.string.weld_limit
                    }), color = MaterialTheme.colorScheme.error)
                    if (r[1] > 0) {
                        val pairs = (7..11 step 2).filter { r[it] > 0 }.joinToString(", ") {
                            "\u2066${r[it]} → ${r[it+1]}\u2069"
                        }
                        Text(stringResource(R.string.weld_pairs, r[1], pairs))
                        Text(stringResource(R.string.weld_loss, r[6], r[2], r[3], r[4], r[5]))
                    }
                }
            }
        },
        confirmButton = {
            TextButton(enabled = !busy && distance != null, onClick = {
                if (distance == null || busy) return@TextButton
                focus.clearFocus()
                busy = true
                scope.launch {
                    val result = withContext(Dispatchers.Default) {
                        NativeEngine.nativeWeld(summary.activeObjectId, summary.revision, all, distance, ticket)
                    }
                    busy = false
                    if (result[0] == 0) onApplied() else report = result
                }
            }) { Text(stringResource(if (ticket == 0) R.string.weld_preview else R.string.apply)) }
        },
        dismissButton = {
            TextButton(enabled = !busy, onClick = onDismiss) { Text(stringResource(R.string.cancel)) }
        }
    )
}
