package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.AlertDialog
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
import com.sazeri.thumbmesh.ui.theme.StudioColors

@Composable
fun NumericPill(
    label: String,
    valueText: String,
    onScrubDelta: (Float) -> Unit,
    onCommitExact: (Float) -> Unit,
    modifier: Modifier = Modifier
) {
    var showDialog by remember { mutableStateOf(false) }
    var textInput by remember { mutableStateOf("0.5") }

    Row(
        modifier = modifier
            .clip(RoundedCornerShape(24.dp))
            .background(StudioColors.SurfaceGlass)
            .border(1.5.dp, StudioColors.AccentCyan, RoundedCornerShape(24.dp))
            .pointerInput(Unit) {
                detectHorizontalDragGestures { _, dragAmount ->
                    onScrubDelta(dragAmount)
                }
            }
            .clickable { showDialog = true }
            .padding(horizontal = 16.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Text(label, color = StudioColors.TextMuted, fontSize = 11.sp, fontWeight = FontWeight.Medium)
        Text(valueText, color = StudioColors.AccentCyan, fontSize = 14.sp, fontWeight = FontWeight.Bold)
        Text("⇄", color = StudioColors.TextMuted.copy(alpha = 0.7f), fontSize = 12.sp)
    }

    if (showDialog) {
        AlertDialog(
            onDismissRequest = { showDialog = false },
            title = { Text("Exact $label") },
            text = {
                Box {
                    OutlinedTextField(
                        value = textInput,
                        onValueChange = { textInput = it },
                        singleLine = true,
                        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
                        label = { Text("Value") }
                    )
                }
            },
            confirmButton = {
                TextButton(onClick = {
                    textInput.toFloatOrNull()?.let { onCommitExact(it) }
                    showDialog = false
                }) {
                    Text("Apply")
                }
            },
            dismissButton = {
                TextButton(onClick = { showDialog = false }) { Text("Cancel") }
            }
        )
    }
}
