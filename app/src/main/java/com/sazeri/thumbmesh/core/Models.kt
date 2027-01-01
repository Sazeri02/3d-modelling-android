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

enum class SelectAction(val code: Int, val label: String) {
    Replace(0, "1×"),
    Add(1, "+Add"),
    Subtract(2, "−Sub"),
    Toggle(3, "±Tog");

    fun next(): SelectAction = when (this) {
        Replace -> Add
        Add -> Subtract
        Subtract -> Replace
        Toggle -> Replace
    }
}

enum class ToolMode(val code: Int, val label: String, val isTransform: Boolean = false) {
    Select(0, "Select", false),
    Move(1, "Move", true),
    Rotate(2, "Rotate", true),
    Scale(3, "Scale", true),
    BoxSelect(8, "Box", false),
    Extrude(4, "Extrude", false),
    Inset(5, "Inset", false),
    Bevel(6, "Bevel", false),
    LoopCut(7, "Loop Cut", false)
}

enum class AxisLock(val code: Int, val label: String) {
    Free(0, "Free"),
    X(1, "X"),
    Y(2, "Y"),
    Z(3, "Z"),
    XY(4, "XY"),
    XZ(5, "XZ"),
    YZ(6, "YZ");

    fun next(): AxisLock = when (this) {
        Free -> X
        X -> Y
        Y -> Z
        Z -> XY
        XY -> XZ
        XZ -> YZ
        YZ -> Free
    }

    companion object {
        fun fromCode(code: Int): AxisLock = entries.firstOrNull { it.code == code } ?: Free
    }
}

enum class ShadingMode(val code: Int, val label: String) {
    PBR(0, "PBR"),
    MatCap(1, "Clay"),
    ClayRed(4, "Wax"),
    Chrome(5, "Chrome"),
    Wireframe(2, "Wire"),
    XRay(3, "X-Ray"),
    NormalMap(6, "Normal");

    fun next(): ShadingMode = entries[(ordinal + 1) % entries.size]
}

enum class PivotMode(val code: Int, val label: String) {
    MedianPoint(0, "Median"),
    ObjectOrigin(1, "Origin"),
    WorldOrigin(2, "World"),
    Cursor3D(3, "Cursor");

    fun next(): PivotMode = entries[(ordinal + 1) % entries.size]

    companion object {
        fun fromCode(code: Int): PivotMode = entries.firstOrNull { it.code == code } ?: MedianPoint
    }
}

enum class TransformOrientation(val code: Int, val label: String) {
    World(0, "Global"),
    Local(1, "Local"),
    Normal(2, "Normal");

    fun next(): TransformOrientation = entries[(ordinal + 1) % entries.size]

    companion object {
        fun fromCode(code: Int): TransformOrientation = entries.firstOrNull { it.code == code } ?: World
    }
}

enum class PrimitiveType(val code: Int, val label: String) {
    Cube(0, "Cube"),
    Plane(1, "Plane"),
    Sphere(2, "UV Sphere"),
    IcoSphere(7, "IcoSphere"),
    Cylinder(3, "Cylinder"),
    Cone(4, "Cone"),
    Torus(5, "Torus"),
    Capsule(8, "Capsule"),
    Prism(6, "Hex Prism"),
    Pyramid(9, "Pyramid"),
    Tube(10, "Pipe / Tube")
}

enum class ModifierType(val code: Int, val label: String) {
    Mirror(0, "Mirror"),
    Array(1, "Array"),
    Bevel(2, "Bevel"),
    Boolean(3, "Boolean"),
    Subdivision(4, "Sub-D"),
    Solidify(5, "Solidify"),
    Deform(6, "Deform"),
    Wireframe(7, "Lattice"),
    Displace(8, "Displace");

    companion object {
        fun fromCode(code: Int): ModifierType = entries.firstOrNull { it.code == code } ?: Mirror
    }
}

enum class ModalOpKind(val code: Int, val label: String, val unit: String) {
    Extrude(4, "Extrude", "m"),
    Inset(5, "Inset", ""),
    Bevel(6, "Bevel", "m"),
    LoopCut(7, "Loop Cut", ""),
    Poke(8, "Poke", "m")
}

