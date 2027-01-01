package com.sazeri.thumbmesh.ui.components

import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.Role
import androidx.compose.foundation.layout.sizeIn
import com.sazeri.thumbmesh.core.modelReadout
import androidx.compose.ui.platform.LocalContext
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
internal fun OutlinerSheet(
    objects: List<SceneObjectDto>,
    activeObjectId: Int,
    diagnostics: MeshDiagnosticsDto,
    revision: Long,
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
    onTransform: (StackTransform) -> Unit,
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
            .verticalScroll(rememberScrollState())
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text(stringResource(R.string.scene_total, objects.size), color = StudioColors.TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
            if (objects.size >= 2 && tab == 0) {
                TextButton(onClick = { mergePickerOpen = !mergePickerOpen }) {
                    Icon(Icons.AutoMirrored.Rounded.MergeType, contentDescription = null, modifier = Modifier.size(16.dp), tint = StudioColors.AccentCyan)
                    Text(stringResource(R.string.join), fontSize = 11.sp, color = StudioColors.AccentCyan)
                }
            }
            TextButton(onClick = onDismiss) { Text(stringResource(R.string.close), color = StudioColors.TextMuted) }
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
            listOf(stringResource(R.string.hierarchy_tab), stringResource(R.string.inspect_tab)).forEachIndexed { idx, lbl ->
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
                        .heightIn(min = 48.dp)
                        .semantics { selected = sel }
                        .clickable(role = androidx.compose.ui.semantics.Role.Tab) { tab = idx }
                        .padding(vertical = 14.dp)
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
                    Text(stringResource(R.string.join_with), color = StudioColors.AccentCyan, fontSize = 11.sp, fontWeight = FontWeight.Bold)
                    others.forEach { o ->
                        Text(
                            text = o.name,
                            color = StudioColors.TextPrimary,
                            fontSize = 11.sp,
                            modifier = Modifier
                                .clip(RoundedCornerShape(8.dp))
                                .background(StudioColors.BgDeep)
                                .border(1.dp, StudioColors.AccentCyan.copy(alpha = 0.6f), RoundedCornerShape(8.dp))
                                .clickable(role = Role.Button) {
                                    mergePickerOpen = false
                                    onMergePair(active.id, o.id)
                                }
                                .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                                .padding(horizontal = 10.dp, vertical = 14.dp)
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
                            .clickable(role = Role.Button) { onSelect(obj.id) }
                            .padding(start = 10.dp, end = 2.dp, top = 3.dp, bottom = 3.dp)
                    ) {
                        Column(Modifier.heightIn(min = 48.dp), verticalArrangement = Arrangement.Center) {
                            Text(
                                text = (if (hasParent) "↳ " else "") + obj.name,
                                color = StudioColors.TextPrimary,
                                fontSize = 13.sp,
                                fontWeight = FontWeight.SemiBold
                            )
                            Text(stringResource(R.string.object_stats, obj.faces, obj.vertices, obj.modifierCount), color = StudioColors.TextMuted, fontSize = 10.sp)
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
                Text(stringResource(R.string.surface_dimensions, diagnostics.sizeX, diagnostics.sizeY, diagnostics.sizeZ),
                    color = StudioColors.TextPrimary, fontSize = 12.sp)
                SurfaceInspection(active.id, revision, diagnostics, onRepairMesh)
                if (transformDialog) {
                    val initial = listOf(active.posX, active.posY, active.posZ, active.rotX, active.rotY,
                        active.rotZ, active.scaleX, active.scaleY, active.scaleZ)
                    val locale = LocalContext.current.resources.configuration.locales[0]
                    var fields by remember(active.id) { mutableStateOf(initial.map { it.modelReadout(locale) }) }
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
                                listOf(stringResource(R.string.position_m), stringResource(R.string.rotation_deg), stringResource(R.string.scale)).forEachIndexed { row, title ->
                                    Text(title)
                                    Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                        repeat(3) { col ->
                                            val index = row*3 + col
                                            val fieldName = stringResource(R.string.transform_field, title, "XYZ"[col].toString())
                                            OutlinedTextField(value = fields[index], onValueChange = { change ->
                                                fields = fields.toMutableList().apply { set(index, change) }
                                            }, label = { Text("XYZ"[col].toString()) }, singleLine = true,
                                                isError = !values[index].isFinite() || (row == 2 && kotlin.math.abs(values[index]) < .001f),
                                                modifier = Modifier.weight(1f).semantics { contentDescription = fieldName })
                                        }
                                    }
                                }
                                if (!valid) Text(stringResource(R.string.invalid_scale))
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
                    text = stringResource(R.string.transform_readout, active.posX, active.posY, active.posZ,
                        active.rotX, active.rotY, active.rotZ, active.scaleX, active.scaleY, active.scaleZ),
                    color = StudioColors.TextMuted,
                    fontSize = 10.sp
                )

                Row(modifier = Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    InspectorChip(stringResource(R.string.edit_values)) { transformDialog = true }
                    InspectorChip(stringResource(R.string.reset_trs)) {
                        onUpdateTransform(active.id, 0f, 0f, 0f, 0f, 0f, 0f, 1f, 1f, 1f)
                    }
                    InspectorChip(stringResource(R.string.freeze_trs)) { onTransform(StackTransform.Freeze) }
                    InspectorChip(stringResource(R.string.origin_center)) { onTransform(StackTransform.Center) }
                    InspectorChip(stringResource(R.string.origin_bottom)) { onTransform(StackTransform.Bottom) }
                    InspectorChip(stringResource(R.string.origin_world)) { onTransform(StackTransform.World) }
                }

                // Parent selector
                Row(
                    modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(6.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(stringResource(R.string.parent_label), color = StudioColors.TextMuted, fontSize = 11.sp)
                    InspectorChip(stringResource(R.string.no_parent), active.parentId == 0) { onSetParent(active.id, 0) }
                    objects.filter { it.id != active.id }.forEach { cand ->
                        InspectorChip(cand.name, active.parentId == cand.id) { onSetParent(active.id, cand.id) }
                    }
                }

                // Smooth Shading & Auto-Smooth Angle
                Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    val smoothLabel = stringResource(R.string.smooth_shading, active.autoSmoothAngleDeg)
                    Text(smoothLabel, color = StudioColors.TextPrimary, fontSize = 12.sp, modifier = Modifier.weight(1f))
                    Switch(
                        modifier = Modifier.semantics { contentDescription = smoothLabel },
                        checked = active.smoothShading,
                        onCheckedChange = { onSetSmoothShading(it, active.autoSmoothAngleDeg) }
                    )
                }
                if (active.smoothShading) {
                    CommitSlider(
                        label = stringResource(R.string.smooth_angle),
                        value = active.autoSmoothAngleDeg.coerceIn(5f, 120f),
                        onValueChange = { onSetSmoothShading(true, it) },
                        valueRange = 5f..120f
                    )
                }
            }
        }
    }

    if (renameTarget != null) {
        AlertDialog(
            onDismissRequest = { renameTarget = null },
            title = { Text(stringResource(R.string.rename_object)) },
            text = {
                OutlinedTextField(
                    value = renameText,
                    onValueChange = { renameText = it },
                    singleLine = true,
                    label = { Text(stringResource(R.string.name_label)) }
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
private fun InspectorChip(label: String, active: Boolean? = null, onClick: () -> Unit) {
    Text(
        text = label,
        color = if (active == true) StudioColors.BgDeep else StudioColors.TextPrimary,
        fontSize = 10.sp,
        fontWeight = FontWeight.SemiBold,
        modifier = Modifier
            .clip(RoundedCornerShape(8.dp))
            .background(if (active == true) StudioColors.AccentCyan else StudioColors.BgDeep)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(8.dp))
            .semantics { if (active != null) selected = active }
            .clickable(role = Role.Button, onClick = onClick)
            .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
            .padding(horizontal = 10.dp, vertical = 14.dp)
    )
}
