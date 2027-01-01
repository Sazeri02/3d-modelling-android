package com.sazeri.thumbmesh

import com.sazeri.thumbmesh.core.*
import org.junit.Assert.*
import org.junit.Test

class EditorInputTest {
    @Test fun coalescingPreservesOrderAtCommitAndCancel() {
        val fifo = ArrayDeque<() -> Unit>()
        val queue = PreviewQueue { fifo.addLast(it) }
        val results = mutableListOf<Int>()
        repeat(120) { value -> queue.submit { results.add(value) } }
        assertEquals(1, fifo.size)
        queue.closeBatch()
        fifo.addLast { results.add(-1) }
        repeat(120) { value -> queue.submit { results.add(120 + value) } }
        assertEquals(3, fifo.size)
        fifo.removeFirst().invoke()
        queue.submit { results.add(240) }
        queue.closeBatch()
        fifo.addLast { results.add(-2) }
        queue.submit { results.add(300) }
        while (fifo.isNotEmpty()) fifo.removeFirst().invoke()
        assertEquals(listOf(119, -1, 240, -2, 300), results)
    }

    @Test fun unitSuffixesRespectDimensionAndLocale() {
        for (s in listOf("0.125 m", "12,5cm", "125 mm", "١٢٥ مم", "1.25e2 MM"))
            assertEquals(.125f, requireNotNull(s.modelValue(Quantity.Length)), 1e-6f)
        assertEquals(-90f, requireNotNull("−1,5707963 rad".modelValue(Quantity.Angle)), 1e-4f)
        assertEquals(20f, requireNotNull("20°".modelValue(Quantity.Angle)), 0f)
        for (s in listOf("٧٥٪", "75 %", "0,75×", "0.75x"))
            assertEquals(.75f, requireNotNull(s.modelValue(Quantity.Ratio)), 1e-6f)
        for (s in listOf("1°", "3%", "125mm2", "1 m 2 cm", "1e77 mm", "1e-44 mm"))
            assertNull(s.modelValue(Quantity.Length))
        assertNull("2m".modelValue(Quantity.Angle))
        assertNull("2rad".modelValue(Quantity.Ratio))
    }

    @Test fun quantitiesRoundTripLocalizedDigitsAndRejectUnderflow() {
        for (tag in listOf("ar-EG", "fr-FR", "en-US")) {
            val locale = java.util.Locale.forLanguageTag(tag)
            for (v in listOf(-.00001f, 0f, .5f, 1000.125f, 123456.75f)) {
                val display = v.modelReadout(locale)
                assertEquals(display, v, requireNotNull(display.modelValue(Quantity.Length)), 0f)
            }
        }
        assertEquals(-30f, requireNotNull("−٣٠ درجة".modelValue(Quantity.Angle)), 0f)
        assertEquals(90f, requireNotNull("١٫٥٧٠٧٩٦٣ راديان".modelValue(Quantity.Angle)), .0001f)
        assertNull("٣ درجات".modelValue(Quantity.Length))
        for (v in listOf("-1e-5000", "١E-٤٠٠", "0.001e-323", "1e-46")) assertNull(v, v.modelValue())
        assertEquals(0f, requireNotNull("0.0e-5000".modelValue()), 0f)
    }

    @Test fun decimalSeparatorsAndScientificNotation() {
        for (s in listOf("-0.125", " −0,125 ", "\u061c-٠٫١٢٥", "-1,25e-1", "-.125"))
            assertEquals(-.125f, requireNotNull(s.modelValue()), 1e-6f)
        for (s in listOf("1,2.3", "NaN", "1e77", "2 m", "0xff", "1 000", ""))
            assertNull(s.modelValue())
        assertEquals("-1.25e-05", "−1,25e-05 m grid".numberFromReadout())
        assertEquals("1.5", "١٫٥×".numberFromReadout())
    }
}
