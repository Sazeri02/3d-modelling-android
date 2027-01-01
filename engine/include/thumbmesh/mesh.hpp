#pragma once

#include "thumbmesh/math.hpp"

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace tmesh {

struct EdgeKey {
    uint32_t a = 0;
    uint32_t b = 0;

    EdgeKey() = default;
    EdgeKey(uint32_t u, uint32_t v) : a(u < v ? u : v), b(u < v ? v : u) {}

    bool operator==(const EdgeKey& o) const { return a == o.a && b == o.b; }
};

struct EdgeKeyHash {
    size_t operator()(const EdgeKey& k) const {
        return (static_cast<size_t>(k.a) << 32) ^ static_cast<size_t>(k.b);
    }
};

enum class SelectMode : uint8_t {
    Object = 0,
    Vertex = 1,
    Edge = 2,
    Face = 3
};

enum class AxisLock : uint8_t {
    Free = 0,
    X = 1,
    Y = 2,
    Z = 3,
    XY = 4,
    XZ = 5,
    YZ = 6
};

enum class UVProjection : uint8_t {
    Box = 0,
    Planar = 1,
    Cylindrical = 2,
    Spherical = 3
};

struct Vertex {
    Vec3 pos{};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    Vec2 uv{0.0f, 0.0f};
    bool selected = false;
};

// A topological vertex may have different attributes on each side of a seam.
struct Corner {
    Vec2 uv;
    Vec3 normal{}; // zero requests a normal computed from connected smooth faces
    Vec4 tangent{0,0,0,0};
};

struct Face {
    std::vector<uint32_t> verts; // CCW winding, >= 3 verts (quads/n-gons supported natively)
    uint32_t materialIndex = 0;
    Vec3 normal{0.0f, 1.0f, 0.0f};
    bool smooth = false;
    bool selected = false;
    std::vector<Corner> corners;
    void reverseWinding(bool invertNormals = true);
    void transformCorners(const Mat4& matrix, const Mat4& normalMatrix, bool reflected);
    uint32_t sourceFaceId = UINT32_MAX; // tracks provenance through modifiers for selection highlight
};

struct DerivedEdge {
    uint32_t v0 = 0;
    uint32_t v1 = 0;
    std::vector<uint32_t> faces; // incident face indices
    bool selected = false;
    bool sharp = false;
    float crease = 0.0f;
};

struct RenderTriangle {
    uint32_t v0 = 0, v1 = 0, v2 = 0;
    uint32_t faceIndex = 0;
    uint32_t materialIndex = 0;
};

struct SplitRenderVertex {
    Vec3 pos{};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    Vec2 uv{0.0f, 0.0f};
    uint32_t sourceVertex = 0;
    Vec4 tangent{0,0,0,0};
};

struct SplitRenderMesh {
    std::vector<SplitRenderVertex> vertices;
    std::vector<uint32_t> indices; // 3 per triangle
    std::vector<uint32_t> triFaceIndex;
    std::vector<uint32_t> triMaterialIndex;
};

struct MeshDiagnostics {
    bool valid = true;
    bool hasNaN = false;
    bool manifold = true;
    bool watertight = true;
    uint32_t vertexCount = 0;
    uint32_t edgeCount = 0;
    uint32_t faceCount = 0;
    uint32_t triangleCount = 0;
    uint32_t quadCount = 0;
    uint32_t ngonCount = 0;
    uint32_t boundaryEdgeCount = 0;
    uint32_t nonManifoldVertexCount = 0;
    uint32_t nonManifoldEdgeCount = 0;
    uint32_t degenerateFaceCount = 0;
    int32_t eulerCharacteristic = 0; // V - E + F
    float surfaceArea = 0.0f;
    float signedVolume = 0.0f;
};

// Quad & n-gon BMesh-inspired polygon mesh kernel with O(1) adjacency,
// auto-smooth/sharp edges, Catmull-Clark edge creases, UVs, and diagnostics.
class Mesh {
public:
    // Runtime-only. A failed modifier may show its input but must never be baked or exported.
    bool evaluationFailed = false;
    std::vector<Vertex> vertices;
    std::vector<Face> faces;
    std::unordered_set<EdgeKey, EdgeKeyHash> selectedEdges;
    std::unordered_set<EdgeKey, EdgeKeyHash> sharpEdges;
    std::unordered_map<EdgeKey, float, EdgeKeyHash> edgeCreases; // [0.0, 1.0]

    bool smoothShading = false;
    float autoSmoothAngleDeg = 42.0f;

    uint32_t addVertex(const Vec3& pos, bool selected = false, const Vec2& uv = {0.0f, 0.0f});
    uint32_t addFace(const std::vector<uint32_t>& verts, uint32_t materialIndex = 0, bool selected = false);

    void clear();
    void markTopologyDirty();
    void markGeometryDirty();
    void ensureTopology() const;

    uint64_t topologyVersion() const { return topologyVersion_; }
    uint64_t geometryVersion() const { return geometryVersion_; }

    // O(1) cached adjacency queries
    const std::vector<DerivedEdge>& edges() const;
    int findEdgeIndex(uint32_t a, uint32_t b) const;
    const std::vector<uint32_t>& vertexEdges(uint32_t vi) const;
    const std::vector<uint32_t>& vertexFaces(uint32_t vi) const;

    void recomputeNormals();
    Vec3 computeFaceNormal(uint32_t faceIdx) const;
    Vec3 computeFaceCenter(uint32_t faceIdx) const;
    float computeFaceArea(uint32_t faceIdx) const;
    AABB bounds() const;

    // Concave-safe ear-clipping / diagonal triangulation preserving quads & n-gons.
    std::vector<RenderTriangle> triangulate() const;

    // Builds deduplicated split-normal vertex/index buffers honoring smooth shading,
    // auto-smooth crease angle, and explicit sharp edges.
    SplitRenderMesh buildSplitRenderMesh() const;

    // Selection helpers
    void clearSelection();
    void selectAll(SelectMode mode);
    void invertSelection(SelectMode mode);
    size_t selectedVertexCount() const;
    size_t selectedEdgeCount() const;
    size_t selectedFaceCount() const;
    Vec3 selectionCentroid(SelectMode mode) const;

    // Edge metadata (selection, sharp shading breaks, Sub-D creases)
    void setEdgeSelected(uint32_t a, uint32_t b, bool sel);
    bool isEdgeSelected(uint32_t a, uint32_t b) const;
    void setEdgeSharp(uint32_t a, uint32_t b, bool sharp);
    bool isEdgeSharp(uint32_t a, uint32_t b) const;
    void setEdgeCrease(uint32_t a, uint32_t b, float crease);
    float edgeCrease(uint32_t a, uint32_t b) const;

    // Remove unused vertices and degenerate faces, remapping all edge sets cleanly.
    void compact(std::vector<int32_t>* oldToNew = nullptr);

    // Validation, diagnostics, and auto-repair
    bool isValid() const;
    MeshDiagnostics diagnose(const Mat4* world = nullptr) const;
    uint32_t repair();

    // Metric properties
    float surfaceArea() const;
    float signedVolume() const;

    // Append another mesh transformed by a matrix (reverses winding if det < 0).
    void append(const Mesh& other, const Mat4& xform, uint32_t materialOffset = 0);

    // Automatic UV projection
    void projectUVs(UVProjection mode, float scale = 1.0f);

    // Tag all faces with their own index as sourceFaceId before modifier evaluation.
    void tagSourceFaces();

    size_t triangleCount() const;
    size_t quadCount() const;

private:
    mutable bool topologyDirty_ = true;
    mutable std::vector<DerivedEdge> edgesCache_;
    mutable std::unordered_map<EdgeKey, uint32_t, EdgeKeyHash> edgeMapCache_;
    mutable std::vector<std::vector<uint32_t>> vertexEdgesCache_;
    mutable std::vector<std::vector<uint32_t>> vertexFacesCache_;
    uint64_t topologyVersion_ = 1;
    uint64_t geometryVersion_ = 1;
};

} // namespace tmesh
