package com.sazeri.thumbmesh.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.MergeType
import androidx.compose.material.icons.rounded.ContentCopy
import androidx.compose.material.icons.rounded.Delete
import androidx.compose.material.icons.rounded.Lock
import androidx.compose.material.icons.rounded.LockOpen
import androidx.compose.material.icons.rounded.Visibility
import androidx.compose.material.icons.rounded.VisibilityOff
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.sazeri.thumbmesh.core.SceneObjectDto
import com.sazeri.thumbmesh.ui.theme.StudioColors

@Composable
fun OutlinerSheet(
    objects: List<SceneObjectDto>,
    activeObjectId: Int,
    onSelect: (Int) -> Unit,
    onToggleVisible: (SceneObjectDto) -> Unit,
    onToggleLocked: (SceneObjectDto) -> Unit,
    onDuplicate: (Int) -> Unit,
    onDelete: (Int) -> Unit,
    onMergeActive: (Int) -> Unit,
    onDismiss: () -> Unit
) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 12.dp, vertical = 8.dp)
            .clip(RoundedCornerShape(22.dp))
            .background(StudioColors.SurfaceElevated)
            .border(1.dp, StudioColors.BorderSubtle, RoundedCornerShape(22.dp))
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text("Scene Outliner (${objects.size})", color = StudioColors.TextPrimary, fontSize = 15.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
            if (objects.size >= 2) {
                TextButton(onClick = { onMergeActive(activeObjectId) }) {
                    Icon(Icons.AutoMirrored.Rounded.MergeType, contentDescription = null, modifier = Modifier.size(16.dp), tint = StudioColors.AccentCyan)
                    Text("Merge", fontSize = 11.sp, color = StudioColors.AccentCyan)
                }
            }
            TextButton(onClick = onDismiss) { Text("Close", color = StudioColors.TextMuted) }
        }

        LazyColumn(
            modifier = Modifier.heightIn(max = 240.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            items(objects, key = { it.id }) { obj ->
                val isActive = obj.id == activeObjectId
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(12.dp))
                        .background(if (isActive) StudioColors.AccentCyan.copy(alpha = 0.16f) else StudioColors.BgDeep)
                        .border(1.dp, if (isActive) StudioColors.AccentCyan else StudioColors.BorderSubtle, RoundedCornerShape(12.dp))
                        .clickable { onSelect(obj.id) }
                        .padding(start = 12.dp, end = 4.dp, top = 4.dp, bottom = 4.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(obj.name, color = StudioColors.TextPrimary, fontSize = 13.sp, fontWeight = FontWeight.SemiBold)
                        Text("${obj.faces} faces · ${obj.vertices} v · ${obj.modifierCount} mods", color = StudioColors.TextMuted, fontSize = 10.sp)
                    }
                    IconButton(onClick = { onToggleVisible(obj) }, modifier = Modifier.size(34.dp)) {
                        Icon(
                            if (obj.visible) Icons.Rounded.Visibility else Icons.Rounded.VisibilityOff,
                            contentDescription = "Visible",
                            tint = if (obj.visible) StudioColors.TextPrimary else StudioColors.TextMuted,
                            modifier = Modifier.size(18.dp)
                        )
                    }
                    IconButton(onClick = { onToggleLocked(obj) }, modifier = Modifier.size(34.dp)) {
                        Icon(
                            if (obj.locked) Icons.Rounded.Lock else Icons.Rounded.LockOpen,
                            contentDescription = "Lock",
                            tint = if (obj.locked) StudioColors.AccentAmber else StudioColors.TextMuted,
                            modifier = Modifier.size(18.dp)
                        )
                    }
                    IconButton(onClick = { onDuplicate(obj.id) }, modifier = Modifier.size(34.dp)) {
                        Icon(Icons.Rounded.ContentCopy, contentDescription = "Duplicate", tint = StudioColors.TextPrimary, modifier = Modifier.size(16.dp))
                    }
                    IconButton(onClick = { onDelete(obj.id) }, modifier = Modifier.size(34.dp)) {
                        Icon(Icons.Rounded.Delete, contentDescription = "Delete", tint = StudioColors.AccentRed, modifier = Modifier.size(17.dp))
                    }
                }
            }
        }
    }
}
