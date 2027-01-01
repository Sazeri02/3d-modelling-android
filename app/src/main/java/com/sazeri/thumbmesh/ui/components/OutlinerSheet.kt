package com.sazeri.thumbmesh.ui.components

import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.selected
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.modelValue
import com.sazeri.thumbmesh.core.Quantity
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.MergeType
import androidx.compose.material.icons.rounded.ContentCopy
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material.icons.rounded.Edit
import androidx.compose.material.icons.rounded.Lock
import androidx.compose.material.icons.rounded.LockOpen
import androidx.compose.material.icons.rounded.Visibility
import androidx.compose.material.icons.rounded.VisibilityOff
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.MeshDiagnosticsDto
import com.sazeri.thumbmesh.core.SceneObjectDto
import com.sazeri.thumbmesh.ui.theme.StudioColors

@Composable
fun OutlinerSheet(
    objects: List<SceneObjectDto>,
    activeObjectId: Int,
    diagnostics: MeshDiagnosticsDto,
    onSelect: (Int) -> Unit,
    onRename: (Int, String) -> Unit,
    onToggleVisible: (SceneObjectDto) -> Unit,
    onToggleLocked: (SceneObjectDto) -> Unit,
    onDuplicate: (Int) -> Unit,
    onDelete: (Int) -> Unit,
    onMergePair: (Int, Int) -> Unit,
    onSetParent: (Int, Int) -> Unit,
    onUpdateTransform: (Int, Float, Float, Float, Float, Float, Float, Float, Float, Float) -> Unit,
    onSetSmoothShading: (Boolean, Float) -> Unit,
    onSetOrigin: (Int) -> Unit,
    onFreezeTransforms: () -> Unit,
    onRepairMesh: () -> Unit,
    onDismiss: () -> Unit
) {
    var tab by remember { mutableIntStateOf(0) }
    var renameTarget by remember { mutableStateOf<SceneObjectDto?>(null) }
    var renameText by remember { mutableStateOf("") }
    var transformDialog by remember { mutableStateOf(false) }
    var mergePickerOpen by remember { mutableStateOf(false) }

    val active = objects.firstOrNull { it.id == activeObjectId }

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 6.dp)
            .clip(RoundedCornerShape(22.dp))
            .background(StudioColors.SurfaceElevated)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(22.dp))
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text("Scene (${objects.size})", color = StudioColors.TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
            if (objects.size >= 2 && tab == 0) {
                TextButton(onClick = { mergePickerOpen = !mergePickerOpen }) {
                    Icon(Icons.AutoMirrored.Rounded.MergeType, contentDescription = null, modifier = Modifier.size(16.dp), tint = StudioColors.AccentCyan)
                    Text("Join", fontSize = 11.sp, color = StudioColors.AccentCyan)
                }
            }
            TextButton(onClick = onDismiss) { Text("Close", color = StudioColors.TextMuted) }
        }

        // Tabs: Hierarchy vs Active Object Inspector
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .background(StudioColors.BgDeep)
                .padding(3.dp),
            horizontalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            listOf("Hierarchy", "Inspector").forEachIndexed { idx, lbl ->
                val sel = tab == idx
                Text(
                    text = lbl,
                    color = if (sel) StudioColors.BgDeep else StudioColors.TextMuted,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold,
                    textAlign = TextAlign.Center,
                    modifier = Modifier
                        .weight(1f)
                        .clip(RoundedCornerShape(8.dp))
                        .background(if (sel) StudioColors.AccentCyan else Color.Transparent)
                        .clickable { tab = idx }
                        .padding(vertical = 6.dp)
                )
            }
        }

        if (tab == 0) {
            if (mergePickerOpen && active != null) {
                val others = objects.filter { it.id != active.id }
                Row(
                    modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(6.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text("Join with:", color = StudioColors.AccentCyan, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                    others.forEach { o ->
                        Text(
                            text = o.name,
                            color = StudioColors.TextPrimary,
                            fontSize = 11.sp,
                            modifier = Modifier
                                .clip(RoundedCornerShape(8.dp))
                                .background(StudioColors.BgDeep)
                                .border(1.dp, StudioColors.AccentCyan.copy(alpha = 0.6f), RoundedCornerShape(8.dp))
                                .clickable {
                                    mergePickerOpen = false
                                    onMergePair(active.id, o.id)
                                }
                                .padding(horizontal = 9.dp, vertical = 5.dp)
                        )
                    }
                }
            }

            LazyColumn(
                modifier = Modifier.heightIn(max = 220.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                items(objects, key = { it.id }) { obj ->
                    val isActive = obj.id == activeObjectId
                    val hasParent = obj.parentId != 0
                    Column(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(start = if (hasParent) 16.dp else 0.dp)
                            .clip(RoundedCornerShape(12.dp))
                            .background(if (isActive) StudioColors.AccentCyan.copy(alpha = 0.16f) else StudioColors.BgDeep)
                            .border(1.dp, if (isActive) StudioColors.AccentCyan else StudioColors.BorderSubtle, RoundedCornerShape(12.dp))
                            .semantics { selected = isActive }
                            .clickable { onSelect(obj.id) }
                            .padding(start = 10.dp, end = 2.dp, top = 3.dp, bottom = 3.dp)
                    ) {
                        Column {
                            Text(
                                text = (if (hasParent) "↳ " else "") + obj.name,
                                color = StudioColors.TextPrimary,
                                fontSize = 13.sp,
                                fontWeight = FontWeight.SemiBold
                            )
                            Text("${obj.faces}f · ${obj.vertices}v · ${obj.modifierCount} mods", color = StudioColors.TextMuted, fontSize = 10.sp)
                        }
                        Row(modifier = Modifier.horizontalScroll(rememberScrollState())) {
                        IconButton(onClick = { renameTarget = obj; renameText = obj.name }, modifier = Modifier.size(48.dp)) {
                            Icon(Icons.Rounded.Edit, contentDescription = stringResource(R.string.rename_item, obj.name), tint = StudioColors.TextMuted, modifier = Modifier.size(15.dp))
                        }
                        IconButton(onClick = { onToggleVisible(obj) }, modifier = Modifier.size(48.dp)) {
                            Icon(
                                if (obj.visible) Icons.Rounded.Visibility else Icons.Rounded.VisibilityOff,
                                contentDescription = stringResource(if (obj.visible) R.string.hide_item else R.string.show_item, obj.name),
                                tint = if (obj.visible) StudioColors.TextPrimary else StudioColors.TextMuted,
                                modifier = Modifier.size(16.dp)
                            )
                        }
                        IconButton(onClick = { onToggleLocked(obj) }, modifier = Modifier.size(48.dp)) {
                            Icon(
                                if (obj.locked) Icons.Rounded.Lock else Icons.Rounded.LockOpen,
                                contentDescription = stringResource(if (obj.locked) R.string.unlock_item else R.string.lock_item, obj.name),
                                tint = if (obj.locked) StudioColors.AccentAmber else StudioColors.TextMuted,
                                modifier = Modifier.size(16.dp)
                            )
                        }
                        IconButton(onClick = { onDuplicate(obj.id) }, modifier = Modifier.size(48.dp)) {
                            Icon(Icons.Rounded.ContentCopy, contentDescription = stringResource(R.string.duplicate_item, obj.name), tint = StudioColors.TextPrimary, modifier = Modifier.size(15.dp))
                        }
                        IconButton(onClick = { onDelete(obj.id) }, modifier = Modifier.size(48.dp)) {
                            Icon(Icons.Rounded.Delete, contentDescription = stringResource(R.string.delete_item, obj.name), tint = StudioColors.AccentRed, modifier = Modifier.size(16.dp))
                        }
                        }
                    }
                }
            }
        } else if (active != null) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .heightIn(max = 240.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text("World dimensions   %.5g × %.5g × %.5g m".format(diagnostics.sizeX, diagnostics.sizeY, diagnostics.sizeZ),
                    color = StudioColors.TextPrimary, fontSize = 12.sp)
                if (transformDialog) {
                    val initial = listOf(active.posX, active.posY, active.posZ, active.rotX, active.rotY,
                        active.rotZ, active.scaleX, active.scaleY, active.scaleZ)
                    var fields by remember(active.id) { mutableStateOf(initial.map { it.toString() }) }
                    val values = fields.mapIndexed { index, text ->
                        val quantity = when (index / 3) {
                            0 -> Quantity.Length
                            1 -> Quantity.Angle
                            else -> Quantity.Ratio
                        }
                        text.modelValue(quantity) ?: Float.NaN
                    }
                    val valid = values.all { it.isFinite() } && values.drop(6).all { kotlin.math.abs(it) >= .001f }
                    AlertDialog(
                        onDismissRequest = { transformDialog = false },
                        title = { Text(stringResource(R.string.local_transform)) },
                        text = {
                            Column(Modifier.verticalScroll(rememberScrollState())) {
                                listOf("Position (m)", "Rotation (°)", "Scale").forEachIndexed { row, title ->
                                    Text(title)
                                    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                        repeat(3) { col ->
                                            val index = row*3 + col
                                            OutlinedTextField(value = fields[index], onValueChange = { change ->
                                                fields = fields.toMutableList().apply { set(index, change) }
                                            }, label = { Text("XYZ"[col].toString()) }, singleLine = true,
                                                isError = !values[index].isFinite() || (row == 2 && kotlin.math.abs(values[index]) < .001f),
                                                modifier = Modifier.weight(1f))
                                        }
                                    }
                                }
                                if (!valid) Text("Enter finite values. Scale magnitude must be at least 0.001.")
                            }
                        },
                        confirmButton = {
                            TextButton(enabled = valid && !active.locked, onClick = {
                                onUpdateTransform(active.id, values[0],values[1],values[2],values[3],values[4],
                                    values[5],values[6],values[7],values[8])
                                transformDialog = false
                            }) { Text(stringResource(R.string.apply)) }
                        },
                        dismissButton = { TextButton(onClick = { transformDialog = false }) { Text(stringResource(R.string.cancel)) } }
                    )
                }
                // Transform numeric readout + reset/freeze/origin actions
                Text(
                    text = "Pos (${"%.2f".format(active.posX)}, ${"%.2f".format(active.posY)}, ${"%.2f".format(active.posZ)}) · " +
                        "Rot (${"%.0f".format(active.rotX)}°, ${"%.0f".format(active.rotY)}°, ${"%.0f".format(active.rotZ)}°) · " +
                        "Scale (${"%.2f".format(active.scaleX)}, ${"%.2f".format(active.scaleY)}, ${"%.2f".format(active.scaleZ)})",
                    color = StudioColors.TextMuted,
                    fontSize = 10.sp
                )

                Row(modifier = Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    InspectorChip("Edit values") { transformDialog = true }
                    InspectorChip("Reset TRS") {
                        onUpdateTransform(active.id, 0f, 0f, 0f, 0f, 0f, 0f, 1f, 1f, 1f)
                    }
                    InspectorChip("Freeze TRS", onClick = onFreezeTransforms)
                    InspectorChip("Origin Center") { onSetOrigin(0) }
                    InspectorChip("Origin Bottom") { onSetOrigin(1) }
                    InspectorChip("Origin World") { onSetOrigin(2) }
                }

                // Parent selector
                Row(
                    modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(6.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text("Parent:", color = StudioColors.TextMuted, fontSize = 11.sp)
                    InspectorChip("None", active.parentId == 0) { onSetParent(active.id, 0) }
                    objects.filter { it.id != active.id }.forEach { cand ->
                        InspectorChip(cand.name, active.parentId == cand.id) { onSetParent(active.id, cand.id) }
                    }
                }

                // Smooth Shading & Auto-Smooth Angle
                Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text("Smooth Shading (${"%.0f".format(active.autoSmoothAngleDeg)}°)", color = StudioColors.TextPrimary, fontSize = 12.sp, modifier = Modifier.weight(1f))
                    Switch(
                        checked = active.smoothShading,
                        onCheckedChange = { onSetSmoothShading(it, active.autoSmoothAngleDeg) }
                    )
                }
                if (active.smoothShading) {
                    Slider(
                        value = active.autoSmoothAngleDeg.coerceIn(5f, 120f),
                        onValueChange = { onSetSmoothShading(true, it) },
                        valueRange = 5f..120f
                    )
                }

                // Mesh Diagnostics Health Card
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(10.dp))
                        .background(StudioColors.BgDeep)
                        .padding(10.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween
                ) {
                    Column(Modifier.weight(1f)) {
                        Text(
                            text = when {
                                diagnostics.watertight -> "Closed edges · intersections unchecked"
                                diagnostics.manifold -> "Open Manifold (${diagnostics.boundaryEdges} open)"
                                else -> "Non-Manifold Geometry"
                            },
                            color = when {
                                diagnostics.watertight -> StudioColors.TextPrimary
                                diagnostics.manifold -> StudioColors.AccentAmber
                                else -> StudioColors.AccentRed
                            },
                            fontSize = 11.sp,
                            fontWeight = FontWeight.Bold
                        )
                        Text(
                            text = "${diagnostics.quads} quads · ${diagnostics.ngons} n-gons · Area ${ "%.5g".format(diagnostics.surfaceArea) } m² · Estimated volume ${if (diagnostics.watertight) "%.5g m³".format(diagnostics.volume) else "unverified"}",
                            color = StudioColors.TextMuted,
                            fontSize = 10.sp
                        )
                    }
                    InspectorChip("Repair", onClick = onRepairMesh)
                }
            }
        }
    }

    if (renameTarget != null) {
        AlertDialog(
            onDismissRequest = { renameTarget = null },
            title = { Text("Rename Object") },
            text = {
                OutlinedTextField(
                    value = renameText,
                    onValueChange = { renameText = it },
                    singleLine = true,
                    label = { Text("Name") }
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    val t = renameText.trim()
                    if (t.isNotEmpty()) onRename(renameTarget!!.id, t)
                    renameTarget = null
                }) { Text(stringResource(R.string.save)) }
            },
            dismissButton = {
                TextButton(onClick = { renameTarget = null }) { Text(stringResource(R.string.cancel)) }
            }
        )
    }
}

@Composable
private fun InspectorChip(label: String, active: Boolean = false, onClick: () -> Unit) {
    Text(
        text = label,
        color = if (active) StudioColors.BgDeep else StudioColors.TextPrimary,
        fontSize = 10.sp,
        fontWeight = FontWeight.SemiBold,
        modifier = Modifier
            .clip(RoundedCornerShape(8.dp))
            .background(if (active) StudioColors.AccentCyan else StudioColors.BgDeep)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(8.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 9.dp, vertical = 5.dp)
    )
}
