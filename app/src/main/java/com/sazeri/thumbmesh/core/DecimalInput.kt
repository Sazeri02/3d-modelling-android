package com.sazeri.thumbmesh.core

/** Modeling input uses decimal separators, never digit grouping. */
fun String.normalizedNumber(): String = buildString {
    for (ch in this@normalizedNumber.trim()) {
        when (ch) {
            ',', '\u066b' -> append('.')
            '\u2212' -> append('-')
            '\u061c', '\u200e', '\u200f' -> Unit // direction marks in localized readouts
            else -> append(ch.digitToIntOrNull()?.digitToChar() ?: ch)
        }
    }
}

private val decimalPattern = Regex("""[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[Ee][+-]?[0-9]+)?""")

enum class Quantity { Scalar, Length, Angle, Ratio }

/** Unsuffixed input keeps the editor's native units, metres, degrees and ratios. */
fun String.modelValue(quantity: Quantity = Quantity.Scalar): Float? {
    val text = normalizedNumber()
    val number = decimalPattern.matchAt(text, 0) ?: return null
    val factor = when (text.substring(number.value.length).trim().lowercase()) {
        "" -> 1.0
        "m", "م" -> if (quantity == Quantity.Length) 1.0 else return null
        "cm", "سم" -> if (quantity == Quantity.Length) 0.01 else return null
        "mm", "مم" -> if (quantity == Quantity.Length) 0.001 else return null
        "°", "deg", "درجة", "درجات" -> if (quantity == Quantity.Angle) 1.0 else return null
        "rad", "راديان" -> if (quantity == Quantity.Angle) 180.0 / Math.PI else return null
        "%", "٪" -> if (quantity == Quantity.Ratio) 0.01 else return null
        "×", "x" -> if (quantity == Quantity.Ratio) 1.0 else return null
        else -> return null
    }
    val value = number.value.toDoubleOrNull() ?: return null
    // Double parsing can already have rounded a tiny, nonzero mantissa to zero.
    if (value == 0.0 && number.value.takeWhile { it != 'e' && it != 'E' }.any { it in '1'..'9' }) return null
    return (value * factor).toFloat().takeIf { it.isFinite() && (it != 0f || value == 0.0) }
}

fun String.numberFromReadout(): String =
    decimalPattern.find(normalizedNumber())?.value.orEmpty()

/** Display the same native-unit value that reopening the numeric editor will read. */
fun Float.modelReadout(locale: java.util.Locale = java.util.Locale.getDefault()): String {
    if (!isFinite()) return ""
    val decimal = java.math.BigDecimal(toString()).stripTrailingZeros()
    return java.text.NumberFormat.getNumberInstance(locale).apply {
        isGroupingUsed = false
        maximumFractionDigits = decimal.scale().coerceAtLeast(0)
    }.format(decimal)
}
