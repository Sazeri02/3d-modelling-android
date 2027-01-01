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
import androidx.compose.material3.Slider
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
                    .clickable { addMenuOpen = true }
                    .padding(horizontal = 10.dp, vertical = 5.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                Icon(Icons.Rounded.Add, contentDescription = null, tint = StudioColors.AccentCyan, modifier = Modifier.size(14.dp))
                Text("Modifier", color = StudioColors.TextPrimary, fontSize = 11.sp, fontWeight = FontWeight.Medium)
            }
            DropdownMenu(expanded = addMenuOpen, onDismissRequest = { addMenuOpen = false }) {
                ModifierType.entries.forEach { type ->
                    DropdownMenuItem(
                        text = { Text(type.label) },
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
                    .clickable { onSelectModifier(mod) }
                    .padding(start = 8.dp, end = 8.dp, top = 5.dp, bottom = 5.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(5.dp)
            ) {
                Box(
                    modifier = Modifier
                        .size(8.dp)
                        .clip(CircleShape)
                        .background(if (mod.enabled) StudioColors.AccentGreen else StudioColors.TextMuted)
                        .clickable { onToggleModifier(mod.id, !mod.enabled) }
                )
                Icon(
                    Icons.Rounded.AutoAwesome,
                    contentDescription = null,
                    tint = if (mod.enabled) StudioColors.AccentCyan else StudioColors.TextMuted,
                    modifier = Modifier.size(12.dp)
                )
                Text(
                    text = mod.type.label,
                    color = if (mod.enabled) StudioColors.TextPrimary else StudioColors.TextMuted,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.SemiBold
                )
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
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
            Text(
                text = "${mod.type.label} Modifier",
                color = StudioColors.TextPrimary,
                fontSize = 15.sp,
                fontWeight = FontWeight.Bold,
                modifier = Modifier.weight(1f)
            )
            IconButton(onClick = { onReorder(-1) }, enabled = canMoveUp, modifier = Modifier.size(30.dp)) {
                Icon(Icons.Rounded.ArrowUpward, contentDescription = "Move Up", tint = if (canMoveUp) StudioColors.TextPrimary else StudioColors.TextMuted.copy(alpha = 0.3f), modifier = Modifier.size(16.dp))
            }
            IconButton(onClick = { onReorder(+1) }, enabled = canMoveDown, modifier = Modifier.size(30.dp)) {
                Icon(Icons.Rounded.ArrowDownward, contentDescription = "Move Down", tint = if (canMoveDown) StudioColors.TextPrimary else StudioColors.TextMuted.copy(alpha = 0.3f), modifier = Modifier.size(16.dp))
            }
            Switch(checked = mod.enabled, onCheckedChange = onToggle)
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
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                        listOf(
                            Triple("X", mod.flagA) { v: Boolean -> onUpdate(mod.intA, 0, 0f, 0f, 0f, v, mod.flagB, mod.flagC) },
                            Triple("Y", mod.flagB) { v: Boolean -> onUpdate(mod.intA, 0, 0f, 0f, 0f, mod.flagA, v, mod.flagC) },
                            Triple("Z", mod.flagC) { v: Boolean -> onUpdate(mod.intA, 0, 0f, 0f, 0f, mod.flagA, mod.flagB, v) }
                        ).forEach { (label, active, cb) ->
                            ToggleChip(label, active) { cb(!active) }
                        }
                        ToggleChip("Bisect", mod.intA != 0) {
                            onUpdate(if (mod.intA != 0) 0 else 1, 0, 0f, 0f, 0f, mod.flagA, mod.flagB, mod.flagC)
                        }
                    }
                }
                ModifierType.Array -> {
                    Text("Count: ${mod.intA}", color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        value = mod.intA.toFloat().coerceIn(1f, 16f),
                        onValueChange = { onUpdate(it.toInt(), 0, mod.floatA, mod.floatB, mod.floatC, false, false, false) },
                        valueRange = 1f..16f,
                        steps = 14
                    )
                    Text("Offset X: ${"%.2f".format(mod.floatA)} m · Y: ${"%.2f".format(mod.floatC)} m", color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        value = mod.floatA.coerceIn(-3f, 3f),
                        onValueChange = { onUpdate(mod.intA, 0, it, mod.floatB, mod.floatC, false, false, false) },
                        valueRange = -3f..3f
                    )
                    CommitSlider(
                        value = mod.floatC.coerceIn(-2f, 2f),
                        onValueChange = { onUpdate(mod.intA, 0, mod.floatA, mod.floatB, it, false, false, false) },
                        valueRange = -2f..2f
                    )
                    Text("Twist Y: ${"%.0f".format(mod.floatB)}°", color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        value = mod.floatB.coerceIn(-90f, 90f),
                        onValueChange = { onUpdate(mod.intA, 0, mod.floatA, it, mod.floatC, false, false, false) },
                        valueRange = -90f..90f
                    )
                }
                ModifierType.Bevel -> {
                    Text("Width: ${"%.3f".format(mod.floatA)} m", color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        value = mod.floatA.coerceIn(0.005f, 0.3f),
                        onValueChange = { onUpdate(mod.intA, 0, it, mod.floatB, mod.floatC, false, false, false) },
                        valueRange = 0.005f..0.3f
                    )
                    Text("Segments: ${mod.intA} · Profile: ${"%.2f".format(mod.floatB)}", color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        value = mod.intA.toFloat().coerceIn(1f, 6f),
                        onValueChange = { onUpdate(it.toInt(), 0, mod.floatA, mod.floatB, mod.floatC, false, false, false) },
                        valueRange = 1f..6f,
                        steps = 4
                    )
                    CommitSlider(
                        value = mod.floatB.coerceIn(0.1f, 1.0f),
                        onValueChange = { onUpdate(mod.intA, 0, mod.floatA, it, mod.floatC, false, false, false) },
                        valueRange = 0.1f..1.0f
                    )
                }
                ModifierType.Subdivision -> {
                    Text("Catmull-Clark Level: ${mod.intA}", color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        value = mod.intA.toFloat().coerceIn(1f, 3f),
                        onValueChange = { onUpdate(it.toInt(), 0, 0f, 0f, 0f, false, false, false) },
                        valueRange = 1f..3f,
                        steps = 1
                    )
                }
                ModifierType.Boolean -> {
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        listOf("Union", "Subtract", "Intersect").forEachIndexed { idx, label ->
                            ToggleChip(label, mod.intA == idx) {
                                onUpdate(idx, mod.intB, 0f, 0f, 0f, false, false, false)
                            }
                        }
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
                        Text("Add another object to pick as boolean cutter.", color = StudioColors.TextMuted, fontSize = 11.sp)
                    }
                }
                ModifierType.Solidify -> {
                    Text("Thickness: ${"%.3f".format(mod.floatA)} m · Offset: ${"%.2f".format(mod.floatB)}", color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        value = mod.floatA.coerceIn(0.01f, 0.5f),
                        onValueChange = { onUpdate(0, 0, it, mod.floatB, 0f, mod.flagA, false, false) },
                        valueRange = 0.01f..0.5f
                    )
                    CommitSlider(
                        value = mod.floatB.coerceIn(-1f, 1f),
                        onValueChange = { onUpdate(0, 0, mod.floatA, it, 0f, mod.flagA, false, false) },
                        valueRange = -1f..1f
                    )
                    ToggleChip(if (mod.flagA) "Fill Rim: On" else "Fill Rim: Off", mod.flagA) {
                        onUpdate(0, 0, mod.floatA, mod.floatB, 0f, !mod.flagA, false, false)
                    }
                }
                ModifierType.Deform -> {
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        listOf("Twist", "Bend", "Taper").forEachIndexed { idx, lbl ->
                            ToggleChip(lbl, mod.intA == idx) {
                                onUpdate(idx, mod.intB, mod.floatA, mod.floatB, 0f, false, false, false)
                            }
                        }
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        listOf("X", "Y", "Z").forEachIndexed { idx, lbl ->
                            ToggleChip("Axis $lbl", mod.intB == idx) {
                                onUpdate(mod.intA, idx, mod.floatA, mod.floatB, 0f, false, false, false)
                            }
                        }
                    }
                    if (mod.intA == 2) {
                        Text("Taper Factor: ${"%.2f".format(mod.floatB)}", color = StudioColors.TextMuted, fontSize = 11.sp)
                        CommitSlider(
                            value = mod.floatB.coerceIn(-1.2f, 1.8f),
                            onValueChange = { onUpdate(mod.intA, mod.intB, mod.floatA, it, 0f, false, false, false) },
                            valueRange = -1.2f..1.8f
                        )
                    } else {
                        Text("Angle: ${"%.0f".format(mod.floatA)}°", color = StudioColors.TextMuted, fontSize = 11.sp)
                        CommitSlider(
                            value = mod.floatA.coerceIn(-180f, 180f),
                            onValueChange = { onUpdate(mod.intA, mod.intB, it, mod.floatB, 0f, false, false, false) },
                            valueRange = -180f..180f
                        )
                    }
                }
                ModifierType.Wireframe -> {
                    Text("Strut Thickness: ${"%.3f".format(mod.floatA)} m", color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        value = mod.floatA.coerceIn(0.01f, 0.25f),
                        onValueChange = { onUpdate(0, 0, it, 0f, 0f, false, false, false) },
                        valueRange = 0.01f..0.25f
                    )
                }
                ModifierType.Displace -> {
                    Text("Strength: ${"%.2f".format(mod.floatA)} m · Scale: ${"%.1f".format(mod.floatB)}", color = StudioColors.TextMuted, fontSize = 11.sp)
                    CommitSlider(
                        value = mod.floatA.coerceIn(-0.8f, 0.8f),
                        onValueChange = { onUpdate(mod.intA, 0, it, mod.floatB, 0f, false, false, false) },
                        valueRange = -0.8f..0.8f
                    )
                    CommitSlider(
                        value = mod.floatB.coerceIn(0.4f, 8.0f),
                        onValueChange = { onUpdate(mod.intA, 0, mod.floatA, it, 0f, false, false, false) },
                        valueRange = 0.4f..8.0f
                    )
                }
            }
        }

        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
            TextButton(onClick = onDelete) {
                Icon(Icons.Rounded.Close, contentDescription = null, tint = StudioColors.AccentRed, modifier = Modifier.size(16.dp))
                Text("Remove", color = StudioColors.AccentRed, fontSize = 12.sp)
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                TextButton(onClick = onDismiss) { Text("Done", color = StudioColors.TextMuted) }
                Button(
                    onClick = onApply,
                    colors = ButtonDefaults.buttonColors(containerColor = StudioColors.AccentCyan)
                ) {
                    Icon(Icons.Rounded.Check, contentDescription = null, modifier = Modifier.size(16.dp))
                    Text("Apply", fontSize = 12.sp, fontWeight = FontWeight.Bold)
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
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 7.dp)
    ) {
        Text(
            text = label,
            fontSize = 11.sp,
            color = if (active) StudioColors.BgDeep else StudioColors.TextPrimary,
            fontWeight = FontWeight.Bold
        )
    }
}
