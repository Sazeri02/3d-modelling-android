package com.sazeri.thumbmesh

import android.opengl.EGL14.*
import android.opengl.EGLConfig
import android.opengl.GLES30.*
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.sazeri.thumbmesh.core.NativeEngine as N
import java.io.File
import java.nio.ByteBuffer
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class GraphicsTest {
    @Test fun templatesInTwoGlContexts() {
        val cache = InstrumentationRegistry.getInstrumentation().targetContext.cacheDir
        val display = eglGetDisplay(EGL_DEFAULT_DISPLAY)
        assertTrue(eglInitialize(display, null, 0, null, 0))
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
                        assertTrue(N.nativeExportGLB(File(cache, "template$i.glb").path))
                    }
                } finally {
                    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT)
                    eglDestroySurface(display, surface)
                    eglDestroyContext(display, context)
                }
            }
        } finally {
            eglTerminate(display)
        }
    }
}
