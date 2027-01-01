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
        assertEquals(title, N.getSummary().name)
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

    @Test fun pivotSurvivesSaveAndUndo() {
        val file = requireNotNull(repo.createProject("Pivot", 0))
        assertTrue(N.nativeSetPivotPoint(-1.25f, 2f, 3f))
        assertTrue(repo.saveCurrent(file))
        assertTrue(repo.loadProject(file))
        assertEquals(PivotMode.Cursor3D, N.getSummary().pivotMode)
        assertEquals(listOf(-1.25f, 2f, 3f), N.getSummary().pivotCoordinates)
        assertTrue(N.nativeUndo())
        assertEquals(PivotMode.MedianPoint, N.getSummary().pivotMode)
        assertTrue(N.nativeRedo())
        assertEquals(PivotMode.Cursor3D, N.getSummary().pivotMode)
    }

    @Test fun previousGenerationSurvivesDuplicateSave() {
        val file = requireNotNull(repo.createProject("Recover", 0))
        val original = N.getSummary().materials.first().r
        N.nativeUpdateMaterial(0, .123f, .2f, .3f, .4f, .5f)
        repeat(3) { assertTrue(repo.saveCurrent(file)) }
        assertNotNull(repo.recover(file))
        assertEquals(original, N.getSummary().materials.first().r, .001f)
        assertTrue(repo.loadProject(file))
        assertEquals(.123f, N.getSummary().materials.first().r, .001f)
    }

    @Test fun companionImportAndPortableHistory() {
        val folder = File(target.cacheDir, "exports/" + root.name).apply { mkdirs() }
        fun uri(name: String, data: String) = androidx.core.content.FileProvider.getUriForFile(
            target, target.packageName + ".fileprovider", File(folder, name).apply { writeText(data) })
        try {
            val file = requireNotNull(repo.createProject("Portable", 0))
            val obj = uri("sample.obj", "mtllib shade.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl Rouge\nf 1 2 3\n")
            val mtl = uri("shade.mtl", "newmtl Rouge\nKd 1 0 0\n")
            val count = N.getSummary().objects.size
            assertFalse(repo.importSelection(file, listOf(obj)))
            assertEquals(count, N.getSummary().objects.size)
            assertTrue(repo.importSelection(file, listOf(mtl, obj)))
            assertEquals(count + 1, N.getSummary().objects.size)
            assertTrue(N.getSummary().materials.any { it.name == "Rouge" && it.g == 0f })
            assertTrue(repo.saveCurrent(file))
            val backup = uri("portable.tmesh", "")
            assertTrue(repo.writeBackup(file, backup))
            val copy = requireNotNull(repo.restoreBackup(backup))
            assertNotEquals(file, copy.fileName)
            assertTrue(repo.loadProject(copy.fileName))
            assertEquals(count + 1, N.getSummary().objects.size)
            assertTrue(N.nativeUndo())
            assertEquals(count, N.getSummary().objects.size)
            assertTrue(N.nativeRedo())
            assertEquals(count + 1, N.getSummary().objects.size)
        } finally {
            folder.deleteRecursively()
        }
    }

    @Test fun saveDuringPreviewAndExactTransforms() {
        val file = requireNotNull(repo.createProject("Preview", 0))
        N.nativeUpdateMaterial(0, .2f, .2f, .2f, .4f, .5f)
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
