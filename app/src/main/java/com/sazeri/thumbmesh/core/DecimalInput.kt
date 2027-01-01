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

fun String.modelValue(): Float? = normalizedNumber().takeIf { decimalPattern.matches(it) }
    ?.toFloatOrNull()?.takeIf { it.isFinite() }

fun String.numberFromReadout(): String =
    decimalPattern.find(normalizedNumber())?.value.orEmpty()
