package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Add
import androidx.compose.material.icons.rounded.ArrowDownward
import androidx.compose.material.icons.rounded.ArrowUpward
import androidx.compose.material.icons.rounded.AutoAwesome
import androidx.compose.material.icons.rounded.Check
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.layout.sizeIn
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import com.sazeri.thumbmesh.R
import androidx.compose.material3.Switch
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
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.ModifierDto
import com.sazeri.thumbmesh.core.ModifierType
import com.sazeri.thumbmesh.core.SceneObjectDto
import com.sazeri.thumbmesh.ui.theme.StudioColors

@androidx.annotation.StringRes
internal fun ModifierType.titleResource() = when (this) {
    ModifierType.Mirror -> R.string.mod_mirror
    ModifierType.Array -> R.string.mod_array
    ModifierType.Bevel -> R.string.bevel
    ModifierType.Boolean -> R.string.mod_boolean
    ModifierType.Subdivision -> R.string.mod_subdivision
    ModifierType.Solidify -> R.string.mod_solidify
    ModifierType.Deform -> R.string.mod_deform
    ModifierType.Wireframe -> R.string.mod_lattice
    ModifierType.Displace -> R.string.mod_displace
}

@Composable
fun ModifierPillStrip(
    modifiers: List<ModifierDto>,
    onAddModifier: (ModifierType) -> Unit,
    onSelectModifier: (ModifierDto) -> Unit,
    onToggleModifier: (Int, Boolean) -> Unit,
    modifier: Modifier = Modifier
) {
    var addMenuOpen by remember { mutableStateOf(false) }

    Row(
        modifier = modifier
            .fillMaxWidth()
            .horizontalScroll(rememberScrollState())
            .padding(horizontal = 12.dp, vertical = 2.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box {
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(20.dp))
                    .background(StudioColors.SurfaceGlass)
                    .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(20.dp))
                    .heightIn(min = 48.dp)
                    .clickable(role = Role.Button) { addMenuOpen = true }
                    .padding(horizontal = 10.dp, vertical = 5.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                Icon(Icons.Rounded.Add, contentDescription = null, tint = StudioColors.AccentCyan, modifier = Modifier.size(14.dp))
                Text(stringResource(R.string.modifier), color = StudioColors.TextPrimary, fontSize = 11.sp, fontWeight = FontWeight.Medium)
            }
            DropdownMenu(expanded = addMenuOpen, onDismissRequest = { addMenuOpen = false }) {
                ModifierType.entries.forEach { type ->
                    DropdownMenuItem(
                        text = { Text(stringResource(type.titleResource())) },
                        onClick = { addMenuOpen = false; onAddModifier(type) }
                    )
                }
            }
        }

        modifiers.forEach { mod ->
            val borderCol = if (mod.enabled) StudioColors.AccentCyan.copy(alpha = 0.65f) else StudioColors.BorderSubtle
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(20.dp))
                    .background(StudioColors.SurfaceGlass)
                    .border(1.dp, borderCol, RoundedCornerShape(20.dp))
                    .padding(end = 8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                val label = stringResource(R.string.modifier_switch, stringResource(mod.type.titleResource()))
                Box(
                    modifier = Modifier.size(48.dp)
                        .toggleable(mod.enabled, role = Role.Switch) { onToggleModifier(mod.id, it) }
                        .semantics { contentDescription = label },
                    contentAlignment = Alignment.Center
                ) {
                    Box(Modifier.size(12.dp).clip(CircleShape)
                        .background(if (mod.enabled) StudioColors.AccentGreen else StudioColors.TextMuted))
                }
                Row(
                    modifier = Modifier.sizeIn(minWidth = 48.dp, minHeight = 48.dp)
                        .clickable(role = Role.Button) { onSelectModifier(mod) },
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(5.dp)
                ) {
                    Icon(
                        Icons.Rounded.AutoAwesome,
                        contentDescription = null,
                        tint = if (mod.enabled) StudioColors.AccentCyan else StudioColors.TextMuted,
                        modifier = Modifier.size(12.dp)
                    )
                    Text(
                        text = stringResource(mod.type.titleResource()),
                        color = if (mod.enabled) StudioColors.TextPrimary else StudioColors.TextMuted,
                        fontSize = 11.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                }
            }
        }
    }
}

