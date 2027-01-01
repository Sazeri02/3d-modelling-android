package com.sazeri.thumbmesh.gl

import android.content.Context
import android.opengl.GLSurfaceView
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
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
    private val onModalDrag: (Float, Float) -> Unit,
    private val onLiveValue: (String?) -> Unit,
    private val onToast: (String) -> Unit
) : GLSurfaceView(context) {

    var activeTool: ToolMode = ToolMode.Select
    var selectMode: SelectMode = SelectMode.Face
    var selectAction: SelectAction = SelectAction.Replace
    var axisLock: AxisLock = AxisLock.Free
    var snapSettings: SnapSettings = SnapSettings()
    var modalOpActive: Boolean = false

    private val gesture = GestureController()
    private var activeGizmoAxisOverride: Int = -1
    private var lastLiveReadout: String? = null

    init {
        setEGLContextClientVersion(3)
        preserveEGLContextOnPause = true
        setRenderer(object : Renderer {
            override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                NativeEngine.nativeInitGL()
                val basis = NativeEngine.getCameraBasis()
                post {
                    onCameraChanged(basis)
                    onStateChanged()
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
        // Power-efficient demand rendering: renders at full 60+ FPS during gestures/animations and 0% GPU when idle!
        renderMode = RENDERMODE_WHEN_DIRTY
    }

    fun runOnGLAndRender(refreshSummary: Boolean = true, block: () -> Unit) {
        queueEvent {
            block()
            val basis = NativeEngine.getCameraBasis()
            requestRender()
            post {
                onCameraChanged(basis)
                if (refreshSummary) onStateChanged()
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

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val action = event.actionMasked
        when (action) {
            MotionEvent.ACTION_DOWN -> {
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

            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                handleGesture(gesture.onUp(event.x, event.y, event.eventTime, selectMode))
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
                    NativeEngine.nativeBeginSession(toolCode, ax)
                    requestRender()
                }
            }

            is GestureController.Output.TransformDrag -> {
                val fallbackAxis = axisLock.code
                queueEvent {
                    val ax = if (activeGizmoAxisOverride >= 0) activeGizmoAxisOverride else fallbackAxis
                    val readout = NativeEngine.nativeUpdateScreenTransform(output.totalDx, output.totalDy, ax)
                    requestRender()
                    post {
                        if (snapSettings.enabled && readout.isNotEmpty() && readout != lastLiveReadout) {
                            performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
                        }
                        lastLiveReadout = readout
                        if (readout.isNotEmpty()) onLiveValue(readout)
                    }
                }
            }

            is GestureController.Output.ModalDrag -> {
                onModalDrag(output.dx, output.dy)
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
                            onToast("Selected $cnt")
                        }
                        onStateChanged()
                    }
                }
            }

            GestureController.Output.CommitTransform -> {
                onLiveValue(null)
                val restoreAxis = axisLock.code
                queueEvent {
                    activeGizmoAxisOverride = -1
                    NativeEngine.nativeCommitSession()
                    NativeEngine.nativeSetAxisGuide(restoreAxis)
                    requestRender()
                    post { onStateChanged() }
                }
            }

            is GestureController.Output.PickTap -> {
                updateNativeLoupe(false, 0f, 0f)
                val thumbRadius = 38f * resources.displayMetrics.density
                val act = if (output.additive) SelectAction.Toggle.code else selectAction.code
                queueEvent {
                    val hit = NativeEngine.nativePickAt(output.x, output.y, act, thumbRadius)
                    requestRender()
                    post {
                        if (hit) performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP)
                        onStateChanged()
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
                            onToast("Edge loop selected")
                        }
                        onStateChanged()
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
                            onToast("Undo")
                        }
                        onStateChanged()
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
                            onToast("Redo")
                        }
                        onStateChanged()
                    }
                }
            }
        }
    }

    override fun onDetachedFromWindow() {
        queueEvent { NativeEngine.nativeReleaseGL() }
        super.onDetachedFromWindow()
    }
}
