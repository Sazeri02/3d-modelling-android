package com.sazeri.thumbmesh

import android.content.res.Configuration
import android.os.SystemClock
import android.view.InputDevice
import android.view.MotionEvent
import android.view.KeyEvent
import android.view.View
import android.view.accessibility.AccessibilityNodeInfo
import android.view.ViewGroup
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.sazeri.thumbmesh.core.NativeEngine
import com.sazeri.thumbmesh.core.SelectMode
import com.sazeri.thumbmesh.core.ToolMode
import com.sazeri.thumbmesh.gl.ViewportView
import java.util.Locale
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class AccessibilityTest {
    @Test fun localizedResourcesWorkInRtlAtDoubleSize() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val config = Configuration(context.resources.configuration).apply {
            setLocale(Locale.forLanguageTag("ar"))
            fontScale = 2f
            screenWidthDp = 320
        }
        val rtl = context.createConfigurationContext(config)
        assertEquals(View.LAYOUT_DIRECTION_RTL, rtl.resources.configuration.layoutDirection)
        assertEquals("مصفوفة", rtl.getString(R.string.mod_array))
        assertEquals("تفعيل مصفوفة", rtl.getString(R.string.modifier_switch, rtl.getString(R.string.mod_array)))
        assertTrue(rtl.getString(R.string.project_details, "تاريخ", 18L).contains("كيلوبايت"))
        assertTrue(rtl.getString(R.string.shortcut_keys).contains("القلم"))
        assertTrue(rtl.getString(R.string.mod_offset, 2.5f, 1.25f).contains("الإزاحة"))
        assertTrue(rtl.getString(R.string.mod_segments, 4, 0.5f).contains("المقطع"))
        assertEquals("تحديد", rtl.getString(R.string.select))
        assertEquals("حذف مجسم", rtl.getString(R.string.delete_item, "مجسم"))
        assertTrue(rtl.getString(R.string.scene_limit, 32).contains("ذاكرة"))
        assertTrue(rtl.getString(R.string.element_index, "وجه", 3).contains("وجه"))
    }

    private fun viewport(view: View): ViewportView? {
        if (view is ViewportView) return view
        if (view is ViewGroup) {
            for (i in 0 until view.childCount) viewport(view.getChildAt(i))?.let { return it }
        }
        return null
    }

    private fun checkMouseWheel(activity: ActivityScenario<MainActivity>, view: ViewportView) {
        fun distance(stopAnimation: Boolean = false): Float {
            var value = Float.NaN
            val done = CountDownLatch(1)
            view.queueEvent {
                if (stopAnimation) NativeEngine.nativeZoom(1f)
                value = NativeEngine.getCameraBasis().distance
                done.countDown()
            }
            assertTrue(done.await(45, TimeUnit.SECONDS))
            assertTrue(value.isFinite() && value > 0f)
            return value
        }

        val initial = distance(stopAnimation = true)
        for (delta in listOf(1f, -1f, 0f)) {
            activity.onActivity {
                val pointer = MotionEvent.PointerProperties().apply {
                    id = 0
                    toolType = MotionEvent.TOOL_TYPE_MOUSE
                }
                val coords = MotionEvent.PointerCoords().apply {
                    x = view.width / 2f
                    y = view.height / 2f
                    setAxisValue(MotionEvent.AXIS_VSCROLL, delta)
                }
                val now = SystemClock.uptimeMillis()
                val event = MotionEvent.obtain(now, now, MotionEvent.ACTION_SCROLL, 1,
                    arrayOf(pointer), arrayOf(coords), 0, 0, 1f, 1f, 0, 0, InputDevice.SOURCE_MOUSE, 0)
                try {
                    assertTrue(view.dispatchGenericMotionEvent(event))
                } finally {
                    event.recycle()
                }
            }
            val expected = if (delta > 0) initial / kotlin.math.exp(0.12f) else initial
            assertEquals(expected, distance(), initial * 0.0001f)
        }
    }

    private fun checkBoxCancellation(activity: ActivityScenario<MainActivity>, view: ViewportView) {
        fun selectedAfter(action: () -> Unit): Int {
            val done = CountDownLatch(1)
            var selected = -1
            activity.onActivity {
                action()
                view.queueEvent {
                    selected = NativeEngine.getSummary().selectedCount
                    done.countDown()
                }
            }
            assertTrue(done.await(45, TimeUnit.SECONDS))
            return selected
        }

        fun drag(cancel: Boolean) {
            val original = view.activeTool
            val start = SystemClock.uptimeMillis()
            fun touch(action: Int, t: Long, position: Float) {
                val event = MotionEvent.obtain(start, start + t, action,
                    view.width * position, view.height * position, 0)
                try {
                    assertTrue(view.dispatchTouchEvent(event))
                } finally {
                    event.recycle()
                }
            }
            try {
                view.activeTool = ToolMode.BoxSelect
                touch(MotionEvent.ACTION_DOWN, 0, .01f)
                touch(MotionEvent.ACTION_MOVE, 10, .8f)
                if (cancel) {
                    assertTrue(view.dispatchKeyEvent(KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ESCAPE)))
                    view.dispatchKeyEvent(KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_ESCAPE))
                }
                // A pen can still move before the tip finally leaves the screen.
                touch(MotionEvent.ACTION_MOVE, 20, .9f)
                touch(MotionEvent.ACTION_UP, 30, .99f)
            } finally {
                view.activeTool = original
            }
        }

        assertEquals(0, selectedAfter { view.runOnGLAndRender { NativeEngine.nativeClearSelection() } })
        assertEquals("Escape must discard the drag until lift", 0, selectedAfter { drag(true) })
        assertTrue("The next gesture must still work", selectedAfter { drag(false) } > 0)

        fun pressA(modifiers: Int) = selectedAfter {
            val t = SystemClock.uptimeMillis()
            for (action in listOf(KeyEvent.ACTION_DOWN, KeyEvent.ACTION_UP)) {
                view.dispatchKeyEvent(KeyEvent(t, t, action, KeyEvent.KEYCODE_A, 0, modifiers))
            }
        }
        assertEquals(0, selectedAfter { view.runOnGLAndRender { NativeEngine.nativeClearSelection() } })
        assertEquals("Ctrl+Alt+A must not select all", 0, pressA(KeyEvent.META_CTRL_ON or KeyEvent.META_ALT_ON))
        assertTrue("Ctrl+A must still select all", pressA(KeyEvent.META_CTRL_ON) > 0)
    }

    // Run with a clean emulator and the default project, as in device_gate.sh.
    private fun withViewport(check: (ActivityScenario<MainActivity>, ViewportView) -> Unit) {
        ActivityScenario.launch(MainActivity::class.java).use { activity ->
            var canvas: ViewportView? = null
            val end = SystemClock.elapsedRealtime() + 60000
            while (canvas == null && SystemClock.elapsedRealtime() < end) {
                activity.onActivity { canvas = viewport(it.window.decorView)?.takeIf(View::isShown) }
                if (canvas == null) SystemClock.sleep(100)
            }
            check(activity, requireNotNull(canvas))
        }
    }

    @Test fun mouseNavigationLeavesActiveEditsAlone() {
        withViewport { activity, view ->
            fun camera(): FloatArray {
                var result = floatArrayOf()
                val done = CountDownLatch(1)
                view.queueEvent {
                    result = NativeEngine.nativeGetCameraBasis()
                    done.countDown()
                }
                assertTrue(done.await(45, TimeUnit.SECONDS))
                return result
            }
            val middle = MotionEvent.BUTTON_TERTIARY
            fun drag(button: Int, pan: Boolean = false, stop: Int? = null, preview: Boolean = false) {
                activity.onActivity {
                    val original = view.activeTool
                    val start = SystemClock.uptimeMillis()
                    fun send(action: Int, dx: Float, flags: Int) {
                        val pointer = MotionEvent.PointerProperties().apply {
                            id = 0
                            toolType = MotionEvent.TOOL_TYPE_MOUSE
                        }
                        val coords = MotionEvent.PointerCoords().apply {
                            x = view.width * 0.3f + dx
                            y = view.height * 0.4f
                        }
                        // Releasing Shift during the drag must not turn a pan into an orbit.
                        val meta = if (pan && action == MotionEvent.ACTION_DOWN) KeyEvent.META_SHIFT_ON else 0
                        val e = MotionEvent.obtain(start, start + dx.toLong(), action, 1,
                            arrayOf(pointer), arrayOf(coords), meta, flags, 1f, 1f, 0, 0, InputDevice.SOURCE_MOUSE, 0)
                        try {
                            assertTrue(view.dispatchTouchEvent(e))
                        } finally {
                            e.recycle()
                        }
                    }
                    try {
                        view.activeTool = ToolMode.Move
                        view.modalOpActive = preview
                        send(MotionEvent.ACTION_DOWN, 0f, button)
                        send(MotionEvent.ACTION_MOVE, 60f, button)
                        when (stop) {
                            MotionEvent.ACTION_CANCEL -> send(MotionEvent.ACTION_CANCEL, 60f, 0)
                            KeyEvent.KEYCODE_ESCAPE -> {
                                assertTrue(view.dispatchKeyEvent(KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ESCAPE)))
                                view.dispatchKeyEvent(KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_ESCAPE))
                                send(MotionEvent.ACTION_MOVE, 80f, button)
                                send(MotionEvent.ACTION_UP, 90f, 0)
                            }
                            else -> send(MotionEvent.ACTION_UP, 90f, 0)
                        }
                    } finally {
                        view.modalOpActive = false
                        view.activeTool = original
                    }
                }
            }
            view.queueEvent {
                NativeEngine.nativeZoom(1f) // finish any launch animation
                NativeEngine.nativeStepSelection(1)
            }
            val initial = camera()
            val before = NativeEngine.getSummary()
            assertTrue(before.selectedCount > 0)
            drag(middle)
            val orbit = camera()
            assertEquals("Middle drag must not edit geometry", before.revision, NativeEngine.nativeDocumentRevision())
            assertEquals(initial[0] - .72f, orbit[0], .00001f)
            assertArrayEquals(initial.copyOfRange(1, 7), orbit.copyOfRange(1, 7), .00001f)
            drag(middle, pan = true)
            val pan = camera()
            assertArrayEquals(orbit.copyOfRange(0, 3), pan.copyOfRange(0, 3), .00001f)
            assertTrue((3..5).any { orbit[it] != pan[it] })
            drag(MotionEvent.BUTTON_SECONDARY)
            drag(middle or MotionEvent.BUTTON_PRIMARY)
            assertArrayEquals(pan, camera(), .00001f)
            drag(middle, stop = KeyEvent.KEYCODE_ESCAPE, preview = true)
            val escaped = camera()
            assertEquals(pan[0] - .48f, escaped[0], .00001f)
            drag(middle, stop = MotionEvent.ACTION_CANCEL)
            assertEquals(escaped[0] - .48f, camera()[0], .00001f)
            assertEquals(before.revision, NativeEngine.nativeDocumentRevision())
            assertEquals(before.selectedCount, NativeEngine.getSummary().selectedCount)
            assertEquals(before.canUndo, NativeEngine.getSummary().canUndo)
            drag(MotionEvent.BUTTON_PRIMARY)
            camera()
            assertTrue("Primary mouse still edits", NativeEngine.nativeDocumentRevision() > before.revision)
            assertTrue(NativeEngine.nativeUndo())
            assertEquals(before.totalTriangles, NativeEngine.getSummary().totalTriangles)
        }
    }

    @Test fun keyboardAndAccessibilityExtendMeshSelection() {
        withViewport { activity, view ->
            fun flush() {
                val done = CountDownLatch(1)
                view.queueEvent { view.post { done.countDown() } }
                assertTrue(done.await(45, TimeUnit.SECONDS))
            }
            fun key(code: Int, meta: Int) {
                activity.onActivity {
                    val now = SystemClock.uptimeMillis()
                    view.dispatchKeyEvent(KeyEvent(now, now, KeyEvent.ACTION_DOWN, code, 0, meta))
                    view.dispatchKeyEvent(KeyEvent(now, now, KeyEvent.ACTION_UP, code, 0, meta))
                }
                flush()
            }
            fun action(id: Int, label: Int) {
                activity.onActivity { owner ->
                    val node = view.createAccessibilityNodeInfo()
                    assertTrue(node.actionList.any { it.id == id && it.label == owner.getString(label) })
                    assertTrue(view.performAccessibilityAction(id, null))
                }
                flush()
            }
            fun count(n: Int) {
                assertEquals(n, NativeEngine.getSummary().selectedCount)
                activity.onActivity { owner ->
                    assertTrue(view.contentDescription.contains(owner.getString(R.string.selected_count, n)))
                }
            }
            val originalMode = view.selectMode
            try {
                view.queueEvent {
                    NativeEngine.nativeSetSelectMode(SelectMode.Face.code)
                    NativeEngine.nativeClearSelection()
                }
                flush()
                activity.onActivity { view.selectMode = SelectMode.Face }
                key(KeyEvent.KEYCODE_DPAD_RIGHT, 0)
                val before = NativeEngine.getSummary()
                assertEquals(1, before.selectedCount)
                key(KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.META_SHIFT_ON)
                assertEquals("Shift+Right should retain the first face", 2, NativeEngine.getSummary().selectedCount)
                count(2)
                action(R.id.add_previous_element_action, R.string.add_previous_element)
                count(3)
                action(R.id.add_next_element_action, R.string.add_next_element)
                count(4)
                key(KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.META_SHIFT_LEFT_ON or KeyEvent.META_SHIFT_ON)
                count(5)
                key(KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.META_CTRL_ON or KeyEvent.META_SHIFT_ON)
                assertEquals(5, NativeEngine.getSummary().selectedCount)
                key(KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.META_SHIFT_ON)
                count(6)
                action(R.id.add_next_element_action, R.string.add_next_element)
                count(6)
                assertEquals(before.revision, NativeEngine.nativeDocumentRevision())
                assertEquals(before.canUndo, NativeEngine.getSummary().canUndo)
                key(KeyEvent.KEYCODE_DPAD_LEFT, 0)
                assertEquals(1, NativeEngine.getSummary().selectedCount)
                activity.onActivity {
                    fun unavailable() {
                        val node = view.createAccessibilityNodeInfo()
                        for (id in listOf(R.id.add_next_element_action, R.id.add_previous_element_action)) {
                            assertFalse(node.actionList.any { it.id == id })
                            assertFalse(view.performAccessibilityAction(id, null))
                        }
                    }
                    try {
                        view.modalOpActive = true
                        unavailable()
                        view.modalOpActive = false
                        view.selectMode = SelectMode.Object
                        unavailable()
                    } finally {
                        view.modalOpActive = false
                    }
                }
            } finally {
                activity.onActivity {
                    view.selectMode = originalMode
                    view.runOnGLAndRender { NativeEngine.nativeSetSelectMode(originalMode.code) }
                }
                flush()
            }
        }
    }

    @Test fun namedActionsTraverseViewportAndReportSelection() {
        withViewport { activity, view ->
            fun step(action: Int): String {
                val completed = CountDownLatch(1)
                activity.onActivity {
                    val node = view.createAccessibilityNodeInfo()
                    assertTrue(node.isClickable && node.isScrollable)
                    assertTrue(node.actionList.any { it.id == action && !it.label.isNullOrEmpty() })
                    assertTrue(view.performAccessibilityAction(action, null))
                    view.queueEvent { view.post { completed.countDown() } }
                }
                assertTrue(completed.await(45, TimeUnit.SECONDS))
                var announcement = ""
                activity.onActivity {
                    announcement = view.contentDescription.toString()
                    assertNotEquals(it.getString(R.string.viewport), announcement)
                }
                return announcement
            }
            val next = step(R.id.next_element_action)
            val previous = step(R.id.previous_element_action)
            assertNotEquals(next, previous)
            checkMouseWheel(activity, view)
            activity.onActivity { assertEquals(previous, view.contentDescription.toString()) }

            // Non-step selections use the same mode and can leave an obsolete
            // element number in the live region even after Clear.
            fun checkSelectionChange(change: () -> Unit) {
                val completed = CountDownLatch(1)
                activity.onActivity {
                    view.runOnGLAndRender { change() }
                    view.queueEvent { view.post { completed.countDown() } }
                }
                assertTrue(completed.await(45, TimeUnit.SECONDS))
                activity.onActivity {
                    assertEquals(it.getString(R.string.viewport), view.contentDescription.toString())
                }
            }
            checkBoxCancellation(activity, view)
            step(R.id.next_element_action)
            checkSelectionChange { NativeEngine.nativeClearSelection() }
            step(R.id.next_element_action)
            checkSelectionChange { NativeEngine.nativeSelectAll() }
            step(R.id.previous_element_action)
            activity.onActivity {
                view.modalOpActive = true
                try {
                    assertFalse(view.performAccessibilityAction(R.id.next_element_action, null))
                    val preview = view.createAccessibilityNodeInfo()
                    assertFalse(preview.isClickable)
                    assertFalse(view.performAccessibilityAction(AccessibilityNodeInfo.ACTION_CLICK, null))
                    assertFalse(preview.actionList.any { it.id == R.id.next_element_action })
                    assertTrue(preview.actionList.any { it.id == R.id.cancel_preview_action && !it.label.isNullOrBlank() })
                } finally {
                    view.modalOpActive = false
                }
                assertTrue(view.createAccessibilityNodeInfo().isClickable)
                assertFalse(view.performAccessibilityAction(R.id.cancel_preview_action, null))
            }
        }
    }
}
