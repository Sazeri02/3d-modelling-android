#pragma once

#include "thumbmesh/mesh.hpp"

namespace tmesh::ops {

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
OpResult extrudeFaces(Mesh& mesh, float distance, AxisLock axis = AxisLock::Free);
OpResult extrudeEdges(Mesh& mesh, const Vec3& delta);
OpResult insetFaces(Mesh& mesh, float thickness);
OpResult bevelEdges(Mesh& mesh, float width, int segments = 1);
OpResult bevelFaces(Mesh& mesh, float width, int segments = 1);
OpResult loopCut(Mesh& mesh, uint32_t edgeIndex, float slide = 0.5f);
OpResult subdivideCatmullClark(Mesh& mesh, int levels = 1);
OpResult subdivideSimple(Mesh& mesh, int levels = 1);
OpResult bridgeSelectedEdges(Mesh& mesh);
OpResult mergeSelectedVertices(Mesh& mesh, float weldDistance = -1.0f); // <0 = merge all to centroid
OpResult deleteSelection(Mesh& mesh, SelectMode mode);
OpResult duplicateSelectedFaces(Mesh& mesh, const Vec3& offset = {0.0f, 0.0f, 0.0f});
OpResult flipNormals(Mesh& mesh);
OpResult assignMaterialToSelectedFaces(Mesh& mesh, uint32_t materialIndex);

// Topology selection tools.
OpResult selectEdgeLoop(Mesh& mesh, uint32_t startEdgeIndex, bool additive = false);
OpResult selectEdgeRing(Mesh& mesh, uint32_t startEdgeIndex, bool additive = false);
OpResult selectLinkedFaces(Mesh& mesh, uint32_t startFaceIndex, bool additive = false);

// Helper: filter a delta vector by an active axis constraint.
Vec3 applyAxisLock(const Vec3& delta, AxisLock axis);

} // namespace tmeshesh::ops