data class ModalOpState(
    val kind: ModalOpKind,
    val primary: Float,
    val secondary: Float,
    val intParam: Int,
    val flagParam: Boolean
)

data class MeshDiagnosticsDto(
    val watertight: Boolean = true,
    val manifold: Boolean = true,
    val quads: Int = 0,
    val ngons: Int = 0,
    val boundaryEdges: Int = 0,
    val surfaceArea: Float = 0f,
    val sizeX: Float = 0f,
    val sizeY: Float = 0f,
    val sizeZ: Float = 0f,
    val volume: Float = 0f
)

data class SceneObjectDto(
    val id: Int,
    val name: String,
    val visible: Boolean,
    val locked: Boolean,
    val faces: Int,
    val vertices: Int,
    val modifierCount: Int,
    val parentId: Int = 0,
    val posX: Float = 0f,
    val posY: Float = 0f,
    val posZ: Float = 0f,
    val rotX: Float = 0f,
    val rotY: Float = 0f,
    val rotZ: Float = 0f,
    val scaleX: Float = 1f,
    val scaleY: Float = 1f,
    val scaleZ: Float = 1f,
    val smoothShading: Boolean = false,
    val autoSmoothAngleDeg: Float = 42f
)

data class ModifierDto(
    val id: Int,
    val type: ModifierType,
    val enabled: Boolean,
    val intA: Int,
    val intB: Int,
    val floatA: Float,
    val floatB: Float,
    val floatC: Float = 0f,
    val flagA: Boolean = false,
    val flagB: Boolean = false,
    val flagC: Boolean = false,
    val evaluationFailed: Boolean = false,
    val circularDependency: Boolean = false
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

data class CameraBasis(
    val yawRad: Float = 0.62f,
    val pitchRad: Float = 0.42f,
    val distance: Float = 4.2f,
    val isOrtho: Boolean = false,
    val rightX: Float = 1f, val rightY: Float = 0f, val rightZ: Float = 0f,
    val upX: Float = 0f, val upY: Float = 1f, val upZ: Float = 0f,
    val fwdX: Float = 0f, val fwdY: Float = 0f, val fwdZ: Float = -1f
) {
    companion object {
        fun fromFloatArray(a: FloatArray?): CameraBasis {
            if (a == null || a.size < 16) return CameraBasis()
            return CameraBasis(
                yawRad = a[0], pitchRad = a[1], distance = a[2],
                isOrtho = a[6] > 0.5f,
                rightX = a[7], rightY = a[8], rightZ = a[9],
                upX = a[10], upY = a[11], upZ = a[12],
                fwdX = a[13], fwdY = a[14], fwdZ = a[15]
            )
        }
    }
}

data class SceneSummary(
    val revision: Long = 0,
    val historyDiscarded: Boolean = false,
    val evaluationFailed: Boolean = false,
    val stoppedAtBudgetMiB: Int = 0,
    val circularObjectId: Int = 0,
    val name: String = "Untitled Project",
    val activeObjectId: Int = 0,
    val selectMode: SelectMode = SelectMode.Face,
    val totalTriangles: Int = 0,
    val totalVertices: Int = 0,
    val canUndo: Boolean = false,
    val canRedo: Boolean = false,
    val undoLabel: String = "",
    val redoLabel: String = "",
    val orthographic: Boolean = false,
    val pivotCoordinates: List<Float> = listOf(0f,0f,0f),
    val pivotMode: PivotMode = PivotMode.MedianPoint,
    val orientation: TransformOrientation = TransformOrientation.World,
    val selectedCount: Int = 0,
    val diagnostics: MeshDiagnosticsDto = MeshDiagnosticsDto(),
    val objects: List<SceneObjectDto> = emptyList(),
    val activeModifiers: List<ModifierDto> = emptyList(),
    val materials: List<MaterialDto> = emptyList()
) {
    val activeObject: SceneObjectDto?
        get() = objects.firstOrNull { it.id == activeObjectId }

    companion object {
        fun parse(raw: String): SceneSummary {
            var name = "Untitled"
            var activeId = 0
            var selMode = SelectMode.Face
            var tris = 0
            var verts = 0
            var canUndo = false
            var canRedo = false
            var undoLabel = ""
            var redoLabel = ""
            var ortho = false
            var coordinates = listOf(0f,0f,0f)
            var pivot = PivotMode.MedianPoint
            var orient = TransformOrientation.World
            var revision = 0L
            var historyDiscarded = false
            var evaluationFailed = false
            var circularObjectId = 0
            var stoppedAtBudgetMiB = 0
            val versioned = raw.startsWith("SCHEMA|")
            require(!versioned || raw.startsWith("SCHEMA|1\n")) { "Unsupported scene summary" }
            fun decode(field: String) = if (!versioned) field else field
                .replace("%7C","|").replace("%0A","\n").replace("%0D","\r").replace("%25","%")
            var selCount = 0
            var diag = MeshDiagnosticsDto()
            val objects = mutableListOf<SceneObjectDto>()
            val mods = mutableListOf<ModifierDto>()
            val mats = mutableListOf<MaterialDto>()

            for (line in raw.lineSequence()) {
                if (line.isBlank()) continue
                val p = line.split('|')
                when (p.firstOrNull()) {
                    "HEADER" -> if (p.size >= 8) {
                        name = decode(p[1])
                        activeId = p[2].toIntOrNull() ?: 0
                        selMode = SelectMode.fromCode(p[3].toIntOrNull() ?: 3)
                        tris = p[4].toIntOrNull() ?: 0
                        verts = p[5].toIntOrNull() ?: 0
                        canUndo = p[6] == "1"
                        canRedo = p[7] == "1"
                        if (p.size >= 14) {
                            undoLabel = decode(p[8])
                            redoLabel = decode(p[9])
                            ortho = p[10] == "1"
                            coordinates = (17..19).map { p.getOrNull(it)?.toFloatOrNull() ?: 0f }
                            pivot = PivotMode.fromCode(p[11].toIntOrNull() ?: 0)
                            orient = TransformOrientation.fromCode(p[12].toIntOrNull() ?: 0)
                            revision = p.getOrNull(14)?.toLongOrNull() ?: 0
                            historyDiscarded = p.getOrNull(15) == "1"
                            evaluationFailed = p.getOrNull(16) == "1"
                            circularObjectId = p.getOrNull(21)?.toIntOrNull() ?: 0
                            stoppedAtBudgetMiB = p.getOrNull(20)?.toIntOrNull() ?: 0
                            selCount = p[13].toIntOrNull() ?: 0
                        }
                    }
                    "DIAG" -> if (p.size >= 8) {
                        diag = MeshDiagnosticsDto(
                            watertight = p[1] == "1",
                            manifold = p[2] == "1",
                            quads = p[3].toIntOrNull() ?: 0,
                            ngons = p[4].toIntOrNull() ?: 0,
                            boundaryEdges = p[5].toIntOrNull() ?: 0,
                            surfaceArea = p[6].toFloatOrNull() ?: 0f,
                            volume = p[7].toFloatOrNull() ?: 0f,
                            sizeX = p.getOrNull(8)?.toFloatOrNull() ?: 0f,
                            sizeY = p.getOrNull(9)?.toFloatOrNull() ?: 0f,
                            sizeZ = p.getOrNull(10)?.toFloatOrNull() ?: 0f
                        )
                    }
                    "OBJ" -> if (p.size >= 8) {
                        objects.add(
                            SceneObjectDto(
                                id = p[1].toIntOrNull() ?: 0,
                                name = decode(p[2]),
                                visible = p[3] == "1",
                                locked = p[4] == "1",
                                faces = p[5].toIntOrNull() ?: 0,
                                vertices = p[6].toIntOrNull() ?: 0,
                                modifierCount = p[7].toIntOrNull() ?: 0,
                                parentId = p.getOrNull(8)?.toIntOrNull() ?: 0,
                                posX = p.getOrNull(9)?.toFloatOrNull() ?: 0f,
                                posY = p.getOrNull(10)?.toFloatOrNull() ?: 0f,
                                posZ = p.getOrNull(11)?.toFloatOrNull() ?: 0f,
                                rotX = p.getOrNull(12)?.toFloatOrNull() ?: 0f,
                                rotY = p.getOrNull(13)?.toFloatOrNull() ?: 0f,
                                rotZ = p.getOrNull(14)?.toFloatOrNull() ?: 0f,
                                scaleX = p.getOrNull(15)?.toFloatOrNull() ?: 1f,
                                scaleY = p.getOrNull(16)?.toFloatOrNull() ?: 1f,
                                scaleZ = p.getOrNull(17)?.toFloatOrNull() ?: 1f,
                                smoothShading = p.getOrNull(18) == "1",
                                autoSmoothAngleDeg = p.getOrNull(19)?.toFloatOrNull() ?: 42f
                            )
                        )
                    }
                    "MOD" -> if (p.size >= 11) {
                        // Support both v1 (11 fields) and v2 (12 fields with floatC)
                        val hasFloatC = p.size >= 12
                        mods.add(
                            ModifierDto(
                                id = p[1].toIntOrNull() ?: 0,
                                type = ModifierType.fromCode(p[2].toIntOrNull() ?: 0),
                                enabled = p[3] == "1",
                                intA = p[4].toIntOrNull() ?: 0,
                                intB = p[5].toIntOrNull() ?: 0,
                                floatA = p[6].toFloatOrNull() ?: 0f,
                                floatB = p[7].toFloatOrNull() ?: 0f,
                                floatC = if (hasFloatC) p[8].toFloatOrNull() ?: 0f else 0f,
                                flagA = p[if (hasFloatC) 9 else 8] == "1",
                                flagB = p[if (hasFloatC) 10 else 9] == "1",
                                flagC = p[if (hasFloatC) 11 else 10] == "1",
                                evaluationFailed = !p.getOrNull(12).isNullOrEmpty(),
                                circularDependency = p.getOrNull(12) == "cycle"
                            )
                        )
                    }
                    "MAT" -> if (p.size >= 8) {
                        mats.add(
                            MaterialDto(
                                index = p[1].toIntOrNull() ?: 0,
                                name = decode(p[2]),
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
            return SceneSummary(
                revision = revision,
                historyDiscarded = historyDiscarded,
                evaluationFailed = evaluationFailed,
                stoppedAtBudgetMiB = stoppedAtBudgetMiB,
                circularObjectId = circularObjectId,
                name = name,
                activeObjectId = activeId,
                selectMode = selMode,
                totalTriangles = tris,
                totalVertices = verts,
                canUndo = canUndo,
                canRedo = canRedo,
                undoLabel = undoLabel,
                redoLabel = redoLabel,
                orthographic = ortho,
                pivotCoordinates = coordinates,
                pivotMode = pivot,
                orientation = orient,
                selectedCount = selCount,
                diagnostics = diag,
                objects = objects,
                activeModifiers = mods,
                materials = mats
            )
        }
    }
}

enum class MoveSnap(val code: Int, val label: String) {
    Increment(0, "Increment"),
    WorldGrid(1, "World grid"),
    Vertex(2, "Vertex"),
    Midpoint(3, "Midpoint"),
    Edge(4, "Edge");

    fun next() = entries[(ordinal + 1) % entries.size]
}

data class SnapSettings(
    val moveSnap: MoveSnap = MoveSnap.Increment,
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

enum class SurfaceStatus(val code: Int, val problem: Boolean) {
    Incomplete(0, false),
    Clear(1, false),
    Open(2, true),
    BadEdge(3, true),
    SplitFan(4, true),
    Degenerate(5, true),
    Contact(6, true),
    Winding(7, true),
    Limit(8, false),
    Changed(9, false)
}

data class SurfaceReport(
    val status: SurfaceStatus,
    val first: Int = 0,
    val second: Int = 0,
    val shells: Int = 0
) {
    companion object {
        fun parse(fields: IntArray): SurfaceReport {
            val unknown = SurfaceReport(SurfaceStatus.Incomplete)
            if (fields.size != 4 || fields.any { it < 0 }) return unknown
            val status = SurfaceStatus.entries.firstOrNull { it.code == fields[0] } ?: return unknown
            if (status == SurfaceStatus.Clear && fields[3] == 0) return unknown
            return SurfaceReport(status, fields[1], fields[2], fields[3])
        }
    }
}
