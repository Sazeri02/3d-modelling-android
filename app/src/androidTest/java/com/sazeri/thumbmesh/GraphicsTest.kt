package com.sazeri.thumbmesh

import android.opengl.EGL14.*
import android.opengl.EGLConfig
import android.opengl.GLES30.*
import android.os.Bundle
import android.util.Base64
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.sazeri.thumbmesh.core.NativeEngine as N
import java.io.File
import java.nio.ByteBuffer
import java.nio.file.Files
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class GraphicsTest {
    @Test fun templatesInTwoGlContexts() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val capture = InstrumentationRegistry.getArguments().getString("captureTemplates") == "true"
        val first = mutableListOf<ByteArray>()
        val display = eglGetDisplay(EGL_DEFAULT_DISPLAY)
        assertTrue(eglInitialize(display, null, 0, null, 0))
        val folder = Files.createTempDirectory(instrumentation.targetContext.cacheDir.toPath(), "glb").toFile()
        try {
            val configs = arrayOfNulls<EGLConfig>(1)
            val spec = intArrayOf(EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, 0x40,
                EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE)
            assertTrue(eglChooseConfig(display, spec, 0, configs, 0, 1, IntArray(1), 0))
            val config = requireNotNull(configs[0])
            repeat(2) { pass ->
                val context = eglCreateContext(display, config, EGL_NO_CONTEXT,
                    intArrayOf(EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE), 0)
                val surface = eglCreatePbufferSurface(display, config,
                    intArrayOf(EGL_WIDTH, 128, EGL_HEIGHT, 192, EGL_NONE), 0)
                try {
                    assertTrue(eglMakeCurrent(display, surface, surface, context))
                    assertTrue(N.nativeInitGL())
                    N.nativeResize(128, 192)
                    N.nativeNewTemplate(0, "Box visibility")
                    N.nativeSetSelectMode(1)
                    fun selectBox(shading: Int): Int {
                        N.nativeSetShadingMode(shading)
                        return N.nativeBoxSelect(-100f, -100f, 228f, 292f, 0)
                    }
                    val visible = selectBox(0)
                    assertTrue("Shaded vertex count $visible", visible in 1..7)
                    assertEquals(8, selectBox(3))
                    assertEquals(8, selectBox(2))
                    assertEquals(visible, selectBox(0))
                    N.nativeSetSelectMode(0)
                    N.nativeSetSnapConfig(false, .25f, 15f)
                    for (projection in 0..1) {
                        assertTrue(N.nativeBeginSession(1, 2))
                        N.nativeUpdateScreenTransform(0f, -12f, 2)
                        assertTrue(N.getSummary().activeObject!!.posY > .5f)
                        N.nativeUpdateScreenTransform(0f, 12f, 2)
                        assertTrue(N.getSummary().activeObject!!.posY < .5f)
                        assertTrue(N.nativeCancelSession())
                        assertTrue(N.nativeBeginSession(3, 2))
                        N.nativeUpdateScreenTransform(0f, -12f, 2)
                        assertTrue(N.getSummary().activeObject!!.scaleY > 1f)
                        assertTrue(N.nativeCancelSession())
                        N.nativeToggleOrtho()
                    }
                    N.nativeSetSnapConfig(true, .25f, 15f)
                    N.nativeSetMoveSnap(1)
                    assertTrue(N.nativeSetObjectTransform(1, .13f,.5f,0f, 0f,0f,0f, 1f,1f,1f))
                    assertTrue(N.nativeBeginSession(1, 1))
                    assertTrue(N.nativeUpdateScreenTransform(12f, 0f, 1).endsWith(" grid"))
                    val x = N.getSummary().activeObject!!.posX
                    assertEquals(kotlin.math.round(x * 4), x * 4, .0001f)
                    assertTrue(N.nativeCancelSession())
                    N.nativeSetMoveSnap(0)
                    for (i in 0..3) {
                        N.nativeNewTemplate(i, "Template $i 🐧")
                        N.nativeFrameActive()
                        N.nativeRender()
                        val pixels = ByteBuffer.allocateDirect(128 * 192 * 4)
                        glReadPixels(0, 0, 128, 192, GL_RGBA, GL_UNSIGNED_BYTE, pixels)
                        assertEquals(GL_NO_ERROR, glGetError())
                        val colors = pixels.asIntBuffer()
                        assertTrue("Uniform frame $i on pass $pass",
                            (1 until colors.limit()).any { colors.get(it) != colors.get(0) })
                        val output = File(folder, "pass$pass-template$i.glb")
                        assertTrue(N.nativeExportGLB(output.path))
                        assertTrue("Unexpected fixture size", output.length() in 1L..65_536L)
                        val bytes = output.readBytes()
                        if (pass == 0) first.add(bytes)
                        else assertArrayEquals("Template $i changed after GL recreation", first[i], bytes)
                    }
                } finally {
                    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT)
                    eglDestroySurface(display, surface)
                    eglDestroyContext(display, context)
                }
            }
            if (capture) {
                // Only the four generated fixtures. The optimized app has no run-as access.
                val results = Bundle()
                first.forEachIndexed { index, bytes ->
                    results.putString("thumbmesh_glb_$index", Base64.encodeToString(bytes, Base64.NO_WRAP))
                }
                instrumentation.addResults(results)
            }
        } finally {
            folder.deleteRecursively()
            eglTerminate(display)
        }
    }
}
