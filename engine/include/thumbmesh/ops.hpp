#pragma once

#include "thumbmesh/mesh.hpp"

namespace tmesh::ops {

enum class ExtrudeMode : uint8_t {
    Region = 0,
    Individual = 1,
    AlongNormals = 2
};

struct OpResult {
    bool ok = false;
    uint32_t affectedCount = 0;
    const char* message = "";
};

// Transform currently selected elements (or whole mesh if in Object mode).
OpResult translateSelection(Mesh& mesh, SelectMode mode, const Vec3& delta, AxisLock axis = AxisLock::Free);
OpResult rotateSelection(Mesh& mesh, SelectMode mode, const Vec3& pivot, const Vec3& axis, float angleRad);
OpResult scaleSelection(Mesh& mesh, SelectMode mode, const Vec3& pivot, const Vec3& scaleFactor, AxisLock axis = AxisLock::Free);

// Core hard-surface polygon modeling operations.
struct ExtrusionPoint {
    uint32_t index;
    Vec3 origin, direction;
};
OpResult extrudeFaces(Mesh& mesh, float distance, AxisLock axis = AxisLock::Free,
                      ExtrudeMode extrudeMode = ExtrudeMode::Region,
                      std::vector<ExtrusionPoint>* motion = nullptr);
OpResult extrudeEdges(Mesh& mesh, const Vec3& delta);
OpResult extrudeVertices(Mesh& mesh, const Vec3& delta);
OpResult insetFaces(Mesh& mesh, float thickness, float depth = 0.0f, bool individual = false);
OpResult bevelEdges(Mesh& mesh, float width, int segments = 1, float profile = 0.5f);
OpResult bevelFaces(Mesh& mesh, float width, int segments = 1, float profile = 0.5f);
OpResult bevelVertices(Mesh& mesh, float width);
OpResult loopCut(Mesh& mesh, uint32_t edgeIndex, float slide = 0.5f, int cuts = 1);
OpResult subdivideCatmullClark(Mesh& mesh, int levels = 1);
OpResult subdivideSimple(Mesh& mesh, int levels = 1);
OpResult bridgeSelectedEdges(Mesh& mesh, int segments = 1);
OpResult fillSelection(Mesh& mesh, SelectMode mode = SelectMode::Edge);
OpResult pokeFaces(Mesh& mesh, float offset = 0.0f);
OpResult triangulateSelection(Mesh& mesh);
OpResult quadrangulateSelection(Mesh& mesh, float maxAngleDeg = 40.0f);
OpResult dissolveEdges(Mesh& mesh);
OpResult connectVertices(Mesh& mesh);
OpResult bisectMesh(
    Mesh& mesh,
    const Vec3& planePoint,
    const Vec3& planeNormal,
    bool clearInner = false,
    bool clearOuter = false,
    bool fillCap = true
);
OpResult smoothSelection(Mesh& mesh, SelectMode mode, int iterations = 3, float lambda = 0.45f);
OpResult flattenSelection(Mesh& mesh, SelectMode mode, AxisLock axis = AxisLock::Free);
OpResult mergeSelectedVertices(Mesh& mesh, float weldDistance = -1.0f); // <0 = merge all to centroid
// Counts refer to base-mesh elements. Pairs use original zero-based indices.
struct WeldReport {
    uint32_t merged = 0, lostFaces = 0, lostVertices = 0, lostCorners = 0, lostSharp = 0, lostCreases = 0;
    std::vector<std::pair<uint32_t, uint32_t>> examples;
};
OpResult weldByDistance(Mesh& mesh, float distance, bool all, const Mat4& world, WeldReport& report);
OpResult weldAllByDistance(Mesh& mesh, float weldDistance = 1e-4f);
OpResult symmetrizeMesh(Mesh& mesh, int axis = 0, bool positiveToNegative = true, float mergeThreshold = 0.005f);
OpResult deleteSelection(Mesh& mesh, SelectMode mode);
OpResult duplicateSelectedFaces(Mesh& mesh, const Vec3& offset = {0.0f, 0.0f, 0.0f});
OpResult flipNormals(Mesh& mesh);
OpResult recalculateNormalsOutside(Mesh& mesh);
OpResult assignMaterialToSelectedFaces(Mesh& mesh, uint32_t materialIndex);
OpResult setEdgeCreaseOnSelection(Mesh& mesh, float crease);
OpResult setEdgeSharpOnSelection(Mesh& mesh, bool sharp);
OpResult setSmoothShading(Mesh& mesh, bool smooth);

// Topology selection tools.
OpResult selectEdgeLoop(Mesh& mesh, uint32_t startEdgeIndex, bool additive = false);
OpResult selectEdgeRing(Mesh& mesh, uint32_t startEdgeIndex, bool additive = false);
OpResult selectLinkedFaces(Mesh& mesh, uint32_t startFaceIndex, bool additive = false);
OpResult growSelection(Mesh& mesh, SelectMode mode);
OpResult shrinkSelection(Mesh& mesh, SelectMode mode);
OpResult selectCoplanarFaces(Mesh& mesh, float angleTolDeg = 12.0f);
OpResult selectBoundaryEdges(Mesh& mesh);
OpResult selectSharpEdges(Mesh& mesh, float angleDeg = 35.0f);
OpResult selectNonManifold(Mesh& mesh);
OpResult convertSelection(Mesh& mesh, SelectMode fromMode, SelectMode toMode);

// Helper: filter a delta vector by an active axis constraint.
Vec3 applyAxisLock(const Vec3& delta, AxisLock axis);

} // namespace tmesh::ops
