package com.sazeri.thumbmesh.ui.components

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
@Composable
internal fun CommitSlider(
    value: Float,
    onValueChange: (Float) -> Unit,
    modifier: Modifier = Modifier,
    valueRange: ClosedFloatingPointRange<Float> = 0f..1f,
    steps: Int = 0,
    colors: SliderColors = SliderDefaults.colors()
) {
    var pending by remember(value) { mutableStateOf<Float?>(null) }
    Slider(
        value = pending ?: value, onValueChange = { pending = it },
        onValueChangeFinished = { pending?.let(onValueChange); pending = null },
        modifier = modifier, valueRange = valueRange, steps = steps, colors = colors
    )
}
