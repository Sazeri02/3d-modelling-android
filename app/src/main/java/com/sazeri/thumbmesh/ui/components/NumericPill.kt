package com.sazeri.thumbmesh.ui.components

import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.Role
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.sizeIn
import androidx.compose.ui.platform.LocalContext
import com.sazeri.thumbmesh.core.modelReadout
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.res.stringResource
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.numberFromReadout
import com.sazeri.thumbmesh.core.modelValue
import com.sazeri.thumbmesh.core.Quantity
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Check
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.ModalOpKind
import com.sazeri.thumbmesh.core.ModalOpState
import com.sazeri.thumbmesh.ui.theme.StudioColors

@Composable
fun NumericPill(
    label: String,
    valueText: String,
    quantity: Quantity,
    modifier: Modifier = Modifier,
    modalOp: ModalOpState? = null,
    onScrubStart: () -> Unit,
    onScrubDelta: (Float) -> Unit,
    onCommitExact: (Float) -> Unit,
    onUpdateModalParam: ((ModalOpState) -> Unit)? = null,
    onConfirmModal: (() -> Unit)? = null,
    onCancelModal: (() -> Unit)? = null
) {
    val currentScrub by androidx.compose.runtime.rememberUpdatedState(onScrubDelta)
    val currentStart by androidx.compose.runtime.rememberUpdatedState(onScrubStart)
    var showDialog by remember { mutableStateOf(false) }
    val locale = LocalContext.current.resources.configuration.locales[0]
    var textInput by remember { mutableStateOf("") }

    Column(
        modifier = modifier,
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(5.dp)
    ) {
        // Secondary modal controls (Extrude mode, Inset Individual/Depth, Bevel Segments/Profile, Loop Cut Count)
        if (modalOp != null && onUpdateModalParam != null) {
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(16.dp))
                    .background(StudioColors.SurfaceGlass)
                    .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(16.dp))
                    .horizontalScroll(rememberScrollState())
                    .padding(horizontal = 8.dp, vertical = 4.dp),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                when (modalOp.kind) {
                    ModalOpKind.Extrude -> {
                        listOf(stringResource(R.string.region) to 0, stringResource(R.string.individual) to 1, stringResource(R.string.normals) to 2).forEach { (lbl, code) ->
                            val sel = modalOp.intParam == code
                            MiniPill(lbl, sel) { onUpdateModalParam(modalOp.copy(intParam = code)) }
                        }
                    }
                    ModalOpKind.Inset -> {
                        MiniPill(if (modalOp.flagParam) stringResource(R.string.individual) else stringResource(R.string.region), modalOp.flagParam) {
                            onUpdateModalParam(modalOp.copy(flagParam = !modalOp.flagParam))
                        }
                        StepButton(R.string.depth, false, modalOp.secondary > -1f) {
                            onUpdateModalParam(modalOp.copy(secondary = (modalOp.secondary - 0.05f).coerceIn(-1f, 1f)))
                        }
                        Text(stringResource(R.string.depth) + " " + "%.2f".format(locale, modalOp.secondary), color = StudioColors.TextMuted, fontSize = 10.sp)
                        StepButton(R.string.depth, true, modalOp.secondary < 1f) {
                            onUpdateModalParam(modalOp.copy(secondary = (modalOp.secondary + 0.05f).coerceIn(-1f, 1f)))
                        }
                    }
                    ModalOpKind.Bevel -> {
                        Text(stringResource(R.string.segments), color = StudioColors.TextMuted, fontSize = 10.sp)
                        StepButton(R.string.segments, false, modalOp.intParam > 1) {
                            onUpdateModalParam(modalOp.copy(intParam = (modalOp.intParam - 1).coerceAtLeast(1)))
                        }
                        Text("%d".format(locale, modalOp.intParam), color = StudioColors.AccentCyan, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                        StepButton(R.string.segments, true, modalOp.intParam < 6) {
                            onUpdateModalParam(modalOp.copy(intParam = (modalOp.intParam + 1).coerceAtMost(6)))
                        }
                        val profLabel = when {
                            modalOp.secondary < 0.35f -> stringResource(R.string.concave)
                            modalOp.secondary > 0.70f -> stringResource(R.string.sharp)
                            else -> stringResource(R.string.round)
                        }
                        MiniPill(profLabel, null) {
                            val nextP = when {
                                modalOp.secondary < 0.35f -> 0.5f
                                modalOp.secondary > 0.70f -> 0.15f
                                else -> 0.85f
                            }
                            onUpdateModalParam(modalOp.copy(secondary = nextP))
                        }
                    }
                    ModalOpKind.LoopCut -> {
                        Text(stringResource(R.string.cuts), color = StudioColors.TextMuted, fontSize = 10.sp)
                        StepButton(R.string.cuts, false, modalOp.intParam > 1) {
                            onUpdateModalParam(modalOp.copy(intParam = (modalOp.intParam - 1).coerceAtLeast(1)))
                        }
                        Text("%d".format(locale, modalOp.intParam), color = StudioColors.AccentCyan, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                        StepButton(R.string.cuts, true, modalOp.intParam < 8) {
                            onUpdateModalParam(modalOp.copy(intParam = (modalOp.intParam + 1).coerceAtMost(8)))
                        }
                        MiniPill(stringResource(R.string.center), null) {
                            onUpdateModalParam(modalOp.copy(primary = 0.5f))
                        }
                    }
                    ModalOpKind.Poke -> {
                        MiniPill(stringResource(R.string.flat), modalOp.primary == 0f) {
                            onUpdateModalParam(modalOp.copy(primary = 0f))
                        }
                        MiniPill(stringResource(R.string.spike), modalOp.primary > 0.1f) {
                            onUpdateModalParam(modalOp.copy(primary = 0.35f))
                        }
                    }
                }
            }
        }

        // Main scrubbable live readout + Confirm/Cancel for modal ops
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            if (modalOp != null && onCancelModal != null) {
                val action = stringResource(R.string.cancel)
                Box(
                    modifier = Modifier
                        .size(48.dp)
                        .clip(CircleShape)
                        .background(StudioColors.SurfaceElevated)
                        .border(1.dp, StudioColors.AccentRed.copy(alpha = 0.7f), CircleShape)
                        .semantics { contentDescription = action }
                        .clickable(role = Role.Button, onClick = onCancelModal),
                    contentAlignment = Alignment.Center
                ) {
                    Icon(Icons.Rounded.Close, contentDescription = null, tint = StudioColors.AccentRed, modifier = Modifier.size(18.dp))
                }
            }

            val readout = "$label · $valueText"
            Row(
                modifier = Modifier
                    .weight(1f, fill = false)
                    .clip(RoundedCornerShape(24.dp))
                    .background(StudioColors.SurfaceGlass)
                    .border(1.5.dp, StudioColors.AccentCyan, RoundedCornerShape(24.dp))
                    .pointerInput(modalOp?.kind) {
                        if (modalOp == null) return@pointerInput
                        var total = 0f
                        detectHorizontalDragGestures(onDragStart = { total = 0f; currentStart() }) { _, dragAmount ->
                            total += dragAmount
                            currentScrub(total)
                        }
                    }
                    .clickable(role = Role.Button, onClickLabel = stringResource(R.string.exact_value, label)) {
                        // A cancelled draft must not replace the current value on the next open.
                        textInput = modalOp?.primary?.modelReadout(locale)
                            ?: valueText.numberFromReadout().toFloatOrNull()?.modelReadout(locale).orEmpty()
                        showDialog = true
                    }
                    .clearAndSetSemantics { contentDescription = readout }
                    .heightIn(min = 48.dp)
                    .padding(horizontal = 12.dp, vertical = 6.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    Text(label, color = StudioColors.TextMuted, fontSize = 11.sp, fontWeight = FontWeight.Medium)
                    Text(valueText, color = StudioColors.AccentCyan, fontSize = 14.sp,
                        fontWeight = FontWeight.Bold, textAlign = TextAlign.Center)
                }
            }

            if (modalOp != null && onConfirmModal != null) {
                val action = stringResource(R.string.confirm)
                Box(
                    modifier = Modifier
                        .size(48.dp)
                        .clip(CircleShape)
                        .background(StudioColors.AccentCyan)
                        .semantics { contentDescription = action }
                        .clickable(role = Role.Button, onClick = onConfirmModal),
                    contentAlignment = Alignment.Center
                ) {
                    Icon(Icons.Rounded.Check, contentDescription = null, tint = StudioColors.BgDeep, modifier = Modifier.size(20.dp))
                }
            }
        }
    }

    if (showDialog) {
        val number = textInput.modelValue(quantity)?.takeIf { value ->
            value.isFinite() && when (modalOp?.kind) {
                ModalOpKind.Extrude -> value != 0f
                ModalOpKind.Inset -> value in 0.02f..0.9f
                ModalOpKind.LoopCut -> value in 0.05f..0.95f
                ModalOpKind.Bevel -> value in 0.00001f..0.45f
                else -> !valueText.endsWith("×") || value >= 0.05f
            }
        }
        AlertDialog(
            onDismissRequest = { showDialog = false },
            title = { Text(stringResource(R.string.exact_value, label)) },
            text = {
                Box {
                    OutlinedTextField(
                        value = textInput,
                        onValueChange = { textInput = it },
                        singleLine = true,
                        isError = number == null,
                        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Text),
                        label = { Text(androidx.compose.ui.res.stringResource(
                            if (number == null) com.sazeri.thumbmesh.R.string.invalid_value else com.sazeri.thumbmesh.R.string.value)) },
                        supportingText = {
                            Text(when (quantity) {
                                Quantity.Length -> stringResource(R.string.units_length)
                                Quantity.Angle -> stringResource(R.string.units_angle)
                                Quantity.Ratio -> "× · %"
                                Quantity.Scalar -> ""
                            })
                        }
                    )
                }
            },
            confirmButton = {
                TextButton(enabled = number != null, onClick = {
                    number?.let { onCommitExact(it) }
                    showDialog = false
                }) { Text(stringResource(R.string.apply)) }
            },
            dismissButton = {
                TextButton(onClick = { showDialog = false }) { Text(stringResource(R.string.cancel)) }
            }
        )
    }
}

