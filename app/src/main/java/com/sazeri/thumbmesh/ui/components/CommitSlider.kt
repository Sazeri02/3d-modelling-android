package com.sazeri.thumbmesh.ui.components

import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.ui.unit.DpSize
import androidx.compose.ui.unit.dp
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderColors
import androidx.compose.material3.SliderDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier

/** Scrub locally and commit one document edit when the gesture completes. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun CommitSlider(
    label: String,
    value: Float,
    onValueChange: (Float) -> Unit,
    modifier: Modifier = Modifier,
    valueRange: ClosedFloatingPointRange<Float> = 0f..1f,
    steps: Int = 0,
    colors: SliderColors = SliderDefaults.colors()
) {
    var pending by remember(value) { mutableStateOf<Float?>(null) }
    val interactions = remember { MutableInteractionSource() }
    Slider(
        interactionSource = interactions,
        // Material 3 measures the slider from its thumb. Outer padding alone
        // does not increase the range exposed to accessibility services.
        thumb = {
            SliderDefaults.Thumb(interactionSource = interactions, colors = colors, thumbSize = DpSize(4.dp, 48.dp))
        },
        value = pending ?: value, onValueChange = { pending = it },
        onValueChangeFinished = { pending?.let(onValueChange); pending = null },
        modifier = modifier.semantics { contentDescription = label },
        valueRange = valueRange, steps = steps, colors = colors
    )
}
