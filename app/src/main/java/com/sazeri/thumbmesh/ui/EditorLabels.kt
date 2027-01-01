package com.sazeri.thumbmesh.ui

import android.content.Context
import com.sazeri.thumbmesh.R
import com.sazeri.thumbmesh.core.*

internal fun SelectAction.localized(context: Context) = context.getString(when (this) {
    SelectAction.Replace -> R.string.replace_mode
    SelectAction.Add -> R.string.add
    SelectAction.Subtract -> R.string.subtract_op
    SelectAction.Toggle -> R.string.toggle_mode
})

internal fun ToolMode.localized(context: Context) = context.getString(when (this) {
    ToolMode.Select -> R.string.select
    ToolMode.Move -> R.string.move
    ToolMode.Rotate -> R.string.rotate
    ToolMode.Scale -> R.string.scale
    ToolMode.BoxSelect -> R.string.box
    ToolMode.Extrude -> R.string.extrude
    ToolMode.Inset -> R.string.inset
    ToolMode.Bevel -> R.string.bevel
    ToolMode.LoopCut -> R.string.loop_cut
})

internal fun ShadingMode.localized(context: Context) = context.getString(when (this) {
    ShadingMode.PBR -> R.string.pbr
    ShadingMode.MatCap -> R.string.clay
    ShadingMode.ClayRed -> R.string.wax
    ShadingMode.Chrome -> R.string.chrome
    ShadingMode.Wireframe -> R.string.wire
    ShadingMode.XRay -> R.string.xray
    ShadingMode.NormalMap -> R.string.normal
})

internal fun PivotMode.localized(context: Context) = context.getString(when (this) {
    PivotMode.MedianPoint -> R.string.median
    PivotMode.ObjectOrigin -> R.string.origin
    PivotMode.WorldOrigin -> R.string.world
    PivotMode.Cursor3D -> R.string.cursor
})

internal fun TransformOrientation.localized(context: Context) = context.getString(when (this) {
    TransformOrientation.World -> R.string.global
    TransformOrientation.Local -> R.string.local
    TransformOrientation.Normal -> R.string.normal
})

internal fun PrimitiveType.localized(context: Context) = context.getString(when (this) {
    PrimitiveType.Cube -> R.string.cube
    PrimitiveType.Plane -> R.string.plane
    PrimitiveType.Sphere -> R.string.uv_sphere
    PrimitiveType.IcoSphere -> R.string.icosphere
    PrimitiveType.Cylinder -> R.string.cylinder
    PrimitiveType.Cone -> R.string.cone
    PrimitiveType.Torus -> R.string.torus
    PrimitiveType.Capsule -> R.string.capsule
    PrimitiveType.Prism -> R.string.prism
    PrimitiveType.Pyramid -> R.string.pyramid
    PrimitiveType.Tube -> R.string.tube
})

internal fun ModalOpKind.localized(context: Context) = context.getString(when (this) {
    ModalOpKind.Extrude -> R.string.extrude
    ModalOpKind.Inset -> R.string.inset
    ModalOpKind.Bevel -> R.string.bevel
    ModalOpKind.LoopCut -> R.string.loop_cut
    ModalOpKind.Poke -> R.string.poke
})

internal fun MoveSnap.localized(context: Context) = context.getString(when (this) {
    MoveSnap.Increment -> R.string.increment
    MoveSnap.WorldGrid -> R.string.world_grid
    MoveSnap.Vertex -> R.string.element_vertex
    MoveSnap.Midpoint -> R.string.midpoint
    MoveSnap.Edge -> R.string.tab_edge
})

internal fun AxisLock.localized(context: Context) =
    if (this == AxisLock.Free) context.getString(R.string.free_axis) else label

internal fun RadialAction.localized(context: Context): String {
    val title = when (id) {
        "bevel" -> R.string.bevel
        "bridge" -> R.string.bridge
        "connect" -> R.string.connect
        "delete" -> R.string.delete
        "dissolve" -> R.string.dissolve
        "duplicate" -> R.string.duplicate
        "extrude" -> R.string.extrude
        "fill" -> R.string.fill
        "inset" -> R.string.inset
        "loopcut" -> R.string.loop_cut
        "material" -> R.string.color
        "merge" -> R.string.merge
        "mirror" -> R.string.mod_mirror
        "move" -> R.string.move
        "rotate" -> R.string.rotate
        "scale" -> R.string.scale
        "smooth" -> R.string.smooth
        "subdivide" -> R.string.mod_subdivision
        else -> return label
    }
    return context.getString(title)
}