@Composable
private fun StepButton(parameter: Int, increase: Boolean, enabled: Boolean, click: () -> Unit) {
    val name = stringResource(parameter)
    val action = stringResource(if (increase) R.string.increase_param else R.string.decrease_param, name)
    Box(
        modifier = Modifier.size(48.dp)
            .clickable(role = Role.Button, enabled = enabled, onClick = click)
            .clearAndSetSemantics { contentDescription = action },
        contentAlignment = Alignment.Center
    ) {
        Text(if (increase) "+" else "−", color = if (enabled) StudioColors.AccentCyan else StudioColors.TextMuted)
    }
}

@Composable
private fun MiniPill(text: String, active: Boolean?, onClick: () -> Unit) {
    Text(
        text = text,
        textAlign = TextAlign.Center,
        color = if (active == true) StudioColors.BgDeep else StudioColors.TextPrimary,
        fontSize = 10.sp,
        fontWeight = FontWeight.Bold,
        modifier = Modifier
            .clip(RoundedCornerShape(8.dp))
            .background(if (active == true) StudioColors.AccentCyan else StudioColors.SurfaceElevated)
            .semantics { if (active != null) selected = active }
            .clickable(role = Role.Button, onClick = onClick)
            .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
            .padding(horizontal = 8.dp, vertical = 14.dp)
    )
}
