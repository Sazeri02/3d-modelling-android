package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.BakeBlock
import com.sazeri.thumbmesh.core.BakePlan

@Composable
internal fun BakeDialog(plan: BakePlan, dismiss: () -> Unit, apply: () -> Unit) {
    AlertDialog(
        onDismissRequest = dismiss,
        title = { Text(stringResource(R.string.bake_title)) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Text(stringResource(if (plan.allowed) R.string.bake_explain else R.string.bake_blocked))
                plan.steps.forEachIndexed { i, step ->
                    val name = stringResource(step.modifier.type.titleResource())
                    val line = when (step.blocked) {
                        BakeBlock.Disabled -> stringResource(R.string.bake_disabled, name)
                        BakeBlock.MissingOperand -> stringResource(R.string.bake_missing, name)
                        BakeBlock.Cycle -> stringResource(R.string.bake_cycle, name)
                        BakeBlock.Failed -> stringResource(R.string.bake_failed, name)
                        null -> name
                    }
                    Text(stringResource(R.string.bake_step, i + 1, line),
                        color = if (step.blocked == null) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.error)
                }
            }
        },
        confirmButton = {
            TextButton(enabled = plan.allowed, onClick = apply) { Text(stringResource(R.string.apply)) }
        },
        dismissButton = { TextButton(onClick = dismiss) { Text(stringResource(R.string.cancel)) } }
    )
}
