package com.sazeri.thumbmesh

import com.sazeri.thumbmesh.core.GestureController
import com.sazeri.thumbmesh.core.SelectMode
import com.sazeri.thumbmesh.core.ToolMode
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class GestureControllerTest {

    @Test
    fun singleDragInSelectModeOrbits() {
        val gc = GestureController(touchSlopPx = 10f)
        gc.onDown(100f, 100f, 0L, 1)
        val out = gc.onMoveSingle(130f, 115f, 30L, ToolMode.Select, SelectMode.Face, snapEnabled = false)
        assertTrue(out is GestureController.Output.Orbit)
        out as GestureController.Output.Orbit
        assertEquals(30f, out.dx, 0.01f)
        assertEquals(15f, out.dy, 0.01f)
    }

    @Test
    fun singleDragInMoveToolTransformsAndCommits() {
        val gc = GestureController(touchSlopPx = 10f)
        gc.onDown(100f, 100f, 0L, 1)
        val move = gc.onMoveSingle(140f, 100f, 30L, ToolMode.Move, SelectMode.Face, snapEnabled = true, snapStepPx = 20f)
        assertTrue(move is GestureController.Output.TransformDrag)
        assertTrue((move as GestureController.Output.TransformDrag).snappedTick)
        val up = gc.onUp(140f, 100f, 60L, SelectMode.Face)
        assertEquals(GestureController.Output.CommitTransform, up)
    }

    @Test
    fun twoFingerTapTriggersUndoThreeFingerTriggersRedo() {
        val gc = GestureController()
        gc.onDown(100f, 100f, 0L, 1)
        gc.onPointerDown(100f, 100f, 200f, 100f, 2)
        assertEquals(GestureController.Output.UndoTap, gc.onUp(100f, 100f, 90L, SelectMode.Face))

        gc.onDown(100f, 100f, 1000L, 1)
        gc.onPointerDown(100f, 100f, 200f, 100f, 3)
        assertEquals(GestureController.Output.RedoTap, gc.onUp(100f, 100f, 1080L, SelectMode.Face))
    }

    @Test
    fun longPressShowsRadialInFaceModeAndLoupeInVertexMode() {
        val gc = GestureController(longPressMs = 200L)
        gc.onDown(200f, 300f, 0L, 1)
        val faceHold = gc.onMoveSingle(202f, 301f, 250L, ToolMode.Select, SelectMode.Face, snapEnabled = false)
        assertTrue(faceHold is GestureController.Output.ShowRadialMenu)
        gc.onUp(202f, 301f, 260L, SelectMode.Face)

        gc.onDown(200f, 300f, 500L, 1)
        val vertHold = gc.onMoveSingle(202f, 301f, 750L, ToolMode.Select, SelectMode.Vertex, snapEnabled = false)
        assertTrue(vertHold is GestureController.Output.ShowLoupe)
    }

    @Test
    fun doubleTapEdgeTriggersLoopSelect() {
        val gc = GestureController(touchSlopPx = 12f, doubleTapWindowMs = 300L)
        gc.onDown(150f, 150f, 0L, 1)
        val first = gc.onUp(150f, 150f, 50L, SelectMode.Edge)
        assertTrue(first is GestureController.Output.PickTap)

        gc.onDown(152f, 148f, 180L, 1)
        val second = gc.onUp(152f, 148f, 210L, SelectMode.Edge)
        assertTrue(second is GestureController.Output.DoubleTapEdgeLoop)
    }

    @Test
    fun radialSliceAndSnapMath() {
        assertEquals(0, GestureController.radialSliceForAngle(0f, -80f, 6))
        assertEquals(3, GestureController.radialSliceForAngle(0f, 80f, 6))
        assertEquals(-1, GestureController.radialSliceForAngle(5f, 5f, 6))
        assertEquals(1.25f, GestureController.snapScalar(1.18f, 0.25f), 0.001f)
        assertEquals(45f, GestureController.snapScalar(42f, 15f), 0.001f)
    }
}