// History descriptions are stored in existing projects. Translate recognized
// operations for display only, preserving custom labels and the file format.
internal fun String.localizedHistory(context: Context): String {
    val title = when (this) {
        "Add Material" -> R.string.history_add_material
        "Add Modifier" -> R.string.history_add_modifier
        "Add Primitive" -> R.string.history_add_primitive
        "Apply Modifier" -> R.string.history_apply_modifier
        "Assign Material" -> R.string.history_assign_material
        "Auto UV Project" -> R.string.history_auto_uv_project
        "Bevel" -> R.string.bevel
        "Bisect Plane" -> R.string.history_bisect_plane
        "Bridge" -> R.string.bridge
        "Catmull-Clark" -> R.string.history_catmull_clark
        "Clear Sharp" -> R.string.clear_sharp
        "Connect Vertices" -> R.string.history_connect_vertices
        "Delete" -> R.string.delete
        "Delete Material" -> R.string.history_delete_material
        "Delete Object" -> R.string.history_delete_object
        "Dissolve Edges" -> R.string.history_dissolve_edges
        "Duplicate Faces" -> R.string.history_duplicate_faces
        "Duplicate Object" -> R.string.history_duplicate_object
        "Edge Crease" -> R.string.history_edge_crease
        "Edit" -> R.string.history_edit
        "Edit Material" -> R.string.history_edit_material
        "Edit Modifier" -> R.string.history_edit_modifier
        "Edit Transform" -> R.string.history_edit_transform
        "Extrude" -> R.string.extrude
        "Fill Face" -> R.string.fill_face
        "Flatten" -> R.string.flatten
        "Flip Normals" -> R.string.flip_normals
        "Bake and Freeze" -> R.string.history_bake_freeze
        "Bake and Set Origin" -> R.string.history_bake_origin
        "Freeze Transforms" -> R.string.history_freeze_transforms
        "Import Model" -> R.string.history_import_model
        "Initial" -> R.string.history_initial
        "Inset" -> R.string.inset
        "Loop Cut" -> R.string.loop_cut
        "Mark Sharp" -> R.string.mark_sharp
        "Merge Objects" -> R.string.history_merge_objects
        "Merge Vertices" -> R.string.history_merge_vertices
        "Move" -> R.string.move
        "New Project" -> R.string.history_new_project
        "Object visibility and lock" -> R.string.history_object_visibility_and_lock
        "Orientation" -> R.string.history_orientation
        "Pivot" -> R.string.history_pivot
        "Poke" -> R.string.poke
        "Poke Faces" -> R.string.history_poke_faces
        "Recalc Normals" -> R.string.history_recalc_normals
        "Remove Modifier" -> R.string.history_remove_modifier
        "Rename Object" -> R.string.rename_object
        "Reorder Modifier" -> R.string.history_reorder_modifier
        "Repair Mesh" -> R.string.history_repair_mesh
        "Rotate" -> R.string.rotate
        "Scale" -> R.string.scale
        "Separate Selection" -> R.string.history_separate_selection
        "Set Origin" -> R.string.history_set_origin
        "Set Parent" -> R.string.history_set_parent
        "Set pivot point" -> R.string.history_set_pivot_point
        "Shade Flat" -> R.string.history_shade_flat
        "Shade Smooth" -> R.string.history_shade_smooth
        "Simple Subdivide" -> R.string.history_simple_subdivide
        "Smooth" -> R.string.smooth
        "Symmetrize" -> R.string.history_symmetrize
        "Toggle Modifier" -> R.string.history_toggle_modifier
        "Triangulate" -> R.string.triangulate
        "Tris to Quads" -> R.string.history_tris_to_quads
        "Weld" -> R.string.weld
        else -> return this
    }
    return context.getString(title)
}
