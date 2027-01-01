package com.sazeri.thumbmesh

import android.content.ContextWrapper
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.sazeri.thumbmesh.core.*
import com.sazeri.thumbmesh.core.NativeEngine as N
import java.io.File
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class DocumentTest {
    private val target = InstrumentationRegistry.getInstrumentation().targetContext
    private val root = File(target.cacheDir, java.util.UUID.randomUUID().toString()).apply { mkdirs() }
    private val repo = ProjectRepository(object : ContextWrapper(target) {
        override fun getFilesDir() = root
        override fun getCacheDir() = root
    })

    @org.junit.After fun cleanup() { root.deleteRecursively() }

    @Test fun longUnicodeNamesAndRecovery() {
        val title = "雪".repeat(55) + "|🐧"
        val first = requireNotNull(repo.createProject(title, 0))
        val second = requireNotNull(repo.createProject(title, 0))
        assertNotEquals(first, second)
        assertEquals(2, repo.listProjects().count { it.title == title })
        assertFalse(repo.saveCurrent(first))
        assertTrue(repo.loadProject(first))
        val before = N.getSummary().revision
        N.nativeUpdateMaterial(0, .1f, .2f, .3f, .4f, .5f)
        assertTrue(N.getSummary().revision > before)
        assertTrue(repo.saveCurrent(first))
        assertTrue(repo.loadProject(first))
        assertEquals(.1f, N.getSummary().materials.first().r, .001f)
        assertTrue(N.nativeUndo())
        assertTrue(N.nativeRedo())
        assertEquals(.1f, N.getSummary().materials.first().r, .001f)
        val corrupted = repo.projectFile(second)
        corrupted.writeText("broken")
        assertFalse(repo.loadProject(second))
        assertFalse(repo.saveCurrent(second))
        assertEquals("broken", corrupted.readText())
        assertTrue(repo.deleteProject(first))
        assertFalse(repo.saveCurrent(first))
        assertFalse(repo.projectFile(first).exists())
        assertTrue(repo.restoreLastDeleted())
        assertTrue(repo.loadProject(first))
        val copy = requireNotNull(repo.duplicateProject(first))
        assertTrue(repo.renameProject(copy.fileName, "New title") != null)
        assertTrue(repo.loadProject(copy.fileName))
        assertEquals("New title", N.getSummary().name)
    }

    @Test fun saveDuringPreviewAndExactTransforms() {
        val file = requireNotNull(repo.createProject("Preview", 0))
        assertTrue(N.nativeBeginSession(4,0))
        assertTrue(N.nativeUpdateModalOp(.4f, 0f, 0, false, 0))
        assertEquals(10, N.getSummary().activeObject?.faces)
        assertEquals(0, N.nativeAddModifier(1))
        assertTrue(repo.saveCurrent(file))
        assertTrue(N.nativeCancelSession())
        assertTrue(repo.loadProject(file))
        assertEquals(6, N.getSummary().activeObject?.faces)
        N.nativeSetSelectMode(0)
        assertTrue(N.nativeTransformDelta(3, 0, 2f, 0f, 0f))
        assertEquals(2f, N.getSummary().activeObject!!.scaleX, .0001f)
        assertTrue(N.nativeTransformDelta(1, 6, 0f, 2f, 2f))
        val obj = N.getSummary().activeObject!!
        assertEquals(2f, obj.posZ, .0001f)
        assertEquals(2.5f, obj.posY, .0001f)
        assertFalse(N.nativeBeginSession(4,0))
        N.nativeSetObjectFlags(obj.id, true, true)
        assertFalse(N.nativeDeleteObject(obj.id))
        assertEquals(0, N.nativeAddModifier(1))
    }
}
