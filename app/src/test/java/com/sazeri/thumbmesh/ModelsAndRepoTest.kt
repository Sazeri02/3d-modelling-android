package com.sazeri.thumbmesh

import com.sazeri.thumbmesh.core.AxisLock
import com.sazeri.thumbmesh.core.CameraBasis
import com.sazeri.thumbmesh.core.ModifierType
import com.sazeri.thumbmesh.core.PivotMode
import com.sazeri.thumbmesh.core.ProjectRepository
import com.sazeri.thumbmesh.core.SceneSummary
import com.sazeri.thumbmesh.core.SelectMode
import com.sazeri.thumbmesh.core.ShadingMode
import com.sazeri.thumbmesh.core.TransformOrientation
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class ModelsAndRepoTest {

    @Test
    fun sceneSummaryParsesV2HeaderDiagnosticsObjectsModifiersAndMaterials() {
        val raw = """
            HEADER|Sci-Fi Crate|2|3|128|68|1|0|Extrude||1|2|1|4
            DIAG|1|1|48|0|0|12.50|3.25
            OBJ|1|Hero Cube|1|0|6|8|0|0|0.0|0.5|0.0|0|0|0|1|1|1|0|42.0
            OBJ|2|Bracket|1|1|12|14|2|1|1.2|0.5|-0.3|15|45|0|1.5|1.0|1.0|1|35.0
            MOD|5|0|1|1|0|0|0|0|1|0|0
            MOD|6|5|1|0|0|0.12|-1.0|0|1|0|0
            MAT|0|Studio Clay|0.78|0.81|0.86|0.08|0.45
        """.trimIndent()

        val s = SceneSummary.parse(raw)
        assertEquals("Sci-Fi Crate", s.name)
        assertEquals(2, s.activeObjectId)
        assertEquals(SelectMode.Face, s.selectMode)
        assertEquals(128, s.totalTriangles)
        assertEquals(68, s.totalVertices)
        assertTrue(s.canUndo)
        assertFalse(s.canRedo)
        assertEquals("Extrude", s.undoLabel)
        assertTrue(s.orthographic)
        assertEquals(PivotMode.WorldOrigin, s.pivotMode)
        assertEquals(TransformOrientation.Local, s.orientation)
        assertEquals(4, s.selectedCount)
        assertTrue(s.diagnostics.watertight)
        assertEquals(48, s.diagnostics.quads)
        assertEquals(12.5f, s.diagnostics.surfaceArea, 0.01f)
        assertEquals(2, s.objects.size)
        assertEquals(1, s.objects[1].parentId)
        assertTrue(s.objects[1].smoothShading)
        assertEquals(35f, s.objects[1].autoSmoothAngleDeg, 0.01f)
        assertEquals(2, s.activeModifiers.size)
        assertEquals(ModifierType.Mirror, s.activeModifiers[0].type)
        assertTrue(s.activeModifiers[0].flagA)
        assertEquals(ModifierType.Solidify, s.activeModifiers[1].type)
        assertEquals(0.12f, s.activeModifiers[1].floatA, 0.001f)
        assertEquals(1, s.materials.size)
    }

    @Test
    fun sceneSummaryRemainsBackwardCompatibleWithV1Format() {
        val rawV1 = """
            HEADER|Old Project|1|3|12|8|0|0
            OBJ|1|Cube|1|0|6|8|1
            MOD|3|4|1|2|0|0|0|0|0|0
            MAT|0|Default|0.78|0.80|0.85|0.08|0.45
        """.trimIndent()
        val s = SceneSummary.parse(rawV1)
        assertEquals("Old Project", s.name)
        assertEquals(ModifierType.Subdivision, s.activeModifiers[0].type)
        assertEquals(2, s.activeModifiers[0].intA)
    }

    @Test
    fun cameraBasisAndEnumCyclingWorkCleanly() {
        val basis = CameraBasis.fromFloatArray(
            floatArrayOf(0.5f, 0.3f, 4.0f, 0f, 0.5f, 0f, 1f, 1f, 0f, 0f, 0f, 1f, 0f, 0f, 0f, -1f)
        )
        assertTrue(basis.isOrtho)
        assertEquals(0.5f, basis.yawRad, 0.001f)
        assertEquals(AxisLock.XY, AxisLock.Z.next())
        assertEquals(ShadingMode.MatCap, ShadingMode.PBR.next())
    }

    @Test
    fun sanitizeFileNameStripsUnsafeCharacters() {
        assertEquals("My_Cool_Prop", ProjectRepository.sanitizeFileName("My Cool/Prop!@#"))
    }
}
