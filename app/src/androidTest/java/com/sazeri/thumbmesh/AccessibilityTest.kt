package com.sazeri.thumbmesh

import android.content.res.Configuration
import android.os.SystemClock
import android.view.View
import android.view.ViewGroup
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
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

    // Run with a clean emulator and the default project, as in device_gate.sh.
    @Test fun namedActionsTraverseViewportAndReportSelection() {
        ActivityScenario.launch(MainActivity::class.java).use { activity ->
            var canvas: ViewportView? = null
            val end = SystemClock.elapsedRealtime() + 60000
            while (canvas == null && SystemClock.elapsedRealtime() < end) {
                activity.onActivity { canvas = viewport(it.window.decorView)?.takeIf(View::isShown) }
                if (canvas == null) SystemClock.sleep(100)
            }
            val view = requireNotNull(canvas)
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
            activity.onActivity {
                view.modalOpActive = true
                try {
                    assertFalse(view.performAccessibilityAction(R.id.next_element_action, null))
                    assertFalse(view.createAccessibilityNodeInfo().actionList.any { it.id == R.id.next_element_action })
                } finally {
                    view.modalOpActive = false
                }
            }
        }
    }
}
