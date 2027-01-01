package com.sazeri.thumbmesh.core

enum class SelectMode(val code: Int, val label: String) {
    Object(0, "Obj"),
    Vertex(1, "Vert"),
    Edge(2, "Edge"),
    Face(3, "Face");

    companion object {
        fun fromCode(code: Int): SelectMode = entries.firstOrNull { it.code == code } ?: Face
    }
}

enum class ToolMode(val code: Int, val label: String, val isTransform: Boolean = false) {
    Select(0, "Select", false),
    Move(1, "Move", true),
    Rotate(2, "Rotate", true),
    Scale(3, "Scale", true),
    Extrude(4, "Extrude", false),
    Inset(5, "Inset", false),
    Bevel(6, "Bevel", false),
    LoopCut(7, "Loop Cut", false)
}

enum class AxisLock(val code: Int, val label: String) {
    Free(0, "Free"),
    X(1, "X"),
    Y(2, "Y"),
    Z(3, "Z");

    fun next(): AxisLock = when (this) {
        Free -> X
        X -> Y
        Y -> Z
        Z -> Free
    }
}

enum class ShadingMode(val code: Int, val label: String) {
    PBR(0, "PBR"),
    MatCap(1, "Clay"),
    Wireframe(2, "Wire"),
    XRay(3, "X-Ray");

    fun next(): ShadingMode = entries[(ordinal + 1) % entries.size]
}

enum class PrimitiveType(val code: Int, val label: String) {
    Cube(0, "Cube"),
    Plane(1, "Plane"),
    Sphere(2, "Sphere"),
    Cylinder(3, "Cylinder"),
    Cone(4, "Cone"),
    Torus(5, "Torus"),
    Prism(6, "Prism")
}

enum class ModifierType(val code: Int, val label: String) {
    Mirror(0, "Mirror"),
    Array(1, "Array"),
    Bevel(2, "Bevel"),
    Boolean(3, "Boolean"),
    Subdivision(4, "Sub-D");

    companion object {
        fun fromCode(code: Int): ModifierType = entries.firstOrNull { it.code == code } ?: Mirror
    }
}

data class SceneObjectDto(
    val id: Int,
    val name: String,
    val visible: Boolean,
    val locked: Boolean,
    val faces: Int,
    val vertices: Int,
    val modifierCount: Int
)

data class ModifierDto(
    val id: Int,
    val type: ModifierType,
    val enabled: Boolean,
    val intA: Int,
    val intB: Int,
    val floatA: Float,
    val floatB: Float,
    val flagA: Boolean,
    val flagB: Boolean,
    val flagC: Boolean
)

data class MaterialDto(
    val index: Int,
    val name: String,
    val r: Float,
    val g: Float,
    val b: Float,
    val metallic: Float,
    val roughness: Float
)

data class SceneSummary(
    val name: String = "Untitled Project",
    val activeObjectId: Int = 0,
    val selectMode: SelectMode = SelectMode.Face,
    val totalTriangles: Int = 0,
    val totalVertices: Int = 0,
    val canUndo: Boolean = false,
    val canRedo: Boolean = false,
    val objects: List<SceneObjectDto> = emptyList(),
    val activeModifiers: List<ModifierDto> = emptyList(),
    val materials: List<MaterialDto> = emptyList()
) {
    companion object {
        fun parse(raw: String): SceneSummary {
            var name = "Untitled"
            var activeId = 0
            var selMode = SelectMode.Face
            var tris = 0
            var verts = 0
            var canUndo = false
            var canRedo = false
            val objects = mutableListOf<SceneObjectDto>()
            val mods = mutableListOf<ModifierDto>()
            val mats = mutableListOf<MaterialDto>()

            for (line in raw.lineSequence()) {
                if (line.isBlank()) continue
                val p = line.split('|')
                when (p.firstOrNull()) {
                    "HEADER" -> if (p.size >= 8) {
                        name = p[1]
                        activeId = p[2].toIntOrNull() ?: 0
                        selMode = SelectMode.fromCode(p[3].toIntOrNull() ?: 3)
                        tris = p[4].toIntOrNull() ?: 0
                        verts = p[5].toIntOrNull() ?: 0
                        canUndo = p[6] == "1"
                        canRedo = p[7] == "1"
                    }
                    "OBJ" -> if (p.size >= 8) {
                        objects.add(
                            SceneObjectDto(
                                id = p[1].toIntOrNull() ?: 0,
                                name = p[2],
                                visible = p[3] == "1",
                                locked = p[4] == "1",
                                faces = p[5].toIntOrNull() ?: 0,
                                vertices = p[6].toIntOrNull() ?: 0,
                                modifierCount = p[7].toIntOrNull() ?: 0
                            )
                        )
                    }
                    "MOD" -> if (p.size >= 11) {
                        mods.add(
                            ModifierDto(
                                id = p[1].toIntOrNull() ?: 0,
                                type = ModifierType.fromCode(p[2].toIntOrNull() ?: 0),
                                enabled = p[3] == "1",
                                intA = p[4].toIntOrNull() ?: 0,
                                intB = p[5].toIntOrNull() ?: 0,
                                floatA = p[6].toFloatOrNull() ?: 0f,
                                floatB = p[7].toFloatOrNull() ?: 0f,
                                flagA = p[8] == "1",
                                flagB = p[9] == "1",
                                flagC = p[10] == "1"
                            )
                        )
                    }
                    "MAT" -> if (p.size >= 8) {
                        mats.add(
                            MaterialDto(
                                index = p[1].toIntOrNull() ?: 0,
                                name = p[2],
                                r = p[3].toFloatOrNull() ?: 0.78f,
                                g = p[4].toFloatOrNull() ?: 0.80f,
                                b = p[5].toFloatOrNull() ?: 0.85f,
                                metallic = p[6].toFloatOrNull() ?: 0.0f,
                                roughness = p[7].toFloatOrNull() ?: 0.5f
                            )
                        )
                    }
                }
            }
            return SceneSummary(name, activeId, selMode, tris, verts, canUndo, canRedo, objects, mods, mats)
        }
    }
}

data class SnapSettings(
    val enabled: Boolean = true,
    val gridStep: Float = 0.25f,
    val angleStepDeg: Float = 15f
)

data class ProjectMeta(
    val fileName: String,
    val title: String,
    val lastModifiedMs: Long,
    val sizeBytes: Long
)

data class RadialAction(
    val id: String,
    val label: String,
    val accentHex: Long = 0xFF34D3FF
)