@Composable
fun ModifierInspectorCard(
    mod: ModifierDto,
    canMoveUp: Boolean,
    canMoveDown: Boolean,
    sceneObjects: List<SceneObjectDto>,
    activeObjectId: Int,
    onUpdate: (intA: Int, intB: Int, floatA: Float, floatB: Float, floatC: Float, flagA: Boolean, flagB: Boolean, flagC: Boolean) -> Unit,
    onToggle: (Boolean) -> Unit,
    onReorder: (Int) -> Unit,
    onApply: () -> Unit,
    onDelete: () -> Unit,
    onDismiss: () -> Unit
) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 14.dp, vertical = 6.dp)
            .clip(RoundedCornerShape(20.dp))
            .background(StudioColors.SurfaceElevated)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(20.dp))
            .verticalScroll(rememberScrollState())
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
            Text(
                text = stringResource(R.string.modifier_title, stringResource(mod.type.titleResource())),
                color = StudioColors.TextPrimary,
                fontSize = 15.sp,
                fontWeight = FontWeight.Bold,
                modifier = Modifier.weight(1f)
            )
            IconButton(onClick = { onReorder(-1) }, enabled = canMoveUp, modifier = Modifier.size(48.dp)) {
                Icon(Icons.Rounded.ArrowUpward, contentDescription = stringResource(R.string.modifier_up), tint = if (canMoveUp) StudioColors.TextPrimary else StudioColors.TextMuted.copy(alpha = 0.3f), modifier = Modifier.size(16.dp))
            }
            IconButton(onClick = { onReorder(+1) }, enabled = canMoveDown, modifier = Modifier.size(48.dp)) {
                Icon(Icons.Rounded.ArrowDownward, contentDescription = stringResource(R.string.modifier_down), tint = if (canMoveDown) StudioColors.TextPrimary else StudioColors.TextMuted.copy(alpha = 0.3f), modifier = Modifier.size(16.dp))
            }
            val label = stringResource(R.string.modifier_switch, stringResource(mod.type.titleResource()))
            Switch(checked = mod.enabled, onCheckedChange = onToggle,
                modifier = Modifier.semantics { contentDescription = label })
        }

        Column(
            modifier = Modifier
                .fillMaxWidth()
                .heightIn(max = 220.dp)
                .verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            when (mod.type) {
                ModifierType.Mirror -> {
                    Row(modifier = Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                        listOf(
                            Triple("X", mod.flagA) { v: Boolean -> onUpdate(mod.intA, 0, 0f, 0f, 0f, v, mod.flagB, mod.flagC) },
                            Triple("Y", mod.flagB) { v: Boolean -> onUpdate(mod.intA, 0, 0f, 0f, 0f, mod.flagA, v, mod.flagC) },
                            Triple("Z", mod.flagC) { v: Boolean -> onUpdate(mod.intA, 0, 0f, 0f, 0f, mod.flagA, mod.flagB, v) }
                        ).forEach { (label, active, cb) ->
                            ToggleChip(label, active) { cb(!active) }
                        }
                        ToggleChip(stringResource(R.string.bisect), mod.intA != 0) {
                            onUpdate(if (mod.intA != 0) 0 else 1, 0, 0f, 0f, 0f, mod.flagA, mod.flagB, mod.flagC)
                        }
                    }
                }
                ModifierType.Array -> {
                    Text(stringResource(R.string.mod_count, mod.intA), color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        label = stringResource(R.string.array_count),
                        value = mod.intA.toFloat().coerceIn(1f, 16f),
                        onValueChange = { onUpdate(it.toInt(), 0, mod.floatA, mod.floatB, mod.floatC, false, false, false) },
                        valueRange = 1f..16f,
                        steps = 14
                    )
                    Text(stringResource(R.string.mod_offset, mod.floatA, mod.floatC), color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        label = stringResource(R.string.offset_x),
                        value = mod.floatA.coerceIn(-3f, 3f),
                        onValueChange = { onUpdate(mod.intA, 0, it, mod.floatB, mod.floatC, false, false, false) },
                        valueRange = -3f..3f
                    )
                    CommitSlider(
                        label = stringResource(R.string.offset_y),
                        value = mod.floatC.coerceIn(-2f, 2f),
                        onValueChange = { onUpdate(mod.intA, 0, mod.floatA, mod.floatB, it, false, false, false) },
                        valueRange = -2f..2f
                    )
                    Text(stringResource(R.string.twist_y, mod.floatB), color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        label = stringResource(R.string.array_twist),
                        value = mod.floatB.coerceIn(-90f, 90f),
                        onValueChange = { onUpdate(mod.intA, 0, mod.floatA, it, mod.floatC, false, false, false) },
                        valueRange = -90f..90f
                    )
                }
                ModifierType.Bevel -> {
                    Text(stringResource(R.string.mod_width, mod.floatA), color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        label = stringResource(R.string.bevel_width),
                        value = mod.floatA.coerceIn(0.00001f, 0.4f),
                        onValueChange = { onUpdate(mod.intA, 0, it, mod.floatB, mod.floatC, false, false, false) },
                        valueRange = 0.00001f..0.4f
                    )
                    Text(stringResource(R.string.mod_segments, mod.intA, mod.floatB), color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        label = stringResource(R.string.segments),
                        value = mod.intA.toFloat().coerceIn(1f, 6f),
                        onValueChange = { onUpdate(it.toInt(), 0, mod.floatA, mod.floatB, mod.floatC, false, false, false) },
                        valueRange = 1f..6f,
                        steps = 4
                    )
                    CommitSlider(
                        label = stringResource(R.string.bevel_profile),
                        value = mod.floatB.coerceIn(0.1f, 1.0f),
                        onValueChange = { onUpdate(mod.intA, 0, mod.floatA, it, mod.floatC, false, false, false) },
                        valueRange = 0.1f..1.0f
                    )
                }
                ModifierType.Subdivision -> {
                    Text(stringResource(R.string.mod_level, mod.intA), color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        label = stringResource(R.string.subdivision_level),
                        value = mod.intA.toFloat().coerceIn(1f, 3f),
                        onValueChange = { onUpdate(it.toInt(), 0, 0f, 0f, 0f, false, false, false) },
                        valueRange = 1f..3f,
                        steps = 1
                    )
                }
                ModifierType.Boolean -> {
                    Row(modifier = Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        listOf(stringResource(R.string.union_op), stringResource(R.string.subtract_op), stringResource(R.string.intersect_op)).forEachIndexed { idx, label ->
                            ToggleChip(label, mod.intA == idx) {
                                onUpdate(idx, mod.intB, 0f, 0f, 0f, false, false, false)
                            }
                        }
                    }
                    if (mod.circularDependency) {
                        Text(stringResource(R.string.cycle_hint), color = StudioColors.AccentRed, fontSize = 12.sp)
                    }
                    val targets = sceneObjects.filter { it.id != activeObjectId }
                    if (targets.isNotEmpty()) {
                        Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.horizontalScroll(rememberScrollState())) {
                            targets.forEach { t ->
                                ToggleChip(t.name, t.id == mod.intB) {
                                    onUpdate(mod.intA, t.id, 0f, 0f, 0f, false, false, false)
                                }
                            }
                        }
                    } else {
                        Text(stringResource(R.string.add_cutter), color = StudioColors.TextMuted, fontSize = 11.sp)
                    }
                }
                ModifierType.Solidify -> {
                    Text(stringResource(R.string.mod_thickness, mod.floatA, mod.floatB), color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        label = stringResource(R.string.solid_thickness),
                        value = mod.floatA.coerceIn(0.01f, 0.5f),
                        onValueChange = { onUpdate(0, 0, it, mod.floatB, 0f, mod.flagA, false, false) },
                        valueRange = 0.01f..0.5f
                    )
                    CommitSlider(
                        label = stringResource(R.string.solid_offset),
                        value = mod.floatB.coerceIn(-1f, 1f),
                        onValueChange = { onUpdate(0, 0, mod.floatA, it, 0f, mod.flagA, false, false) },
                        valueRange = -1f..1f
                    )
                    ToggleChip(if (mod.flagA) stringResource(R.string.fill_rim_on) else stringResource(R.string.fill_rim_off), mod.flagA) {
                        onUpdate(0, 0, mod.floatA, mod.floatB, 0f, !mod.flagA, false, false)
                    }
                }
                ModifierType.Deform -> {
                    Row(modifier = Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        listOf(stringResource(R.string.twist), stringResource(R.string.bend), stringResource(R.string.taper)).forEachIndexed { idx, lbl ->
                            ToggleChip(lbl, mod.intA == idx) {
                                onUpdate(idx, mod.intB, mod.floatA, mod.floatB, 0f, false, false, false)
                            }
                        }
                    }
                    Row(modifier = Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        listOf("X", "Y", "Z").forEachIndexed { idx, lbl ->
                            ToggleChip(stringResource(R.string.mod_axis, lbl), mod.intB == idx) {
                                onUpdate(mod.intA, idx, mod.floatA, mod.floatB, 0f, false, false, false)
                            }
                        }
                    }
                    if (mod.intA == 2) {
                        Text(stringResource(R.string.taper_factor, mod.floatB), color = StudioColors.TextMuted, fontSize = 11.sp)
                        CommitSlider(
                            label = stringResource(R.string.taper_amount),
                            value = mod.floatB.coerceIn(-1.2f, 1.8f),
                            onValueChange = { onUpdate(mod.intA, mod.intB, mod.floatA, it, 0f, false, false, false) },
                            valueRange = -1.2f..1.8f
                        )
                    } else {
                        Text(stringResource(R.string.angle_degrees, mod.floatA), color = StudioColors.TextMuted, fontSize = 11.sp)
                        CommitSlider(
                            label = stringResource(R.string.deform_angle),
                            value = mod.floatA.coerceIn(-180f, 180f),
                            onValueChange = { onUpdate(mod.intA, mod.intB, it, mod.floatB, 0f, false, false, false) },
                            valueRange = -180f..180f
                        )
                    }
                }
                ModifierType.Wireframe -> {
                    Text(stringResource(R.string.strut_thickness, mod.floatA), color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        label = stringResource(R.string.wire_thickness),
                        value = mod.floatA.coerceIn(0.01f, 0.25f),
                        onValueChange = { onUpdate(0, 0, it, 0f, 0f, false, false, false) },
                        valueRange = 0.01f..0.25f
                    )
                }
                ModifierType.Displace -> {
                    Text(stringResource(R.string.mod_strength, mod.floatA, mod.floatB), color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        label = stringResource(R.string.displace_strength),
                        value = mod.floatA.coerceIn(-0.8f, 0.8f),
                        onValueChange = { onUpdate(mod.intA, 0, it, mod.floatB, 0f, false, false, false) },
                        valueRange = -0.8f..0.8f
                    )
                    CommitSlider(
                        label = stringResource(R.string.displace_scale),
                        value = mod.floatB.coerceIn(0.4f, 8.0f),
                        onValueChange = { onUpdate(mod.intA, 0, mod.floatA, it, 0f, false, false, false) },
                        valueRange = 0.4f..8.0f
                    )
                }
            }
        }

        Row(modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
            TextButton(onClick = onDelete) {
                Icon(Icons.Rounded.Close, contentDescription = null, tint = StudioColors.AccentRed, modifier = Modifier.size(16.dp))
                Text(stringResource(R.string.remove), color = StudioColors.AccentRed, fontSize = 12.sp)
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                TextButton(onClick = onDismiss) { Text(stringResource(R.string.done), color = StudioColors.TextMuted) }
                Button(
                    onClick = onApply,
                    colors = ButtonDefaults.buttonColors(containerColor = StudioColors.AccentCyan)
                ) {
                    Icon(Icons.Rounded.Check, contentDescription = null, modifier = Modifier.size(16.dp))
                    Text(stringResource(R.string.apply), fontSize = 12.sp, fontWeight = FontWeight.Bold)
                }
            }
        }
    }
}

@Composable
private fun ToggleChip(label: String, active: Boolean, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .clip(RoundedCornerShape(10.dp))
            .background(if (active) StudioColors.AccentCyan else StudioColors.BgDeep)
            .sizeIn(minWidth = 48.dp, minHeight = 48.dp)
            .semantics { selected = active }
            .clickable(role = Role.Button, onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 7.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = label,
            fontSize = 11.sp,
            color = if (active) StudioColors.BgDeep else StudioColors.TextPrimary,
            fontWeight = FontWeight.Bold
        )
    }
}
