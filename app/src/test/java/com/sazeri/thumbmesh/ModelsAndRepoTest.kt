package com.sazeri.thumbmesh

import com.sazeri.thumbmesh.core.ModifierType
import com.sazeri.thumbmesh.core.ProjectRepository
import com.sazeri.thumbmesh.core.SceneSummary
import com.sazeri.thumbmesh.core.SelectMode
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class ModelsAndRepoTest {

    @Test
    fun sceneSummaryParsesHeaderObjectsModifiersAndMaterials() {
        val raw = """
            HEADER|Sci-Fi Crate|2|3|128|68|1|0
            OBJ|1|Hero Cube|1|0|6|8|0
            OBJ|2|Bracket|1|1|12|14|2
            MOD|5|0|1|0|0|0|0|1|0|0
            MOD|6|4|0|2|0|0|0|0|0|0
            MAT|0|Studio Clay|0.78|0.81|0.86|0.08|0.45
        """.trimIndent()

        val s = SceneSummary.parse(raw)
        assertEquals("Sci-Fi Crate", s.name)
        assertEquals(2, s.activeObjectId)
        assertEquals(SelectMode.Face, s.selectMode)
        assertEquals(128, s.totalTriangles)
        assertEquals(68, s.totalVertices)
        assertTrue(s.canUndo)
        assertEquals(false, s.canRedo)
        assertEquals(2, s.objects.size)
        assertEquals(2, s.activeModifiers.size)
        assertEquals(ModifierType.Mirror, s.activeModifiers[0].type)
        assertTrue(s.activeModifiers[0].flagA)
        assertEquals(ModifierType.Subdivision, s.activeModifiers[1].type)
        assertEquals(2, s.activeModifiers[1].intA)
        assertEquals(1, s.materials.size)
    }

    @Test
    fun sanitizeFileNameStripsUnsafeCharacters() {
        assertEquals("My_Cool_Prop", ProjectRepository.sanitizeFileName("My Cool/Prop!@#"))
    }
}
