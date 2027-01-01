package com.sazeri.thumbmesh.core

import kotlin.math.hypot
import kotlin.math.round

/**
 * Pure Kotlin gesture classifier & snapping math for ThumbMesh's smart hybrid touch UX.
 * Handles 1-finger orbit/transform/box-select/modal-drag, 2-finger pan/zoom without
 * pointer-up jumps, 2/3-finger undo/redo taps, double-tap edge loop select, long-press
 * radial menu, and precision magnifier loupe.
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
        data class BeginTransform(val x: Float, val y: Float, val totalDx: Float, val totalDy: Float) : Output()
        data class TransformDrag(
            val dx: Float,
            val dy: Float,
            val totalDx: Float,
            val totalDy: Float,
            val snappedTick: Boolean
        ) : Output()
        data class ModalDrag(val dx: Float, val dy: Float, val totalDx: Float, val totalDy: Float) : Output()
        data class BoxSelectUpdate(val x0: Float, val y0: Float, val x1: Float, val y1: Float) : Output()
        data class BoxSelectCommit(val x0: Float, val y0: Float, val x1: Float, val y1: Float) : Output()
        data class PickTap(val x: Float, val y: Float, val additive: Boolean) : Output()
        data class DoubleTapEdgeLoop(val x: Float, val y: Float) : Output()
        data class ShowRadialMenu(val x: Float, val y: Float) : Output()
        data class ShowLoupe(val x: Float, val y: Float) : Output()
        data object HideLoupe : Output()
        data object CancelTransform : Output()
        data object CommitTransform : Output()
        data object UndoTap : Output()
        data object RedoTap : Output()
    }

    private var downTimeMs = 0L
    // Zero also marks a stream cancelled while the pen or a finger is still
    // down. Only a new primary down can start another gesture.
    private var maxPointerCount = 0
    private var pointerDownX = 0f
    private var pointerDownY = 0f
    private var lastX = 0f
    private var lastY = 0f
    private var lastTwoDist = 0f
    private var lastTwoMidX = 0f
    private var lastTwoMidY = 0f
    private var initialMidX = 0f
    private var initialMidY = 0f
    private var initialDistance = 0f
    private var moved = false
    val awaitingHold get() = !moved && !multiTouchSession && !longPressFired && maxPointerCount == 1
    private var longPressFired = false
    private var transforming = false
    private var boxSelecting = false
    private var modalDragging = false
    private var multiTouchSession = false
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
            boxSelecting = false
            modalDragging = false
            multiTouchSession = false
            accumulatedSnap = 0f
        } else if (maxPointerCount > 0) {
            maxPointerCount = maxOf(maxPointerCount, pointerCount)
            multiTouchSession = true
            if (longPressFired) {
                longPressFired = false
                return Output.HideLoupe
            }
        }
        return Output.None
    }

    fun onPointerDown(p0x: Float, p0y: Float, p1x: Float, p1y: Float, pointerCount: Int): Output {
        if (maxPointerCount == 0) return Output.None
        maxPointerCount = maxOf(maxPointerCount, pointerCount)
        multiTouchSession = true
        boxSelecting = false
        lastTwoMidX = (p0x + p1x) * 0.5f
        lastTwoMidY = (p0y + p1y) * 0.5f
        lastTwoDist = hypot(p1x - p0x, p1y - p0y).coerceAtLeast(1f)
        initialMidX = lastTwoMidX
        initialMidY = lastTwoMidY
        initialDistance = lastTwoDist
        longPressFired = false
        if (transforming) {
            transforming = false
            return Output.CancelTransform
        }
        return Output.HideLoupe
    }

    /**
     * Prevents sudden camera/transform jump when lifting one finger out of a 2-finger pinch/pan!
     */
    fun onPointerUp(remainingX: Float, remainingY: Float): Output {
        if (maxPointerCount == 0) return Output.None
        lastX = remainingX
        lastY = remainingY
        pointerDownX = remainingX
        pointerDownY = remainingY
        return Output.None
    }

    fun onMoveSingle(
        x: Float,
        y: Float,
        timeMs: Long,
        activeTool: ToolMode,
        selectMode: SelectMode,
        snapEnabled: Boolean,
        snapStepPx: Float = 26f,
        modalOpActive: Boolean = false
    ): Output {
        if (maxPointerCount == 0) return Output.None
        // After a 2-finger pinch/pan, ignore residual single-finger motion until all fingers lift!
        if (multiTouchSession) {
            lastX = x
            lastY = y
            return Output.None
        }

        val dx = x - lastX
        val dy = y - lastY
        val totalDx = x - pointerDownX
        val totalDy = y - pointerDownY
        val totalDist = hypot(totalDx, totalDy)

        var justStartedTransform = false
        if (!moved && !longPressFired && totalDist > touchSlopPx) {
            moved = true
            if (modalOpActive) {
                modalDragging = true
            } else if (activeTool == ToolMode.BoxSelect) {
                boxSelecting = true
            } else if (activeTool.isTransform) {
                transforming = true
                justStartedTransform = true
            }
        }

        lastX = x
        lastY = y

        // Holding still past longPressMs triggers radial menu or loupe (disabled during modal drag/box select)
        if (!moved && !longPressFired && !modalOpActive && (timeMs - downTimeMs) >= longPressMs) {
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

        if (modalDragging && modalOpActive) {
            return Output.ModalDrag(dx, dy, totalDx, totalDy)
        }

        if (boxSelecting && activeTool == ToolMode.BoxSelect) {
            return Output.BoxSelectUpdate(pointerDownX, pointerDownY, x, y)
        }

        if (justStartedTransform) {
            return Output.BeginTransform(pointerDownX, pointerDownY, totalDx, totalDy)
        }

        return if (transforming && activeTool.isTransform) {
            accumulatedSnap += hypot(dx, dy)
            val tick = snapEnabled && accumulatedSnap >= snapStepPx
            if (tick) accumulatedSnap = 0f
            Output.TransformDrag(dx, dy, totalDx, totalDy, tick)
        } else {
            Output.Orbit(dx, dy)
        }
    }

    fun onMoveTwo(p0x: Float, p0y: Float, p1x: Float, p1y: Float): Output {
        if (maxPointerCount == 0) return Output.None
        val midX = (p0x + p1x) * 0.5f
        val midY = (p0y + p1y) * 0.5f
        val dist = hypot(p1x - p0x, p1y - p0y).coerceAtLeast(1f)
        val panDx = midX - lastTwoMidX
        val panDy = midY - lastTwoMidY
        if (hypot(midX - initialMidX, midY - initialMidY) > 3f || kotlin.math.abs(dist - initialDistance) > 4f) {
            moved = true
        }
        val zoomFactor = (dist / lastTwoDist.coerceAtLeast(1f)).coerceIn(0.6f, 1.6f)
        lastTwoMidX = midX
        lastTwoMidY = midY
        lastTwoDist = dist
        return Output.PanZoom(panDx, panDy, zoomFactor)
    }

    fun cancel() {
        moved = false
        longPressFired = false
        transforming = false
        boxSelecting = false
        modalDragging = false
        multiTouchSession = false
        maxPointerCount = 0
        lastTapTimeMs = 0L
    }

    fun onUp(x: Float, y: Float, timeMs: Long, selectMode: SelectMode): Output {
        if (maxPointerCount == 0) return Output.None
        val elapsed = timeMs - downTimeMs
        val wasLongPress = longPressFired
        val wasTransform = transforming
        val wasBox = boxSelecting
        val wasModal = modalDragging
        val count = maxPointerCount
        val wasMoved = moved
        val startX = pointerDownX
        val startY = pointerDownY

        longPressFired = false
        transforming = false
        boxSelecting = false
        modalDragging = false
        multiTouchSession = false
        moved = false
        maxPointerCount = 0

        if (count == 2 && !wasMoved && elapsed <= multiTapWindowMs) {
            return Output.UndoTap
        }
        if (count >= 3 && !wasMoved && elapsed <= multiTapWindowMs) {
            return Output.RedoTap
        }

        if (wasBox) {
            return Output.BoxSelectCommit(startX, startY, x, y)
        }

        if (wasModal) {
            return Output.None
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

        if (!wasMoved && count == 1 && elapsed >= longPressMs) {
            return if (selectMode == SelectMode.Vertex || selectMode == SelectMode.Edge)
                Output.PickTap(x, y, false) else Output.ShowRadialMenu(x, y)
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
        fun modalValue(start: ModalOpState, dx: Float, snap: SnapSettings): Float {
            val value = start.primary
            return when (start.kind) {
                ModalOpKind.Extrude -> {
                    val raw = value + dx * 0.005f
                    (if (snap.enabled) snapScalar(raw, snap.gridStep) else raw).coerceIn(-3f, 3f)
                }
                ModalOpKind.Inset -> (value + dx * 0.0025f).coerceIn(0.02f, 0.90f)
                ModalOpKind.Bevel -> (value + dx * minOf(0.0012f, value / 40f)).coerceIn(0.00001f, 0.45f)
                ModalOpKind.LoopCut -> (value + dx * 0.002f).coerceIn(0.05f, 0.95f)
                ModalOpKind.Poke -> (value + dx * 0.004f).coerceIn(-2f, 2f)
            }
        }

        fun snapScalar(value: Float, step: Float): Float {
            if (step <= 1e-5f) return value
            return round(value / step) * step
        }

        fun radialSliceForAngle(dx: Float, dy: Float, sliceCount: Int): Int {
            if (hypot(dx, dy) < 28f || sliceCount <= 0) return -1
            var angle = Math.toDegrees(kotlin.math.atan2(dy.toDouble(), dx.toDouble()))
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
                RadialAction("dissolve", "Dissolve", 0xFFFB923C),
                RadialAction("fill", "Fill", 0xFF94A3B8)
            )
            SelectMode.Vertex -> listOf(
                RadialAction("move", "Move", 0xFF34D3FF),
                RadialAction("merge", "Merge", 0xFF4ADE80),
                RadialAction("connect", "Connect", 0xFFFBBF24),
                RadialAction("bevel", "Bevel", 0xFFA78BFA),
                RadialAction("smooth", "Smooth", 0xFFFB923C),
                RadialAction("delete", "Delete", 0xFFF87171)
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
