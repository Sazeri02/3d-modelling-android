package com.sazeri.thumbmesh.ui

import com.sazeri.thumbmesh.core.modelReadout
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.modelValue
import com.sazeri.thumbmesh.core.Quantity
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import com.sazeri.thumbmesh.core.PivotMode
import com.sazeri.thumbmesh.core.SceneSummary

@Composable
internal fun PivotDialog(
    summary: SceneSummary,
    dismiss: () -> Unit,
    preset: (PivotMode) -> Unit,
    custom: (List<Float>) -> Unit
) {
    val locale = LocalContext.current.resources.configuration.locales[0]
    val fields = remember { summary.pivotCoordinates.map { mutableStateOf(it.modelReadout(locale)) } }
    val values = fields.map { it.value.modelValue(Quantity.Length) ?: Float.NaN }
    AlertDialog(
        onDismissRequest = dismiss,
        title = { Text(stringResource(R.string.transform_pivot)) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                PivotMode.entries.filter { it != PivotMode.Cursor3D }.forEach { mode ->
                    TextButton(onClick = { preset(mode) }) { Text(mode.localized(LocalContext.current)) }
                }
                Text(stringResource(R.string.world_point))
                fields.forEachIndexed { i, field ->
                    OutlinedTextField(
                        value = field.value, onValueChange = { field.value = it },
                        label = { Text("${"XYZ"[i]} (m)") }, singleLine = true,
                        isError = !values[i].isFinite()
                    )
                }
            }
        },
        confirmButton = {
            TextButton(enabled = values.all(Float::isFinite), onClick = { custom(values) }) { Text(stringResource(R.string.use_point)) }
        },
        dismissButton = { TextButton(onClick = dismiss) { Text(stringResource(R.string.cancel)) } }
    )
}
