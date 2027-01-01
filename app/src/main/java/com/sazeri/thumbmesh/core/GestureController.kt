package com.sazeri.thumbmesh.core

import kotlin.math.hypot
import kotlin.math.round

/**
 * Pure Kotlin gesture classifier & snapping math for ThumbMesh's smart hybrid touch UX.
 * Decoupled from Android MotionEvent for straightforward JVM unit testing!
 */
class GestureController(
    var touchSlopPx: Float = 14f,
    var longPressMs: Long = 260L,
    var multiTapWindowMs: Long = 240L,
    var doubleTapWindowMs: Long = 320L
) {
    sealed class Output {
        data object None : Output()
        data class Orbit(val dx: Float, val dy: Float) : Output()
        data class PanZoom(val panDx: Float, val panDy: Float, val zoomFactor: Float) : Output()
        data class TransformDrag(val dx: Float, val dy: Float, val snappedTick: Boolean) : Output()
        data class PickTap(val x: Float, val y: Float, val additive: Boolean) : Output()
        data class DoubleTapEdgeLoop(val x: Float, val y: Float) : Output()
        data class ShowRadialMenu(val x: Float, val y: Float) : Output()
        data class ShowLoupe(val x: Float, val y: Float) : Output()
        data object HideLoupe : Output()
        data object CommitTransform : Output()
        data object UndoTap : Output()
        data object RedoTap : Output()
    }

    private var downTimeMs = 0L
    private var maxPointerCount = 0
    private var pointerDownX = 0f
    private var pointerDownY = 0f
    private var lastX = 0f
    private var lastY = 0f
    private var lastTwoDist = 0f
    private var lastTwoMidX = 0f
    private var lastTwoMidY = 0f
    private var moved = false
    private var longPressFired = false
    private var transforming = false
    private var lastTapTimeMs = 0L
    private var lastTapX = 0f
    private var lastTapY = 0f
    private var accumulatedSnap = 0f

    fun onDown(x: Float, y: Float, timeMs: Long, pointerCount: Int): Output {
        if (pointerCount == 1) {
            downTimeMs = timeMs
            maxPointerCount = 1
            pointerDownX = x
            pointerDownY = y
            lastX = x
            lastY = y
            moved = false
            longPressFired = false
            transforming = false
            accumulatedSnap = 0f
        } else {
            maxPointerCount = maxOf(maxPointerCount, pointerCount)
            if (longPressFired) {
                longPressFired = false
                return Output.HideLoupe
            }
        }
        return Output.None
    }

    fun onPointerDown(p0x: Float, p0y: Float, p1x: Float, p1y: Float, pointerCount: Int): Output {
        maxPointerCount = maxOf(maxPointerCount, pointerCount)
        lastTwoMidX = (p0x + p1x) * 0.5f
        lastTwoMidY = (p0y + p1y) * 0.5f
        lastTwoDist = hypot(p1x - p0x, p1y - p0y).coerceAtLeast(1f)
        return Output.HideLoupe
    }

    fun onMoveSingle(
        x: Float,
        y: Float,
        timeMs: Long,
        activeTool: ToolMode,
        selectMode: SelectMode,
        snapEnabled: Boolean,
        snapStepPx: Float = 26f
    ): Output {
        val dx = x - lastX
        val dy = y - lastY
        val totalDist = hypot(x - pointerDownX, y - pointerDownY)

        if (!moved && totalDist > touchSlopPx) {
            moved = true
            if (activeTool.isTransform) {
                transforming = true
            }
        }

        lastX = x
        lastY = y

        // Holding still past longPressMs triggers radial menu; dragging slightly after long-press in edit mode shows loupe.
        if (!moved && !longPressFired && (timeMs - downTimeMs) >= longPressMs) {
            longPressFired = true
            return if (selectMode == SelectMode.Vertex || selectMode == SelectMode.Edge) {
                Output.ShowLoupe(x, y)
            } else {
                Output.ShowRadialMenu(x, y)
            }
        }

        if (longPressFired && (selectMode == SelectMode.Vertex || selectMode == SelectMode.Edge)) {
            return Output.ShowLoupe(x, y)
        }

        if (!moved) return Output.None

        return if (transforming && activeTool.isTransform) {
            accumulatedSnap += hypot(dx, dy)
            val tick = snapEnabled && accumulatedSnap >= snapStepPx
            if (tick) accumulatedSnap = 0f
            Output.TransformDrag(dx, dy, tick)
        } else {
            Output.Orbit(dx, dy)
        }
    }

    fun onMoveTwo(p0x: Float, p0y: Float, p1x: Float, p1y: Float): Output {
        moved = true
        val midX = (p0x + p1x) * 0.5f
        val midY = (p0y + p1y) * 0.5f
        val dist = hypot(p1x - p0x, p1y - p0y).coerceAtLeast(1f)
        val panDx = midX - lastTwoMidX
        val panDy = midY - lastTwoMidY
        val zoomFactor = (dist / lastTwoDist.coerceAtLeast(1f)).coerceIn(0.6f, 1.6f)
        lastTwoMidX = midX
        lastTwoMidY = midY
        lastTwoDist = dist
        return Output.PanZoom(panDx, panDy, zoomFactor)
    }

    fun onUp(x: Float, y: Float, timeMs: Long, selectMode: SelectMode): Output {
        val elapsed = timeMs - downTimeMs
        val wasLongPress = longPressFired
        val wasTransform = transforming
        val count = maxPointerCount
        val wasMoved = moved

        longPressFired = false
        transforming = false
        moved = false
        maxPointerCount = 0

        if (count == 2 && !wasMoved && elapsed <= multiTapWindowMs) {
            return Output.UndoTap
        }
        if (count >= 3 && !wasMoved && elapsed <= multiTapWindowMs) {
            return Output.RedoTap
        }

        if (wasLongPress) {
            return if (selectMode == SelectMode.Vertex || selectMode == SelectMode.Edge) {
                Output.PickTap(x, y, additive = false)
            } else {
                Output.None
            }
        }

        if (wasTransform) {
            return Output.CommitTransform
        }

        if (!wasMoved && count == 1 && elapsed < longPressMs) {
            val isDoubleTap = (timeMs - lastTapTimeMs) <= doubleTapWindowMs &&
                hypot(x - lastTapX, y - lastTapY) < touchSlopPx * 2.5f
            lastTapTimeMs = timeMs
            lastTapX = x
            lastTapY = y
            if (isDoubleTap && selectMode == SelectMode.Edge) {
                return Output.DoubleTapEdgeLoop(x, y)
            }
            return Output.PickTap(x, y, additive = false)
        }

        return Output.None
    }

    companion object {
        fun snapScalar(value: Float, step: Float): Float {
            if (step <= 1e-5f) return value
            return round(value / step) * step
        }

        fun radialSliceForAngle(dx: Float, dy: Float, sliceCount: Int): Int {
            if (hypot(dx, dy) < 28f || sliceCount <= 0) return -1
            var angle = Math.toDegrees(kotlin.math.atan2(dy.toDouble(), dx.toDouble()))
            // Shift so index 0 is straight up (-90 deg)
            angle = (angle + 90.0 + 360.0) % 360.0
            val sector = 360.0 / sliceCount
            return (((angle + sector * 0.5) % 360.0) / sector).toInt().coerceIn(0, sliceCount - 1)
        }

        fun radialActionsForMode(mode: SelectMode): List<RadialAction> = when (mode) {
            SelectMode.Face -> listOf(
                RadialAction("extrude", "Extrude", 0xFF34D3FF),
                RadialAction("inset", "Inset", 0xFF4ADE80),
                RadialAction("bevel", "Bevel", 0xFFFBBF24),
                RadialAction("subdivide", "Sub-D", 0xFFA78BFA),
                RadialAction("delete", "Delete", 0xFFF87171),
                RadialAction("material", "Color", 0xFFFB923C)
            )
            SelectMode.Edge -> listOf(
                RadialAction("loopcut", "Loop Cut", 0xFF34D3FF),
                RadialAction("bevel", "Bevel", 0xFFFBBF24),
                RadialAction("extrude", "Extrude", 0xFF4ADE80),
                RadialAction("bridge", "Bridge", 0xFFA78BFA),
                RadialAction("delete", "Delete", 0xFFF87171),
                RadialAction("select_all", "All", 0xFF94A3B8)
            )
            SelectMode.Vertex -> listOf(
                RadialAction("move", "Move", 0xFF34D3FF),
                RadialAction("merge", "Merge", 0xFF4ADE80),
                RadialAction("scale", "Scale", 0xFFFBBF24),
                RadialAction("rotate", "Rotate", 0xFFA78BFA),
                RadialAction("delete", "Delete", 0xFFF87171),
                RadialAction("select_all", "All", 0xFF94A3B8)
            )
            SelectMode.Object -> listOf(
                RadialAction("move", "Move", 0xFF34D3FF),
                RadialAction("rotate", "Rotate", 0xFF4ADE80),
                RadialAction("scale", "Scale", 0xFFFBBF24),
                RadialAction("duplicate", "Duplicate", 0xFFA78BFA),
                RadialAction("mirror", "Mirror", 0xFFFB923C),
                RadialAction("delete", "Delete", 0xFFF87171)
            )
        }
    }
}
