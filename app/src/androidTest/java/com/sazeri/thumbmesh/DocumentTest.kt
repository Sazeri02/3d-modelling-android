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
    private val isolated = object : ContextWrapper(target) {
        override fun getFilesDir() = root
        override fun getCacheDir() = root
    }
    private val repo = ProjectRepository(isolated)

    @org.junit.After fun cleanup() { root.deleteRecursively() }

    @Test fun extendingSelectionWrapsWithoutReplacingOrEditing() {
        N.nativeNewTemplate(0, "Selection")
        val revision = N.nativeDocumentRevision()
        val undo = N.getSummary().canUndo
        for ((mode, size) in listOf(SelectMode.Vertex to 8, SelectMode.Edge to 12, SelectMode.Face to 6)) {
            N.nativeSetSelectMode(mode.code)
            for (delta in listOf(-1, 1)) {
                N.nativeClearSelection()
                for (i in 0 until size) {
                    val index = if (delta == 1) i else size - 1 - i
                    assertArrayEquals(intArrayOf(index, i + 1), N.nativeExtendSelection(delta, mode.code))
                    assertEquals(i + 1, N.getSummary().selectedCount)
                }
                assertArrayEquals(intArrayOf(-1, size), N.nativeExtendSelection(delta, mode.code))
                assertEquals(size, N.getSummary().selectedCount)
                assertEquals(1, N.nativeStepSelection(1))
                assertEquals(1, N.getSummary().selectedCount)
            }
            N.nativeClearSelection()
            assertEquals(0, N.nativeStepSelection(1))
            assertArrayEquals(intArrayOf(size - 1, 2), N.nativeExtendSelection(-1, mode.code))
            assertArrayEquals(intArrayOf(1, 3), N.nativeExtendSelection(1, mode.code))
            assertArrayEquals(intArrayOf(size - 2, 4), N.nativeExtendSelection(-1, mode.code))
            assertEquals(-1, N.nativeExtendSelection(1, SelectMode.Object.code)[0])
            assertEquals(-1, N.nativeExtendSelection(0, mode.code)[0])
            assertEquals(4, N.getSummary().selectedCount)
        }
        assertEquals(revision, N.nativeDocumentRevision())
        assertEquals(undo, N.getSummary().canUndo)
        assertTrue(N.nativeBeginSession(1, 0))
        assertEquals(-1, N.nativeExtendSelection(1, SelectMode.Face.code)[0])
        assertTrue(N.nativeCancelSession())
        assertEquals(4, N.getSummary().selectedCount)
        N.nativeSetSelectMode(SelectMode.Object.code)
        assertEquals(-1, N.nativeExtendSelection(1, SelectMode.Object.code)[0])
    }

    @Test fun confirmedStackTransformsAreOneUndoStepAndRejectStalePlans() {
        val file = requireNotNull(repo.createProject("Stack transform", 0))
        val other = N.nativeAddPrimitive(0)
        N.nativeSelectObject(1)
        assertTrue(N.nativeSetObjectTransform(1, 1f, 2f, 3f, 0f, 0f, 0f, 2f, 1f, 1f))
        val array = N.nativeAddModifier(ModifierType.Array.code)
        val first = requireNotNull(N.getSummary().bakePlan(array))
        fun apply(plan: BakePlan, mode: Int) =
            N.nativeBakeAndTransform(plan.objectId, plan.revision, plan.lastId, mode)
        assertTrue(N.nativeToggleModifier(array, false))
        assertFalse(apply(requireNotNull(N.getSummary().bakePlan(array)), -1))
        assertTrue(N.nativeToggleModifier(array, true))
        val plan = requireNotNull(N.getSummary().bakePlan(array))
        assertFalse(apply(first, -1))
        assertFalse(apply(plan.copy(objectId = other), -1))
        assertFalse(apply(plan, 99))
        assertEquals(plan.revision, N.nativeDocumentRevision())
        val width = N.getSummary().diagnostics.sizeX
        assertEquals(7.6f, width, .00001f)
        assertTrue(apply(plan, -1))
        val frozen = N.getSummary()
        assertEquals(plan.revision + 1, frozen.revision)
        assertEquals("Bake and Freeze", frozen.undoLabel)
        assertTrue(frozen.activeModifiers.isEmpty())
        assertEquals(1f, requireNotNull(frozen.activeObject).scaleX, 0f)
        assertEquals(width, frozen.diagnostics.sizeX, .00001f)
        assertFalse(apply(plan, -1))
        assertTrue(repo.saveCurrent(file))
        assertTrue(repo.loadProject(file))
        assertTrue(N.nativeUndo())
        assertEquals(2f, requireNotNull(N.getSummary().activeObject).scaleX, 0f)
        assertEquals(array, N.getSummary().activeModifiers.single().id)
        assertTrue(N.nativeRedo())
        assertTrue(N.getSummary().activeModifiers.isEmpty())
        assertTrue(N.nativeUndo())
        val last = N.nativeAddModifier(ModifierType.Subdivision.code)
        val both = requireNotNull(N.getSummary().bakePlan(last))
        assertFalse(apply(requireNotNull(N.getSummary().bakePlan(array)), 1))
        assertTrue(apply(both, 1))
        val bottom = N.getSummary()
        assertTrue(bottom.activeModifiers.isEmpty())
        assertEquals("Bake and Set Origin", bottom.undoLabel)
        assertTrue(requireNotNull(bottom.activeObject).posY < 2f)
        assertTrue(N.nativeUndo())
        assertEquals(listOf(array, last), N.getSummary().activeModifiers.map { it.id })
        assertEquals(2f, requireNotNull(N.getSummary().activeObject).posY, 0f)
    }

    @Test fun sharedBudgetSurvivesReopenAndRecoversWithoutLosingTheStack() {
        try {
            N.nativeSetMemoryBudget(32)
            val file = requireNotNull(repo.createProject("Budget", 3))
            val id = N.getSummary().activeObjectId
            val sub = N.nativeAddModifier(ModifierType.Subdivision.code)
            assertTrue(N.nativeUpdateModifierParams(sub, 3, 0, 0f, 0f, 0f, false, false, false))
            val array = N.nativeAddModifier(ModifierType.Array.code)
            assertTrue(array > 0)
            val copy = N.nativeDuplicateObject(id)
            assertTrue(copy > 0)
            assertEquals(32, N.getSummary().stoppedAtBudgetMiB)
            assertTrue(repo.saveCurrent(file))
            assertTrue(repo.loadProject(file))
            assertEquals(32, N.getSummary().stoppedAtBudgetMiB)
            assertTrue(N.nativeDeleteObject(copy))
            N.nativeSelectObject(id)
            val resumed = N.getSummary()
            assertEquals(0, resumed.stoppedAtBudgetMiB)
            assertFalse(resumed.evaluationFailed)
            assertEquals(3, resumed.activeModifiers.size)
            assertEquals(38400, resumed.totalTriangles)
        } finally {
            N.nativeSetMemoryBudget(128)
            N.nativeNewTemplate(0, "Reset")
        }
    }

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

    @Test fun staleCallbacksCannotMutateAnotherDocument() {
        val first = requireNotNull(repo.createProject("A", 0))
        val second = requireNotNull(repo.createProject("B", 0))
        val staged = File(root, "late.obj").apply { writeText("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n") }
        val revision = N.nativeDocumentRevision()
        assertFalse(repo.importInto(first, staged))
        assertFalse(repo.saveCurrent(first))
        assertNull(repo.exportToFile(first, "A", "obj"))
        assertEquals(revision, N.nativeDocumentRevision())
        assertEquals("B", N.getSummary().name)
        val recreated = ProjectRepository(isolated)
        assertTrue(recreated.loadProject(second))
        assertFalse(repo.saveCurrent(second))
        assertFalse(repo.importInto(second, staged))
        assertTrue(recreated.importInto(second, staged))
        assertTrue(recreated.saveCurrent(second))
        assertTrue(recreated.loadProject(first))
        assertEquals(1, N.getSummary().objects.size)
        assertTrue(recreated.loadProject(second))
        assertEquals(2, N.getSummary().objects.size)
    }

    @Test fun refusedEditsDoNotAdvanceHistory() {
        requireNotNull(repo.createProject("Refusal", 0))
        val modifier = N.nativeAddModifier(1)
        assertTrue(modifier > 0)
        assertTrue(N.nativeSetObjectFlags(1, true, true))
        val revision = N.nativeDocumentRevision()
        assertFalse(N.nativeRenameObject(1, "Locked"))
        assertFalse(N.nativeToggleModifier(modifier, false))
        assertFalse(N.nativeRemoveModifier(modifier))
        assertFalse(N.nativeApplyModifier(modifier))
        assertFalse(N.nativeDeleteMaterial(-1))
        assertFalse(N.nativeUpdateMaterial(0, Float.NaN, 0f, 0f, 0f, 0f))
        assertEquals(revision, N.nativeDocumentRevision())
        assertTrue(N.nativeSetObjectFlags(1, true, false))
        assertTrue(N.nativeRenameObject(1, "Unlocked"))
        assertTrue(N.nativeRemoveModifier(modifier))
    }

    @Test fun nestedKeepWorldSurvivesUndoAndReload() {
        val file = requireNotNull(repo.createProject("Hierarchy", 0))
        val rootId = N.getSummary().activeObjectId
        val parent = N.nativeAddPrimitive(0)
        assertTrue(N.nativeSetParent(parent, rootId))
        assertTrue(N.nativeSetObjectTransform(rootId, 3f, 2f, 1f, 0f, 0f, 0f, .01f, .01f, .01f))
        assertTrue(N.nativeSetObjectTransform(parent, 1f, 2f, 3f, 0f, 0f, 0f, .01f, .01f, .01f))
        val child = N.nativeAddPrimitive(0)
        assertTrue(N.nativeSetObjectTransform(child, 4f, 3f, 2f, 0f, 0f, 0f, 1f, 1f, 1f))
        fun checkCube(expectedParent: Int) {
            val scene = N.getSummary()
            assertEquals(expectedParent, scene.objects.single { it.id == child }.parentId)
            val mesh = scene.diagnostics
            assertEquals("Keep-world must preserve cube width", 1f, mesh.sizeX, .00001f)
            assertEquals(1f, mesh.sizeY, .00001f)
            assertEquals(1f, mesh.sizeZ, .00001f)
        }
        assertTrue(N.nativeSetParent(child, parent))
        checkCube(parent)
        assertTrue(N.nativeUndo())
        checkCube(0)
        assertTrue(N.nativeRedo())
        checkCube(parent)
        assertTrue(repo.saveCurrent(file))
        assertTrue(repo.loadProject(file))
        checkCube(parent)
        assertTrue(N.nativeSetParent(child, 0))
        checkCube(0)
        val cube = N.getSummary().objects.single { it.id == child }
        assertEquals(4f, cube.posX, .00001f)
        assertEquals(3f, cube.posY, .00001f)
        assertEquals(2f, cube.posZ, .00001f)
        assertTrue(N.nativeSetObjectTransform(parent, 0f, 0f, 0f, 0f, 45f, 0f, 2f, 1f, 1f))
        val revision = N.nativeDocumentRevision()
        assertFalse(N.nativeSetParent(child, parent))
        assertEquals(revision, N.nativeDocumentRevision())
        checkCube(0)
    }

    @Test fun measuredDimensionsFollowPreviewCancelUndoAndReload() {
        val file = requireNotNull(repo.createProject("Measure", 0))
        val baseline = N.getSummary().diagnostics
        assertEquals(1f, baseline.volume, .001f)
        repeat(3) { assertEquals(baseline, N.getSummary().diagnostics) }
        assertTrue(N.nativeBeginSession(4, 0))
        assertTrue(N.nativeUpdateModalOp(.4f, 0f, 0, false, 0))
        assertEquals(1.4f, N.getSummary().diagnostics.sizeY, .001f)
        assertTrue(N.nativeCancelSession())
        assertEquals(baseline, N.getSummary().diagnostics)
        assertTrue(N.nativeSetObjectTransform(1, 0f, .5f, 0f, 0f, 0f, 0f, 2f, 3f, 4f))
        assertEquals(24f, N.getSummary().diagnostics.volume, .001f)
        assertTrue(N.nativeUndo())
        assertEquals(baseline, N.getSummary().diagnostics)
        assertTrue(N.nativeRedo())
        assertTrue(repo.saveCurrent(file))
        assertTrue(repo.loadProject(file))
        assertEquals(52f, N.getSummary().diagnostics.surfaceArea, .001f)
    }

    @Test fun submillimetreBevelSurvivesReopenAndRefusesInvalidWidths() {
        val file = requireNotNull(repo.createProject("Small bevel", 0))
        val id = N.nativeAddModifier(ModifierType.Bevel.code)
        assertTrue(id > 0)
        fun update(width: Float) = N.nativeUpdateModifierParams(
            id, 1, 0, width, 0.5f, 30f, false, false, false
        )
        val width = requireNotNull("0.3 mm".modelValue(Quantity.Length))
        assertTrue(update(width))
        val revision = N.nativeDocumentRevision()
        assertFalse(update(0f))
        assertFalse(update(0.41f))
        assertEquals(revision, N.nativeDocumentRevision())
        assertTrue(repo.saveCurrent(file))
        assertTrue(repo.loadProject(file))
        val result = N.getSummary()
        assertEquals(0.0003f, result.activeModifiers.single().floatA, 1e-8f)
        assertFalse(result.evaluationFailed)
        assertTrue(result.totalTriangles > 12)
        assertTrue(result.diagnostics.watertight)
    }

    @Test fun reportContainsOnlyReviewedDeviceFieldsAndRequestTotals() {
        val privateName = "Private model name Z880"
        val file = requireNotNull(repo.createProject(privateName, 0))
        val before = Diagnostics.snapshot().lineSequence().associate {
            it.substringBefore('=') to it.substringAfter('=').toLong()
        }
        assertFalse(repo.loadProject("Z880missing.tmesh"))
        assertFalse(repo.saveCurrent("Z880other.tmesh"))
        assertNull(repo.exportToFile("Z880other.tmesh", privateName, "glb"))
        val report = Diagnostics.report(target)
        assertFalse(report.contains(privateName) || report.contains(file) || report.contains("Z880"))
        val lines = report.trimEnd().lines()
        assertEquals("ThumbMesh diagnostics v1", lines.first())
        assertEquals(listOf("build", "android_api", "primary_supported_abi", "page_bytes",
            "memory_class_mib", "scope", "save_requests", "save_failed", "load_requests",
            "load_failed", "export_requests", "export_failed"), lines.drop(1).map { it.substringBefore('=') })
        val fields = lines.drop(1).associate { it.substringBefore('=') to it.substringAfter('=') }
        for ((name, value) in before) assertEquals(value + 1, fields.getValue(name).toLong())
        assertTrue(fields.getValue("page_bytes").toInt() >= 4096)
        val directory = File(target.cacheDir, "exports/" + root.name).apply { mkdirs() }
        try {
            val dest = File(directory, "review.txt").apply { writeText("X".repeat(1024)) }
            val uri = androidx.core.content.FileProvider.getUriForFile(
                target, target.packageName + ".fileprovider", dest)
            // A new request after review must not silently change the report.
            assertTrue(repo.saveCurrent(file))
            assertTrue(Diagnostics.write(target, uri, report))
            assertArrayEquals(report.toByteArray(), dest.readBytes())
            assertFalse(Diagnostics.write(target, android.net.Uri.fromFile(dest), report))
            assertFalse(Diagnostics.write(target, android.net.Uri.parse("content://invalid.thumbmesh.local/test"), report))
        } finally {
            directory.deleteRecursively()
        }
    }

    @Test fun legacyCircularCuttersCanBeDiagnosedAndRepaired() {
        // Two unit cubes, each using the other as a subtraction cutter. The
        // editor rejects creating this link, so load a saved engine fixture.
        val file = File(root, "circular.tmesh")
        val fixture = InstrumentationRegistry.getInstrumentation().context.assets
            .open("circular.tmesh.b64").use { it.readBytes() }
        file.writeBytes(android.util.Base64.decode(fixture, android.util.Base64.DEFAULT))
        assertTrue(N.nativeLoadProject(file.path))
        val stl = File(root, "checked.stl")
        for (id in listOf(1, 2)) {
            N.nativeSelectObject(id)
            val summary = N.getSummary()
            assertEquals(id, summary.circularObjectId)
            val mod = summary.activeModifiers.single()
            assertEquals(BakeBlock.Cycle, summary.bakePlan(mod.id)?.steps?.single()?.blocked)
            assertFalse(requireNotNull(summary.bakePlan(mod.id)).allowed)
            assertFalse(N.nativeApplyModifier(mod.id))
            assertFalse(N.nativeExportSTL(stl.path))
            assertEquals(summary.revision, N.nativeDocumentRevision())
        }
        val back = N.getSummary().activeModifiers.single().id
        assertTrue(N.nativeToggleModifier(back, false))
        assertFalse(N.getSummary().evaluationFailed)
        assertTrue(N.nativeExportSTL(stl.path))
        val revision = N.nativeDocumentRevision()
        assertFalse(N.nativeToggleModifier(back, true))
        assertFalse(N.nativeUpdateModifierParams(back, 1, 1, 0f, 0f, 0f, false, false, false))
        assertEquals(revision, N.nativeDocumentRevision())
        assertTrue(N.nativeUndo())
        assertTrue(N.getSummary().evaluationFailed)
        assertTrue(N.nativeRedo())
        assertTrue(N.nativeSaveProject(file.path))
        assertTrue(N.nativeLoadProject(file.path))
        N.nativeSelectObject(1)
        val repaired = N.getSummary()
        assertEquals(0, repaired.circularObjectId)
        assertFalse(repaired.evaluationFailed)
        val plan = requireNotNull(repaired.bakePlan(repaired.activeModifiers.single().id))
        assertTrue(plan.allowed)
        assertTrue(N.nativeApplyModifier(plan.lastId))
        assertTrue(N.nativeExportSTL(stl.path))
    }

    @Test fun applyPlanMatchesBakedPrefixAndProtectsDisabledSettings() {
        val file = requireNotNull(repo.createProject("Apply range", 0))
        val first = N.nativeAddModifier(ModifierType.Array.code)
        val second = N.nativeAddModifier(ModifierType.Subdivision.code)
        val later = N.nativeAddModifier(ModifierType.Displace.code)
        val plan = requireNotNull(N.getSummary().bakePlan(second))
        assertTrue(plan.allowed)
        assertEquals(listOf(first, second), plan.steps.map { it.modifier.id })
        assertTrue(N.nativeToggleModifier(first, false))
        val blocked = requireNotNull(N.getSummary().bakePlan(second))
        assertNotEquals(plan, blocked)
        assertFalse(blocked.allowed)
        assertEquals(BakeBlock.Disabled, blocked.steps.first().blocked)
        val rev = N.nativeDocumentRevision()
        assertFalse(N.nativeApplyModifier(second))
        assertEquals(rev, N.nativeDocumentRevision())
        assertTrue(N.nativeToggleModifier(first, true))
        assertTrue(N.nativeApplyModifier(second))
        assertEquals(listOf(later), N.getSummary().activeModifiers.map { it.id })
        assertTrue(repo.saveCurrent(file))
        assertTrue(repo.loadProject(file))
        assertTrue(N.nativeUndo())
        assertEquals(listOf(first, second, later), N.getSummary().activeModifiers.map { it.id })
        assertTrue(N.nativeRedo())
        assertEquals(listOf(later), N.getSummary().activeModifiers.map { it.id })
        val missing = N.nativeAddModifier(ModifierType.Boolean.code)
        val unresolved = requireNotNull(N.getSummary().bakePlan(missing))
        assertEquals(BakeBlock.MissingOperand, unresolved.steps.last().blocked)
        assertFalse(unresolved.allowed)
        assertFalse(N.nativeApplyModifier(missing))
        assertEquals(unresolved, N.getSummary().bakePlan(missing))
    }

    @Test fun zeroDistanceCannotCommitOrLeaveCollapsedWalls() {
        requireNotNull(repo.createProject("Extrusion", 0))
        val start = N.nativeDocumentRevision()
        repeat(3) { mode ->
            assertTrue(N.nativeBeginSession(4, 0))
            assertFalse(N.nativeUpdateModalOp(0f, 0f, mode, false, 0))
            assertTrue(N.nativeUpdateModalOp(.25f, 0f, mode, false, 0))
            assertEquals(20, N.getSummary().totalTriangles)
            assertFalse(N.nativeUpdateModalOp(0f, 0f, mode, false, 0))
            assertEquals(12, N.getSummary().totalTriangles)
            assertTrue(N.nativeUpdateModalOp(.1f, 0f, mode, false, 0))
            assertFalse(N.nativeUpdateModalOp(0f, 0f, mode, false, 0))
            assertFalse(N.nativeCommitSession())
            assertEquals(12, N.getSummary().totalTriangles)
            assertEquals(start, N.nativeDocumentRevision())
        }
    }

    @Test fun weldRequiresCurrentPreviewAndExplicitScope() {
        val file = requireNotNull(repo.createProject("Weld", 0))
        val small = N.getSummary().activeObjectId
        assertTrue(N.nativeSetObjectTransform(small, 2f, 0f, 0f, 0f, 0f, 0f, .01f, .01f, .01f))
        N.nativeSetSelectMode(SelectMode.Vertex.code)
        N.nativeClearSelection()
        fun weld(all: Boolean, ticket: Int = 0, distance: Float = .02f): IntArray {
            val scene = N.getSummary()
            return N.nativeWeld(scene.activeObjectId, scene.revision, all, distance, ticket)
        }
        val start = N.nativeDocumentRevision()
        assertEquals(-2, weld(false)[0])
        val blocked = weld(true)
        assertEquals(-4, blocked[0])
        assertEquals(6, blocked[2])
        assertEquals(8, N.getSummary().totalVertices)
        assertEquals(start, N.nativeDocumentRevision())
        val other = N.nativeAddPrimitive(0)
        assertTrue(N.nativeSetObjectTransform(other, 0f, 0f, 0f, 0f, 0f, 0f, 1f, 1f, 1f))
        assertTrue(N.nativeMergeObjects(other, small))
        N.nativeSetSelectMode(SelectMode.Vertex.code)
        N.nativeSelectAll()
        val before = N.nativeDocumentRevision()
        assertEquals(16, N.getSummary().totalVertices)
        val selected = weld(false)
        assertTrue(selected[0] > 0)
        N.nativeClearSelection()
        assertEquals(-1, weld(false, selected[0])[0])
        assertEquals(-3, weld(true, distance = .0001f)[0])
        val preview = weld(true)
        assertTrue(preview[0] > 0)
        assertEquals(listOf(7, 6, 24), preview.slice(1..3))
        assertEquals(8, preview[6])
        assertTrue(preview[7] > preview[8] && preview[8] > 0)
        assertEquals(-1, weld(true, preview[0], .03f)[0])
        assertEquals(before, N.nativeDocumentRevision())
        assertEquals(16, N.getSummary().totalVertices)
        val apply = weld(true, preview[0])
        assertEquals(0, apply[0])
        assertEquals(preview.drop(1), apply.drop(1))
        assertEquals(8, N.getSummary().totalVertices)
        assertEquals(-1, weld(true, preview[0])[0])
        assertTrue(repo.saveCurrent(file))
        assertTrue(repo.loadProject(file))
        assertTrue(N.nativeUndo())
        assertEquals(16, N.getSummary().totalVertices)
        assertTrue(N.nativeRedo())
        assertEquals(8, N.getSummary().totalVertices)
    }

    @Test fun surfaceCheckUsesEvaluatedObjectAndRefusesStaleRequests() {
        val file = requireNotNull(repo.createProject("Check", 0))
        fun report(s: SceneSummary = N.getSummary()) =
            SurfaceReport.parse(N.nativeInspectSurface(s.activeObjectId, s.revision))
        val cube = N.getSummary()
        assertEquals(SurfaceReport(SurfaceStatus.Clear, shells = 1), report(cube))
        assertEquals(cube.revision, N.nativeDocumentRevision())
        assertTrue(N.nativeBeginSession(4, 0))
        assertEquals(SurfaceStatus.Changed, report(cube).status)
        assertTrue(N.nativeCancelSession())
        assertEquals(0, N.nativeRepairMesh())
        assertEquals(cube.revision, N.nativeDocumentRevision())
        val array = N.nativeAddModifier(ModifierType.Array.code)
        assertTrue(array > 0)
        assertEquals(-2, N.nativeRepairMesh())
        assertEquals(SurfaceStatus.Changed, report(cube).status)
        assertEquals(SurfaceReport(SurfaceStatus.Clear, shells = 3), report())
        assertTrue(N.nativeUpdateModifierParams(array, 2, 0, 0.5f, 0f, 0f, false, false, false))
        val overlap = report()
        assertEquals(SurfaceStatus.Contact, overlap.status)
        assertTrue(overlap.first in 1..12 && overlap.second in 1..12 && overlap.first != overlap.second)
        assertTrue(repo.saveCurrent(file))
        assertTrue(repo.loadProject(file))
        assertEquals(SurfaceStatus.Contact, report().status)
        assertTrue(N.nativeUndo())
        assertEquals(SurfaceReport(SurfaceStatus.Clear, shells = 3), report())
        val first = N.getSummary()
        val copy = N.nativeDuplicateObject(first.activeObjectId)
        assertTrue(copy > 0)
        N.nativeSelectObject(copy)
        assertEquals(SurfaceStatus.Changed, report(first.copy(revision = N.nativeDocumentRevision())).status)
        assertTrue(N.nativeSetObjectTransform(copy, 0.5f, 0f, 0f, 0f, 0f, 0f, 1f, 1f, 1f))
        assertTrue(N.nativeMergeObjects(first.activeObjectId, copy))
        val merged = N.getSummary()
        assertEquals(SurfaceStatus.Contact, report(merged).status)
        assertEquals(-1, N.nativeRepairMesh())
        assertFalse(N.nativeRecalculateNormals())
        assertEquals(merged.revision, N.nativeDocumentRevision())
        assertEquals(SurfaceStatus.Contact, report().status)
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

    @Test fun firstSaveKeepsLegacyUndoInTheRecoveredGeneration() {
        // Version 2.0.0 (9bd2027) wrote the default cube and an Array edit in
        // separate scene and history files. Only the first edit needs migration.
        val file = "v2-array.tmesh"
        val assets = InstrumentationRegistry.getInstrumentation().context.assets
        for (name in listOf(file, "$file.hist")) {
            val data = assets.open("$name.b64").use { it.readBytes() }
            repo.projectFile(name).writeBytes(android.util.Base64.decode(data, android.util.Base64.DEFAULT))
        }
        assertTrue(repo.loadProject(file))
        assertFalse(N.getSummary().historyDiscarded)
        assertEquals(36, N.getSummary().totalTriangles)
        assertTrue(N.nativeUndo())
        assertEquals(12, N.getSummary().totalTriangles)
        repeat(2) { assertTrue(repo.saveCurrent(file)) }
        val edited = repo.projectFile(file).readBytes()
        val recovered = requireNotNull(repo.recover(file))
        assertNotEquals(file, recovered)
        assertEquals(36, N.getSummary().totalTriangles)
        assertTrue(N.nativeUndo())
        assertEquals(12, N.getSummary().totalTriangles)
        assertTrue(N.nativeRedo())
        assertEquals(36, N.getSummary().totalTriangles)
        assertArrayEquals(edited, repo.projectFile(file).readBytes())

        // The old sidecar still exists. A second save must preserve the
        // embedded redo cursor of the newer single-file document instead.
        assertTrue(repo.loadProject(file))
        assertEquals(12, N.getSummary().totalTriangles)
        assertTrue(N.nativeRedo())
        assertTrue(repo.saveCurrent(file))
        assertArrayEquals(edited, File(root, "previous/$file").readBytes())
        assertNotNull(repo.recover(file))
        assertEquals(12, N.getSummary().totalTriangles)
        assertTrue(N.nativeRedo())
        assertEquals(36, N.getSummary().totalTriangles)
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
