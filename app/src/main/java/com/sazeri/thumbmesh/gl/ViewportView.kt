package com.sazeri.thumbmesh.gl

import android.content.Context
import android.opengl.GLSurfaceView
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import com.sazeri.thumbmesh.core.AxisLock
import com.sazeri.thumbmesh.core.GestureController
import com.sazeri.thumbmesh.core.NativeEngine
import com.sazeri.thumbmesh.core.SelectMode
import com.sazeri.thumbmesh.core.SnapSettings
import com.sazeri.thumbmesh.core.ToolMode
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class ViewportView(
    context: Context,
    private val onStateChanged: () -> Unit,
    private val onRadialMenu: (Boolean, Float, Float) -> Unit,
    private val onLoupeChanged: (Boolean, Float, Float) -> Unit,
    private val onLiveValue: (String?) -> Unit,
    private val onToast: (String) -> Unit
) : GLSurfaceView(context) {

    var activeTool: ToolMode = ToolMode.Select
    var selectMode: SelectMode = SelectMode.Face
    var axisLock: AxisLock = AxisLock.Free
    var snapSettings: SnapSettings = SnapSettings()

    private val gesture = GestureController()
    private var dragAccumulator = 0f

    init {
        setEGLContextClientVersion(3)
        setRenderer(object : Renderer {
            override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                NativeEngine.nativeInitGL()
                onStateChanged()
            }

            override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                NativeEngine.nativeResize(width, height)
            }

            override fun onDrawFrame(gl: GL10?) {
                NativeEngine.nativeRender()
            }
        })
        renderMode = RENDERMODE_CONTINUOUSLY
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val action = event.actionMasked
        when (action) {
            MotionEvent.ACTION_DOWN -> {
                dragAccumulator = 0f
                gesture.onDown(event.x, event.y, event.eventTime, event.pointerCount)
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
                            activeTool, selectMode, snapSettings.enabled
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
                queueEvent { NativeEngine.nativeOrbit(output.dx, output.dy) }
            }
            is GestureController.Output.PanZoom -> {
                queueEvent {
                    NativeEngine.nativePan(output.panDx, output.panDy)
                    NativeEngine.nativeZoom(output.zoomFactor)
                }
            }
            is GestureController.Output.TransformDrag -> {
                if (output.snappedTick) {
                    performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK)
                }
                val scale = if (activeTool == ToolMode.Rotate) 0.35f else 0.008f
                val dx = output.dx * scale
                val dy = -output.dy * scale
                dragAccumulator += when (activeTool) {
                    ToolMode.Rotate -> output.dx * 0.4f
                    ToolMode.Scale -> output.dx * 0.006f
                    else -> if (axisLock == AxisLock.Y) dy else dx
                }
                val label = when (activeTool) {
                    ToolMode.Rotate -> "%.1f°".format(
                        if (snapSettings.enabled) GestureController.snapScalar(dragAccumulator, snapSettings.angleStepDeg) else dragAccumulator
                    )
                    ToolMode.Scale -> "%.2f×".format((1f + dragAccumulator).coerceAtLeast(0.1f))
                    else -> "%+.2f m".format(
                        if (snapSettings.enabled) GestureController.snapScalar(dragAccumulator, snapSettings.gridStep) else dragAccumulator
                    )
                }
                onLiveValue(label)
                queueEvent {
                    when (activeTool) {
                        ToolMode.Move -> NativeEngine.nativeTransformDelta(
                            1, axisLock.code, dx, dy, if (axisLock == AxisLock.Z) dy else 0f
                        )
                        ToolMode.Rotate -> NativeEngine.nativeTransformDelta(
                            2, axisLock.code, output.dx * 0.4f, 0f, 0f
                        )
                        ToolMode.Scale -> NativeEngine.nativeTransformDelta(
                            3, axisLock.code, output.dx * 0.004f, 0f, 0f
                        )
                        else -> Unit
                    }
                }
            }
            GestureController.Output.CommitTransform -> {
                onLiveValue(null)
                queueEvent {
                    NativeEngine.nativeCommitHistory(activeTool.label)
                    post { onStateChanged() }
                }
            }
            is GestureController.Output.PickTap -> {
                onLoupeChanged(false, output.x, output.y)
                val thumbRadius = 38f * resources.displayMetrics.density
                queueEvent {
                    val hit = NativeEngine.nativePickAt(output.x, output.y, output.additive, thumbRadius)
                    if (hit) post { performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP) }
                    post { onStateChanged() }
                }
            }
            is GestureController.Output.DoubleTapEdgeLoop -> {
                queueEvent {
                    val ok = NativeEngine.nativeSelectLoopAt(output.x, output.y, ring = false)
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
                onLoupeChanged(true, output.x, output.y)
            }
            GestureController.Output.HideLoupe -> {
                onLoupeChanged(false, 0f, 0f)
            }
            GestureController.Output.UndoTap -> {
                queueEvent {
                    val ok = NativeEngine.nativeUndo()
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
        super.onDetachedFromWindow()
    }
}
