#pragma once

#include "thumbmesh/math.hpp"

#include <cstdint>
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

struct Vertex {
    Vec3 pos{};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    bool selected = false;
};

struct Face {
    std::vector<uint32_t> verts; // CCW winding, >= 3 verts (quads/n-gons supported natively)
    uint32_t materialIndex = 0;
    Vec3 normal{0.0f, 1.0f, 0.0f};
    bool selected = false;
};

struct DerivedEdge {
    uint32_t v0 = 0;
    uint32_t v1 = 0;
    std::vector<uint32_t> faces; // incident face indices
    bool selected = false;
};

struct RenderTriangle {
    uint32_t v0 = 0, v1 = 0, v2 = 0;
    uint32_t faceIndex = 0;
    uint32_t materialIndex = 0;
};

// Quad & n-gon BMesh-inspired polygon mesh kernel.
class Mesh {
public:
    std::vector<Vertex> vertices;
    std::vector<Face> faces;
    std::unordered_set<EdgeKey, EdgeKeyHash> selectedEdges;

    uint32_t addVertex(const Vec3& pos, bool selected = false);
    uint32_t addFace(const std::vector<uint32_t>& verts, uint32_t materialIndex = 0, bool selected = false);

    void clear();
    void markTopologyDirty();
    void ensureTopology() const;

    const std::vector<DerivedEdge>& edges() const;
    int findEdgeIndex(uint32_t a, uint32_t b) const;

    void recomputeNormals();
    Vec3 computeFaceNormal(uint32_t faceIdx) const;
    Vec3 computeFaceCenter(uint32_t faceIdx) const;
    AABB bounds() const;

    // Ear-clipping / fan triangulation for GPU rendering and picking while preserving quads/n-gons.
    std::vector<RenderTriangle> triangulate() const;

    // Selection helpers
    void clearSelection();
    void selectAll(SelectMode mode);
    void invertSelection(SelectMode mode);
    size_t selectedVertexCount() const;
    size_t selectedEdgeCount() const;
    size_t selectedFaceCount() const;
    Vec3 selectionCentroid(SelectMode mode) const;

    // Remove unused vertices and remap indices cleanly.
    void compact();

    // Sync edge selection flags into derived edges.
    void setEdgeSelected(uint32_t a, uint32_t b, bool sel);
    bool isEdgeSelected(uint32_t a, uint32_t b) const;

    // Validate topology invariants (indices in range, no degenerate <3-vert faces).
    bool isValid() const;

    // Estimate volume (positive when CCW outward closed mesh).
    float signedVolume() const;

    // Append another mesh transformed by a matrix.
    void append(const Mesh& other, const Mat4& xform, uint32_t materialOffset = 0);

    size_t triangleCount() const;
    size_t quadCount() const;

private:
    mutable bool topologyDirty_ = true;
    mutable std::vector<DerivedEdge> edgesCache_;
};

} // namespace tmesh
