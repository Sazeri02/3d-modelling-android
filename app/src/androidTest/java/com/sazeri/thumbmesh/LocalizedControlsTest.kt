package com.sazeri.thumbmesh

import android.content.res.Configuration
import android.graphics.Rect
import android.os.SystemClock
import android.view.accessibility.AccessibilityNodeInfo
import androidx.activity.compose.setContent
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.sazeri.thumbmesh.core.*
import com.sazeri.thumbmesh.ui.components.BakeDialog
import com.sazeri.thumbmesh.ui.components.StackTransform
import com.sazeri.thumbmesh.ui.components.MaterialSheet
import com.sazeri.thumbmesh.ui.components.MeshToolsSheet
import com.sazeri.thumbmesh.ui.components.NumericPill
import com.sazeri.thumbmesh.ui.theme.StudioColors
import com.sazeri.thumbmesh.ui.theme.ThumbMeshTheme
import java.util.Locale
import java.util.concurrent.atomic.AtomicInteger
import java.util.concurrent.atomic.AtomicReference
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class LocalizedControlsTest {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val automation by lazy { instrumentation.uiAutomation }

    private fun find(node: AccessibilityNodeInfo?, matches: (AccessibilityNodeInfo) -> Boolean): AccessibilityNodeInfo? {
        if (node == null) return null
        if (node.isVisibleToUser && matches(node)) {
            return node
        }
        for (index in 0 until node.childCount) find(node.getChild(index), matches)?.let { return it }
        return null
    }

    private fun waitFor(message: String, condition: () -> Boolean) {
        val deadline = SystemClock.elapsedRealtime() + 30000
        while (!condition()) {
            if (SystemClock.elapsedRealtime() >= deadline) fail(message)
            SystemClock.sleep(250)
        }
    }

    private fun node(label: String): AccessibilityNodeInfo {
        var result: AccessibilityNodeInfo? = null
        waitFor("Missing accessible control $label") {
            result = find(automation.rootInActiveWindow) {
                it.text?.toString() == label || it.contentDescription?.toString() == label
            }
            result != null
        }
        return requireNotNull(result)
    }

    private fun capture(name: String) {
        if (InstrumentationRegistry.getArguments().getString("captureControls") != "true") return
        val cache = instrumentation.targetContext.cacheDir
        val tree = StringBuilder()
        fun visit(item: AccessibilityNodeInfo?, depth: Int) {
            if (item == null) return
            tree.appendLine(" ".repeat(depth) + "${item.text} ${item.contentDescription} ${item.className} ${bounds(item)} ${item.isClickable} ${item.isEnabled} ${item.rangeInfo}")
            for (i in 0 until item.childCount) visit(item.getChild(i), depth + 1)
        }
        visit(automation.rootInActiveWindow, 0)
        java.io.File(cache, "$name.txt").writeText(tree.toString())
        java.io.File(cache, "$name.png").outputStream().use {
            automation.takeScreenshot().compress(android.graphics.Bitmap.CompressFormat.PNG, 100, it)
        }
    }

    private fun bounds(node: AccessibilityNodeInfo) = Rect().also { node.getBoundsInScreen(it) }

    @Test fun stackConfirmationListsTheStepsAndBlocksDisabledModifiers() {
        val context = instrumentation.targetContext
        val applied = AtomicInteger(0)
        val cancelled = AtomicInteger(0)
        ActivityScenario.launch(MainActivity::class.java).use { activity ->
            activity.onActivity { a ->
                a.setContent {
                    ThumbMeshTheme {
                        var enabled by remember { mutableStateOf(false) }
                        val mod = ModifierDto(2, ModifierType.Array, enabled, 3, 0, 1.4f, 0f)
                        val plan = requireNotNull(SceneSummary(activeObjectId = 1, activeModifiers = listOf(mod)).bakePlan(2))
                        BakeDialog(plan, dismiss = { cancelled.incrementAndGet(); enabled = true },
                            transform = StackTransform.Freeze, objectName = "Assembly") { applied.incrementAndGet() }
                    }
                }
            }
            fun action(resource: Int): AccessibilityNodeInfo {
                var button = node(context.getString(resource))
                while (!button.isClickable) button = requireNotNull(button.parent)
                return button
            }
            node(context.getString(R.string.bake_freeze))
            val array = context.getString(R.string.mod_array)
            node(context.getString(R.string.bake_step, 1, context.getString(R.string.bake_disabled, array)))
            assertFalse(action(R.string.apply).isEnabled)
            capture("stack-blocked")
            assertTrue(action(R.string.cancel).performAction(AccessibilityNodeInfo.ACTION_CLICK))
            node(context.getString(R.string.bake_step, 1, array))
            node(context.getString(R.string.bake_all, "Assembly"))
            assertEquals(1, cancelled.get())
            assertEquals(0, applied.get())
            capture("stack-ready")
            val button = action(R.string.apply)
            assertTrue(button.isEnabled && button.performAction(AccessibilityNodeInfo.ACTION_CLICK))
            waitFor("Apply callback was not invoked") { applied.get() == 1 }
        }
    }

    @Test fun reopeningExactInputDiscardsCancelledDraft() {
        val context = instrumentation.targetContext
        val committed = AtomicReference<Float?>(null)
        ActivityScenario.launch(MainActivity::class.java).use { activity ->
            activity.onActivity { a ->
                a.setContent {
                    ThumbMeshTheme {
                        Box(Modifier.fillMaxSize().background(StudioColors.BgDeep).systemBarsPadding()) {
                            NumericPill(
                                "Draft", "0.01 m", Quantity.Length,
                                modalOp = ModalOpState(ModalOpKind.Bevel, .01f, .5f, 2, false),
                                onScrubStart = {}, onScrubDelta = {}, onCommitExact = { committed.set(it) }
                            )
                        }
                    }
                }
            }

            fun field(): AccessibilityNodeInfo {
                var result: AccessibilityNodeInfo? = null
                waitFor("Missing exact input") {
                    result = find(automation.rootInActiveWindow) { it.isEditable }
                    result != null
                }
                return requireNotNull(result)
            }
            fun type(text: String) {
                val args = android.os.Bundle().apply {
                    putCharSequence(AccessibilityNodeInfo.ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE, text)
                }
                assertTrue(field().performAction(AccessibilityNodeInfo.ACTION_SET_TEXT, args))
                waitFor("Input did not change") {
                    find(automation.rootInActiveWindow) { it.isEditable && it.text?.contains(text) == true } != null
                }
            }
            fun dialogAction(resource: Int) {
                var action = node(context.getString(resource))
                // Material TextButton exposes its text below the action node.
                while (!action.isClickable) action = requireNotNull(action.parent)
                assertTrue(action.isEnabled && action.performAction(AccessibilityNodeInfo.ACTION_CLICK))
            }
            fun firstOpen(): Rect {
                var pill: AccessibilityNodeInfo? = null
                waitFor("Missing exact value button") {
                    pill = find(automation.rootInActiveWindow) {
                        it.isClickable && it.contentDescription?.contains("Draft") == true
                    }
                    pill != null
                }
                val button = requireNotNull(pill)
                val area = bounds(button)
                assertTrue(button.performAction(AccessibilityNodeInfo.ACTION_CLICK))
                assertEquals("0.01", field().text.toString().numberFromReadout())
                return area
            }
            waitFor("Waiting for value") { find(automation.rootInActiveWindow) { it.contentDescription?.contains("Draft") == true } != null }
            capture("readout")
            val area = firstOpen()
            capture("draft")
            type("0.25")
            dialogAction(R.string.cancel)
            // The active accessibility root may be null during a window transition.
            // Wait for the editor to leave and the event stream to settle. A fresh
            // editor with the original value below verifies dismissal and reopening.
            waitFor("Draft still visible") {
                find(automation.rootInActiveWindow) { it.isEditable } == null
            }
            automation.waitForIdle(350, 15000)
            assertNull(committed.get())
            // Inject a touch event on the same readout after the accessibility dismissal.
            instrumentation.waitForIdleSync()
            capture("cancelled")
            val down = SystemClock.uptimeMillis()
            for (action in listOf(android.view.MotionEvent.ACTION_DOWN, android.view.MotionEvent.ACTION_UP)) {
                val event = android.view.MotionEvent.obtain(down, SystemClock.uptimeMillis(), action,
                    area.exactCenterX(), area.exactCenterY(), 0)
                try {
                    event.source = android.view.InputDevice.SOURCE_TOUCHSCREEN
                    instrumentation.sendPointerSync(event)
                } finally {
                    event.recycle()
                }
            }
            assertEquals("0.01", field().text.toString().numberFromReadout())
            type("٢٥ مم")
            dialogAction(R.string.apply)
            waitFor("Expected 25 mm") { committed.get() == .025f }
        }
    }

    @Test fun arabicCommandsHaveSeparateTargetsAtDoubleFontScale() {
        val clicked = AtomicReference("")
        val segments = AtomicInteger(0)
        val density = instrumentation.targetContext.resources.displayMetrics.density
        fun target(label: String): AccessibilityNodeInfo {
            val item = node(label)
            assertTrue("$label $item", item.isClickable && item.isEnabled)
            val rect = bounds(item)
            assertTrue("$label $rect", minOf(rect.height(), rect.width()) >= 48 * density - 1)
            return item
        }
        ActivityScenario.launch(MainActivity::class.java).use { activity ->
            fun render(content: @Composable () -> Unit) {
                activity.onActivity { a ->
                    val config = Configuration(a.resources.configuration).apply {
                        setLocale(Locale.forLanguageTag("ar-EG"))
                        fontScale = 2f
                    }
                    val rtl = a.createConfigurationContext(config)
                    a.setContent {
                        CompositionLocalProvider(
                            LocalContext provides rtl, LocalConfiguration provides config,
                            LocalDensity provides Density(density, 2f), LocalLayoutDirection provides LayoutDirection.Rtl
                        ) {
                            ThumbMeshTheme {
                                Column(Modifier.fillMaxSize().background(StudioColors.BgDeep).systemBarsPadding()) {
                                    Box(Modifier.widthIn(max = 320.dp)) { content() }
                                }
                            }
                        }
                    }
                }
            }

            render { MeshToolsSheet(onAction = { clicked.set(it) }, onDismiss = {}) }
            node("جسر")
            capture("mesh")
            val bridge = target("جسر")
            assertTrue(bridge.performAction(AccessibilityNodeInfo.ACTION_CLICK))
            waitFor("Arabic bridge action") { clicked.get() == "bridge" }

            render {
                var preview by remember { mutableStateOf(ModalOpState(ModalOpKind.Bevel, .01f, .5f, 2, false)) }
                NumericPill(
                    stringResource(R.string.bevel), "٠٫٠١ م", Quantity.Length, modalOp = preview,
                    onScrubStart = {}, onScrubDelta = {}, onCommitExact = {},
                    onUpdateModalParam = { preview = it; segments.set(it.intParam) },
                    onConfirmModal = { clicked.set("confirm") }, onCancelModal = { clicked.set("cancel") }
                )
            }
            node("تأكيد")
            capture("preview")
            val cancel = target("إلغاء")
            val confirm = target("تأكيد")
            assertFalse(Rect.intersects(bounds(cancel), bounds(confirm)))
            assertTrue(bounds(cancel).left > bounds(confirm).left)
            val more = target("زيادة المقاطع")
            val less = target("تقليل المقاطع")
            assertFalse(Rect.intersects(bounds(more), bounds(less)))
            assertTrue(more.performAction(AccessibilityNodeInfo.ACTION_CLICK))
            waitFor("Increase bevel segments") { segments.get() == 3 }
            assertTrue(target("إلغاء").performAction(AccessibilityNodeInfo.ACTION_CLICK))
            waitFor("Cancel bevel") { clicked.get() == "cancel" }
            assertTrue(target("تأكيد").performAction(AccessibilityNodeInfo.ACTION_CLICK))
            waitFor("Confirm bevel") { clicked.get() == "confirm" }

            render {
                MaterialSheet(
                    listOf(MaterialDto(0, "خامة", .2f, .5f, .6f, 0f, .3f)), {},
                    { _, r, g, b, _, _ ->
                        if (r == .86f && g == .88f && b == .92f) clicked.set("white")
                        if (r == .75f && g == .5f && b == .6f) clicked.set("slider")
                    },
                    { _, _, _, _, _, _ -> }, {}, {}
                )
            }
            node("طين أبيض")
            capture("material")
            val white = target("طين أبيض")
            assertFalse(Rect.intersects(bounds(white), bounds(target("أسود بركاني"))))
            val red = node("أحمر")
            assertNotNull(red.rangeInfo)
            assertTrue("Slider bounds ${bounds(red)}", bounds(red).height() >= 48 * density - 1)
            val progress = android.os.Bundle().apply {
                putFloat(AccessibilityNodeInfo.ACTION_ARGUMENT_PROGRESS_VALUE, .75f)
            }
            assertTrue(red.performAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_SET_PROGRESS.id, progress))
            waitFor("Change red channel") { clicked.get() == "slider" }
            assertTrue(white.performAction(AccessibilityNodeInfo.ACTION_CLICK))
            waitFor("Preset color") { clicked.get() == "white" }
        }
    }
}
