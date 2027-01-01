package com.sazeri.thumbmesh.gl

import android.content.Context
import android.opengl.GLSurfaceView
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.KeyEvent
import android.view.accessibility.AccessibilityNodeInfo
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.AxisLock
import com.sazeri.thumbmesh.core.CameraBasis
import com.sazeri.thumbmesh.core.GestureController
import com.sazeri.thumbmesh.core.NativeEngine
import com.sazeri.thumbmesh.core.SelectAction
import com.sazeri.thumbmesh.core.SelectMode
import com.sazeri.thumbmesh.core.SnapSettings
import com.sazeri.thumbmesh.core.ToolMode
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class ViewportView(
    context: Context,
    private val onStateChanged: () -> Unit,
    private val onCameraChanged: (CameraBasis) -> Unit,
    private val onRadialMenu: (Boolean, Float, Float) -> Unit,
    private val onLoupeChanged: (Boolean, Float, Float) -> Unit,
    private val onBoxSelectRect: (Boolean, Float, Float, Float, Float) -> Unit,
    private val onModalStart: () -> Unit,
    private val onModalCancel: () -> Unit,
    private val onModalDrag: (Float, Float) -> Unit,
    private val onLiveValue: (String?) -> Unit,
    private val onToast: (String) -> Unit
) : GLSurfaceView(context) {

    var activeTool: ToolMode = ToolMode.Select
    var selectMode: SelectMode = SelectMode.Face
        set(value) {
            if (field != value && !modalOpActive) contentDescription = context.getString(R.string.viewport)
            field = value
        }
    var selectAction: SelectAction = SelectAction.Replace
    var axisLock: AxisLock = AxisLock.Free
    var snapSettings: SnapSettings = SnapSettings()
    var modalOpActive: Boolean = false
        set(value) {
            if (field == value) return
            field = value
            isClickable = !value
            contentDescription = context.getString(if (value) R.string.preview_active else R.string.viewport)
        }

    private val gesture = GestureController(touchSlopPx = android.view.ViewConfiguration.get(context).scaledTouchSlop.toFloat())
    private enum class MouseDrag { Orbit, Pan, Ignore }
    private var mouseDrag: MouseDrag? = null
    private var mouseX = 0f
    private var mouseY = 0f
    private var pickRadius = 38f * resources.displayMetrics.density
    private var holdX = 0f
    private var holdY = 0f
    private var sequence = 0L
    private val fireHold = Runnable {
        if (!modalOpActive && gesture.awaitingHold) handleGesture(gesture.onMoveSingle(
            holdX, holdY, android.os.SystemClock.uptimeMillis(), activeTool, selectMode, snapSettings.enabled
        ))
    }
    private var activeGizmoAxisOverride: Int = -1
    private var lastLiveReadout: String? = null

    init {
        isFocusableInTouchMode = true
        isClickable = true
        accessibilityLiveRegion = ACCESSIBILITY_LIVE_REGION_POLITE
        contentDescription = context.getString(R.string.viewport)
        setEGLContextClientVersion(3)
        preserveEGLContextOnPause = true
        setRenderer(object : Renderer {
            override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                if (!NativeEngine.nativeInitGL()) {
                    post {
                        android.app.AlertDialog.Builder(context)
                            .setTitle(context.getString(R.string.viewport_error))
                            .setMessage(context.getString(R.string.viewport_message))
                            .setPositiveButton(context.getString(R.string.retry)) { _, _ ->
                                queueEvent {
                                    if (NativeEngine.nativeInitGL()) requestRender()
                                    else post { onToast(context.getString(R.string.gl_failed)) }
                                }
                            }
                            .setNegativeButton(context.getString(R.string.dismiss), null).show()
                    }
                    return
                }
                val basis = NativeEngine.getCameraBasis()
                post {
                    onCameraChanged(basis)
                    publishSceneChange()
                }
            }

            override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                NativeEngine.nativeResize(width, height)
            }

            override fun onDrawFrame(gl: GL10?) {
                val stillAnimating = NativeEngine.nativeRender()
                if (stillAnimating) {
                    val basis = NativeEngine.getCameraBasis()
                    post { onCameraChanged(basis) }
                    requestRender()
                }
            }
        })
        renderMode = RENDERMODE_WHEN_DIRTY
    }

    private val previews = com.sazeri.thumbmesh.core.PreviewQueue { action ->
        queueEvent { action(); requestRender() }
    }

    fun preview(block: () -> Unit) = previews.submit(block)

    fun runOnGLAndRender(refreshSummary: Boolean = true, block: () -> Unit) {
        previews.closeBatch()
        queueEvent {
            block()
            val basis = NativeEngine.getCameraBasis()
            requestRender()
            post {
                onCameraChanged(basis)
                if (refreshSummary) publishSceneChange()
            }
        }
    }

    private fun updateNativeLoupe(show: Boolean, touchX: Float, touchY: Float) {
        val density = resources.displayMetrics.density
        val sizePx = 104f * density
        val offsetY = 112f * density
        val centerX = touchX.coerceIn(sizePx * 0.55f, (width - sizePx * 0.55f).coerceAtLeast(sizePx * 0.55f))
        val centerY = (touchY - offsetY).coerceAtLeast(sizePx * 0.6f)
        queueEvent {
            NativeEngine.nativeSetLoupeState(show, touchX, touchY, centerX, centerY, sizePx)
            requestRender()
        }
        onLoupeChanged(show, centerX, centerY)
    }

    // Only a successful step identifies the last selected element. Clear,
    // box selection, undo and mesh edits can replace it without changing modes.
    private fun publishSceneChange(index: Int = -1, count: Int = 0) {
        if (!modalOpActive) {
            val viewport = context.getString(R.string.viewport)
            val total = if (count > 0) context.getString(R.string.selected_count, count) + ". " else ""
            val label = if (index < 0) total + viewport else {
                val kind = context.getString(when (selectMode) {
                    SelectMode.Object -> R.string.element_object
                    SelectMode.Vertex -> R.string.element_vertex
                    SelectMode.Edge -> R.string.element_edge
                    SelectMode.Face -> R.string.element_face
                })
                context.getString(R.string.element_index, kind, index + 1) + ". " + total + viewport
            }
            if (contentDescription != label) contentDescription = label
        }
        onStateChanged()
    }

    private fun step(delta: Int) {
        if (modalOpActive) return
        val mode = selectMode
        runOnGLAndRender(refreshSummary = false) {
            val index = NativeEngine.nativeStepSelection(delta)
            post { publishSceneChange(if (mode == selectMode) index else -1) }
        }
    }

    private fun extendSelection(delta: Int): Boolean {
        val mode = selectMode
        if (modalOpActive || mode == SelectMode.Object) return false
        runOnGLAndRender(refreshSummary = false) {
            val (index, count) = NativeEngine.nativeExtendSelection(delta, mode.code)
            post {
                if (mode == selectMode) publishSceneChange(index, count)
                else publishSceneChange()
            }
        }
        return true
    }

    private var tap: GestureController.Output.PickTap? = null

    override fun performClick(): Boolean {
        if (modalOpActive) return false
        super.performClick()
        val pick = tap
        tap = null
        if (pick != null) {
            contentDescription = context.getString(R.string.viewport)
            handleGesture(pick)
        } else step(1)
        return true
    }

    override fun onInitializeAccessibilityNodeInfo(info: AccessibilityNodeInfo) {
        super.onInitializeAccessibilityNodeInfo(info)
        if (modalOpActive) {
            info.addAction(AccessibilityNodeInfo.AccessibilityAction(R.id.cancel_preview_action, context.getString(R.string.cancel)))
            return
        }
        if (selectMode != SelectMode.Object) {
            info.addAction(AccessibilityNodeInfo.AccessibilityAction(R.id.add_next_element_action, context.getString(R.string.add_next_element)))
            info.addAction(AccessibilityNodeInfo.AccessibilityAction(R.id.add_previous_element_action, context.getString(R.string.add_previous_element)))
        }
        info.isScrollable = true
        info.addAction(AccessibilityNodeInfo.AccessibilityAction(R.id.next_element_action, context.getString(R.string.next_element)))
        info.addAction(AccessibilityNodeInfo.AccessibilityAction(R.id.previous_element_action, context.getString(R.string.previous_element)))
        info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_FORWARD)
        info.addAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SCROLL_BACKWARD)
    }

    override fun performAccessibilityAction(action: Int, arguments: android.os.Bundle?): Boolean {
        return when (action) {
            R.id.cancel_preview_action -> {
                if (!modalOpActive) return false
                cancelViewportGesture()
                true
            }
            AccessibilityNodeInfo.ACTION_CLICK -> !modalOpActive && performClick()
            R.id.add_next_element_action -> extendSelection(1)
            R.id.add_previous_element_action -> extendSelection(-1)
            R.id.next_element_action, AccessibilityNodeInfo.ACTION_SCROLL_FORWARD -> {
                if (modalOpActive) return false
                step(1)
                true
            }
            R.id.previous_element_action, AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD -> {
                if (modalOpActive) return false
                step(-1)
                true
            }
            else -> super.performAccessibilityAction(action, arguments)
        }
    }

    private fun cancelViewportGesture() {
        removeCallbacks(fireHold)
        gesture.cancel()
        tap = null
        updateNativeLoupe(false, 0f, 0f)
        onRadialMenu(false, 0f, 0f)
        onBoxSelectRect(false, 0f, 0f, 0f, 0f)
        if (modalOpActive) onModalCancel() else handleGesture(GestureController.Output.CancelTransform)
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        // Only consume the advertised shortcuts. In particular, Ctrl+Alt
        // combinations must remain available to assistive input services.
        when {
            keyCode == KeyEvent.KEYCODE_ESCAPE && mouseDrag != null &&
                (event.hasNoModifiers() || event.hasModifiers(KeyEvent.META_SHIFT_ON)) ->
                mouseDrag = MouseDrag.Ignore
            keyCode == KeyEvent.KEYCODE_ESCAPE && event.hasNoModifiers() -> cancelViewportGesture()
            modalOpActive -> return super.onKeyDown(keyCode, event)
            keyCode == KeyEvent.KEYCODE_DPAD_RIGHT && event.hasModifiers(KeyEvent.META_SHIFT_ON) &&
                selectMode != SelectMode.Object -> extendSelection(1)
            keyCode == KeyEvent.KEYCODE_DPAD_LEFT && event.hasModifiers(KeyEvent.META_SHIFT_ON) &&
                selectMode != SelectMode.Object -> extendSelection(-1)
            keyCode == KeyEvent.KEYCODE_DPAD_RIGHT && event.hasNoModifiers() -> performClick()
            keyCode == KeyEvent.KEYCODE_DPAD_LEFT && event.hasNoModifiers() -> step(-1)
            keyCode == KeyEvent.KEYCODE_Z && event.hasModifiers(KeyEvent.META_CTRL_ON or KeyEvent.META_SHIFT_ON) ->
                handleGesture(GestureController.Output.RedoTap)
            keyCode == KeyEvent.KEYCODE_Z && event.hasModifiers(KeyEvent.META_CTRL_ON) ->
                handleGesture(GestureController.Output.UndoTap)
            keyCode == KeyEvent.KEYCODE_A && event.hasModifiers(KeyEvent.META_CTRL_ON) ->
                runOnGLAndRender { NativeEngine.nativeSelectAll() }
            keyCode == KeyEvent.KEYCODE_F && event.hasNoModifiers() ->
                runOnGLAndRender(false) { NativeEngine.nativeFrameActive() }
            else -> return super.onKeyDown(keyCode, event)
        }
        return true
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        if (event.actionMasked != MotionEvent.ACTION_SCROLL) return super.onGenericMotionEvent(event)
        val factor = kotlin.math.exp(event.getAxisValue(MotionEvent.AXIS_VSCROLL) * 0.12f)
        runOnGLAndRender(false) { NativeEngine.nativeZoom(factor) }
        return true
    }

    // Own the whole non-primary mouse stream, including lift when buttonState
    // is already zero. Camera controls must never start or commit a tool.
    private fun handleMouseNavigation(event: MotionEvent): Boolean {
        val action = event.actionMasked
        if (action == MotionEvent.ACTION_DOWN) {
            mouseDrag = null
            if (event.getToolType(0) != MotionEvent.TOOL_TYPE_MOUSE ||
                event.buttonState == 0 || event.buttonState == MotionEvent.BUTTON_PRIMARY) return false

            requestFocus()
            removeCallbacks(fireHold)
            gesture.cancel()
            mouseX = event.x
            mouseY = event.y
            mouseDrag = when {
                event.buttonState != MotionEvent.BUTTON_TERTIARY -> MouseDrag.Ignore
                (KeyEvent.normalizeMetaState(event.metaState) and KeyEvent.META_SHIFT_ON) != 0 -> MouseDrag.Pan
                else -> MouseDrag.Orbit
            }
            return true
        }
        val drag = mouseDrag ?: return false
        if (action == MotionEvent.ACTION_CANCEL) {
            mouseDrag = null
            return true
        }
        if (action == MotionEvent.ACTION_UP) mouseDrag = null
        else if (action != MotionEvent.ACTION_MOVE || event.buttonState != MotionEvent.BUTTON_TERTIARY) {
            mouseDrag = MouseDrag.Ignore
            return true
        }
        if (drag == MouseDrag.Ignore) return true
        val dx = event.x - mouseX
        val dy = event.y - mouseY
        mouseX = event.x
        mouseY = event.y
        if (dx != 0f || dy != 0f) {
            runOnGLAndRender(refreshSummary = false) {
                if (drag == MouseDrag.Pan) NativeEngine.nativePan(dx, dy)
                else NativeEngine.nativeOrbit(dx, dy)
            }
        }
        return true
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (handleMouseNavigation(event)) return true
        val action = event.actionMasked
        when (action) {
            MotionEvent.ACTION_DOWN -> {
                requestFocus()
                sequence++
                pickRadius = (when (event.getToolType(0)) {
                    MotionEvent.TOOL_TYPE_STYLUS, MotionEvent.TOOL_TYPE_MOUSE -> 8f
                    else -> 38f
                }) * resources.displayMetrics.density
                holdX = event.x
                holdY = event.y
                if (modalOpActive) onModalStart() else postDelayed(fireHold, gesture.longPressMs)
                lastLiveReadout = null
                gesture.onDown(event.x, event.y, event.eventTime, event.pointerCount)
                if (activeTool.isTransform && !modalOpActive) {
                    val x = event.x
                    val y = event.y
                    queueEvent {
                        val h = NativeEngine.nativePickGizmoHandle(x, y)
                        activeGizmoAxisOverride = when (h) {
                            1 -> AxisLock.X.code
                            2 -> AxisLock.Y.code
                            3 -> AxisLock.Z.code
                            4 -> AxisLock.XY.code
                            5 -> AxisLock.XZ.code
                            6 -> AxisLock.YZ.code
                            7 -> AxisLock.Free.code
                            else -> -1
                        }
                        requestRender()
                    }
                } else {
                    queueEvent { activeGizmoAxisOverride = -1 }
                }
            }

            MotionEvent.ACTION_POINTER_DOWN -> {
                removeCallbacks(fireHold)
                onBoxSelectRect(false, 0f, 0f, 0f, 0f)
                if (event.pointerCount >= 2) {
                    val out = gesture.onPointerDown(
                        event.getX(0), event.getY(0),
                        event.getX(1), event.getY(1),
                        event.pointerCount
                    )
                    handleGesture(out)
                }
            }

            MotionEvent.ACTION_POINTER_UP -> {
                val upIndex = event.actionIndex
                val remainIdx = if (upIndex == 0 && event.pointerCount > 1) 1 else 0
                if (remainIdx < event.pointerCount) {
                    gesture.onPointerUp(event.getX(remainIdx), event.getY(remainIdx))
                }
            }

            MotionEvent.ACTION_MOVE -> {
                holdX = event.x
                holdY = event.y
                if (event.pointerCount >= 2) {
                    handleGesture(
                        gesture.onMoveTwo(
                            event.getX(0), event.getY(0),
                            event.getX(1), event.getY(1)
                        )
                    )
                } else {
                    handleGesture(
                        gesture.onMoveSingle(
                            event.x, event.y, event.eventTime,
                            activeTool, selectMode, snapSettings.enabled,
                            modalOpActive = modalOpActive
                        )
                    )
                }
            }

            MotionEvent.ACTION_CANCEL -> cancelViewportGesture()
            MotionEvent.ACTION_UP -> {
                removeCallbacks(fireHold)
                if (event.x != holdX || event.y != holdY) {
                    handleGesture(gesture.onMoveSingle(event.x, event.y, event.eventTime, activeTool, selectMode,
                        snapSettings.enabled, modalOpActive = modalOpActive))
                }
                val result = gesture.onUp(event.x, event.y, event.eventTime, selectMode)
                if (!modalOpActive && result is GestureController.Output.PickTap) {
                    tap = result
                    performClick()
                } else if (!modalOpActive) handleGesture(result)
            }
        }
        return true
    }

    private fun handleGesture(output: GestureController.Output) {
        when (output) {
            GestureController.Output.None -> Unit

            is GestureController.Output.Orbit -> {
                queueEvent {
                    NativeEngine.nativeOrbit(output.dx, output.dy)
                    val basis = NativeEngine.getCameraBasis()
                    requestRender()
                    post { onCameraChanged(basis) }
                }
            }

            is GestureController.Output.PanZoom -> {
                queueEvent {
                    NativeEngine.nativePan(output.panDx, output.panDy)
                    NativeEngine.nativeZoom(output.zoomFactor)
                    val basis = NativeEngine.getCameraBasis()
                    requestRender()
                    post { onCameraChanged(basis) }
                }
            }

            is GestureController.Output.BeginTransform -> {
                val toolCode = activeTool.code
                val fallbackAxis = axisLock.code
                queueEvent {
                    val ax = if (activeGizmoAxisOverride >= 0) activeGizmoAxisOverride else fallbackAxis
                    if (NativeEngine.nativeBeginSession(toolCode, ax)) {
                        NativeEngine.nativeUpdateScreenTransform(output.totalDx, output.totalDy, ax)
                    } else post { onToast(context.getString(R.string.editable_required)) }
                    requestRender()
                }
            }

            is GestureController.Output.TransformDrag -> {
                val token = sequence
                val fallbackAxis = axisLock.code
                preview {
                    val ax = if (activeGizmoAxisOverride >= 0) activeGizmoAxisOverride else fallbackAxis
                    val readout = NativeEngine.nativeUpdateScreenTransform(output.totalDx, output.totalDy, ax)
                    requestRender()
                    post {
                        if (token != sequence) return@post
                        if (snapSettings.enabled && readout.isNotEmpty() && readout != lastLiveReadout) {
                            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
                        }
                        lastLiveReadout = readout
                        if (readout.isNotEmpty()) onLiveValue(readout)
                    }
                }
            }

            is GestureController.Output.ModalDrag -> {
                onModalDrag(output.totalDx, output.totalDy)
            }

            is GestureController.Output.BoxSelectUpdate -> {
                onBoxSelectRect(true, output.x0, output.y0, output.x1, output.y1)
            }

            is GestureController.Output.BoxSelectCommit -> {
                onBoxSelectRect(false, 0f, 0f, 0f, 0f)
                val act = selectAction.code
                queueEvent {
                    val cnt = NativeEngine.nativeBoxSelect(output.x0, output.y0, output.x1, output.y1, act)
                    requestRender()
                    post {
                        if (cnt > 0) {
                            performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP)
                            onToast(context.getString(R.string.selected_count, cnt))
                        }
                        publishSceneChange()
                    }
                }
            }

            GestureController.Output.CancelTransform -> {
                previews.closeBatch()
                sequence++
                onLiveValue(null)
                queueEvent {
                    activeGizmoAxisOverride = -1
                    NativeEngine.nativeCancelSession()
                    NativeEngine.nativeSetAxisGuide(axisLock.code)
                    requestRender()
                    post { publishSceneChange() }
                }
            }
            GestureController.Output.CommitTransform -> {
                previews.closeBatch()
                sequence++
                onLiveValue(null)
                val restoreAxis = axisLock.code
                queueEvent {
                    activeGizmoAxisOverride = -1
                    NativeEngine.nativeCommitSession()
                    NativeEngine.nativeSetAxisGuide(restoreAxis)
                    requestRender()
                    post { publishSceneChange() }
                }
            }

            is GestureController.Output.PickTap -> {
                updateNativeLoupe(false, 0f, 0f)
                val thumbRadius = pickRadius
                val act = if (output.additive) SelectAction.Toggle.code else selectAction.code
                queueEvent {
                    val hit = NativeEngine.nativePickAt(output.x, output.y, act, thumbRadius)
                    requestRender()
                    post {
                        if (hit) performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP)
                        publishSceneChange()
                    }
                }
            }

            is GestureController.Output.DoubleTapEdgeLoop -> {
                queueEvent {
                    val ok = NativeEngine.nativeSelectLoopAt(output.x, output.y, ring = false)
                    requestRender()
                    post {
                        if (ok) {
                            performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
                            onToast(context.getString(R.string.loop_selected))
                        }
                        publishSceneChange()
                    }
                }
            }

            is GestureController.Output.ShowRadialMenu -> {
                performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
                onRadialMenu(true, output.x, output.y)
            }

            is GestureController.Output.ShowLoupe -> {
                updateNativeLoupe(true, output.x, output.y)
            }

            GestureController.Output.HideLoupe -> {
                updateNativeLoupe(false, 0f, 0f)
            }

            GestureController.Output.UndoTap -> {
                queueEvent {
                    val ok = NativeEngine.nativeUndo()
                    requestRender()
                    post {
                        if (ok) {
                            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
                            onToast(context.getString(R.string.undo))
                        }
                        publishSceneChange()
                    }
                }
            }

            GestureController.Output.RedoTap -> {
                queueEvent {
                    val ok = NativeEngine.nativeRedo()
                    requestRender()
                    post {
                        if (ok) {
                            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
                            onToast(context.getString(R.string.redo))
                        }
                        publishSceneChange()
                    }
                }
            }
        }
    }

    override fun onDetachedFromWindow() {
        removeCallbacks(fireHold)
        gesture.cancel()
        queueEvent { NativeEngine.nativeCancelSession(); NativeEngine.nativeReleaseGL() }
        mouseDrag = null
        super.onDetachedFromWindow()
    }
}
