package com.sazeri.thumbmesh

import com.sazeri.thumbmesh.core.*
import com.sazeri.thumbmesh.core.GestureController.Output
import org.junit.Assert.*
import org.junit.Test

class InteractionRegressionTest {
    @Test fun unknownOrIncompleteSurfaceReportsNeverPass() {
        for (fields in listOf(intArrayOf(), intArrayOf(1), intArrayOf(1,0,0,0),
            intArrayOf(1,0,0,-1), intArrayOf(99,0,0,1))) {
            assertEquals(SurfaceStatus.Incomplete, SurfaceReport.parse(fields).status)
        }
        assertEquals(SurfaceReport(SurfaceStatus.Contact, 3, 7), SurfaceReport.parse(intArrayOf(6,3,7,0)))
    }

    @Test fun smallBevelReadoutAndScrubbingPreserveWidth() {
        val start = ModalOpState(ModalOpKind.Bevel, 0.0003f, 0.5f, 2, false)
        assertEquals(start.primary, GestureController.modalValue(start, 0f, SnapSettings()), 0f)
        assertTrue(GestureController.modalValue(start, 1f, SnapSettings()) in 0.0003f..0.00031f)
        for (locale in listOf("en-US", "de-DE", "ar-EG")) {
            for (value in listOf(0.00001f, start.primary, -0.0001f, 0.00876f, 0.02001f, 0.12345678f, 1000f)) {
                val label = value.modelReadout(java.util.Locale.forLanguageTag(locale)) + " m"
                assertEquals(value, label.numberFromReadout().modelValue(Quantity.Length))
            }
        }
    }

    @Test fun cumulativePanNeverUndoes() {
        val g = GestureController()
        g.onDown(80f,100f,1000,1)
        g.onPointerDown(80f,100f,180f,100f,2)
        repeat(12) { val x=2f*(it+1); g.onMoveTwo(80f+x,100f,180f+x,100f) }
        g.onPointerUp(104f,100f)
        assertEquals(Output.None, g.onUp(104f,100f,1200,SelectMode.Face))
    }

    @Test fun firstMoveIncludesDisplacementAndCancellationClearsState() {
        val g = GestureController()
        g.onDown(100f,100f,1000,1)
        val move = g.onMoveSingle(140f,160f,1010,ToolMode.Move,SelectMode.Face,false) as Output.BeginTransform
        assertEquals(40f,move.totalDx,0f)
        assertEquals(60f,move.totalDy,0f)
        g.cancel()
        assertEquals(Output.None, g.onMoveSingle(150f,160f,1011,ToolMode.Move,SelectMode.Face,false))
        assertEquals(Output.None, g.onPointerDown(100f,100f,150f,160f,2))
        assertEquals(Output.None, g.onMoveTwo(100f,100f,120f,180f))
        assertEquals(Output.None, g.onPointerUp(140f,160f))
        assertEquals(Output.None, g.onUp(140f,160f,1020,SelectMode.Face))
        g.onDown(100f,100f,1100,1)
        assertTrue(g.onUp(100f,100f,1600,SelectMode.Face) is Output.ShowRadialMenu)
    }

    @Test fun snappedExtrusionIsIndependentOfEventRate() {
        val start = ModalOpState(ModalOpKind.Extrude,.40f,0f,0,false)
        for (n in listOf(1,5,20,100)) {
            var result = start.primary
            repeat(n) { result = GestureController.modalValue(start,100f*(it+1)/n,SnapSettings()) }
            assertEquals(1f,result,0f)
        }
    }
}
