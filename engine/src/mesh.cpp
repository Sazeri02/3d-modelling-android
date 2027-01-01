#include <bit>
#include "thumbmesh/mesh.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>

namespace tmesh {

namespace {
const std::vector<uint32_t> kEmptyIndexList;

bool pointInTri2D(const Vec2& p, const Vec2& a, const Vec2& b, const Vec2& c) {
    float c1 = (b - a).cross(p - a);
    float c2 = (c - b).cross(p - b);
    float c3 = (a - c).cross(p - c);
    return c1 >= -1e-6f && c2 >= -1e-6f && c3 >= -1e-6f;
}

bool isQuadConvexIn2D(const Vec2& p0, const Vec2& p1, const Vec2& p2, const Vec2& p3) {
    float c0 = (p1 - p0).cross(p2 - p1);
    float c1 = (p2 - p1).cross(p3 - p2);
    float c2 = (p3 - p2).cross(p0 - p3);
    float c3 = (p0 - p3).cross(p1 - p0);
    // Collinear corners from split edges must survive triangulation.
    float eps = std::max({std::fabs(c0),std::fabs(c1),std::fabs(c2),std::fabs(c3)}) * 1e-5f;
    bool allPos = c0 > eps && c1 > eps && c2 > eps && c3 > eps;
    bool allNeg = c0 < -eps && c1 < -eps && c2 < -eps && c3 < -eps;
    return allPos || allNeg;
}

float cornerAngle(const Vec3& prev, const Vec3& curr, const Vec3& next) {
    Vec3 e1 = (prev - curr).normalized();
    Vec3 e2 = (next - curr).normalized();
    return std::acos(std::clamp(e1.dot(e2), -1.0f, 1.0f));
}
} // namespace

uint32_t Mesh::addVertex(const Vec3& pos, bool selected, const Vec2& uv) {
    Vertex v;
    v.pos = pos;
    v.uv = uv;
    v.selected = selected;
    vertices.push_back(v);
    markTopologyDirty();
    return static_cast<uint32_t>(vertices.size() - 1);
}

uint32_t Mesh::addFace(const std::vector<uint32_t>& verts, uint32_t materialIndex, bool selected) {
    Face f;
    f.verts = verts;
    f.materialIndex = materialIndex;
    f.smooth = smoothShading;
    f.selected = selected;
    faces.push_back(std::move(f));
    markTopologyDirty();
    return static_cast<uint32_t>(faces.size() - 1);
}

void Mesh::clear() {
    vertices.clear();
    faces.clear();
    selectedEdges.clear();
    sharpEdges.clear();
    edgeCreases.clear();
    edgesCache_.clear();
    edgeMapCache_.clear();
    vertexEdgesCache_.clear();
    vertexFacesCache_.clear();
    markTopologyDirty();
}

void Mesh::markTopologyDirty() {
    topologyDirty_ = true;
    ++topologyVersion_;
    ++geometryVersion_;
}

void Mesh::markGeometryDirty() {
    ++geometryVersion_;
}

void Mesh::ensureTopology() const {
    if (!topologyDirty_) return;
    edgesCache_.clear();
    edgeMapCache_.clear();
    vertexEdgesCache_.assign(vertices.size(), {});
    vertexFacesCache_.assign(vertices.size(), {});

    edgeMapCache_.reserve(faces.size() * 2 + 8);

    for (uint32_t fi = 0; fi < static_cast<uint32_t>(faces.size()); ++fi) {
        const auto& fv = faces[fi].verts;
        if (fv.size() < 3) continue;
        for (size_t i = 0; i < fv.size(); ++i) {
            uint32_t a = fv[i];
            uint32_t b = fv[(i + 1) % fv.size()];
            if (a < vertices.size()) {
                vertexFacesCache_[a].push_back(fi);
            }
            if (a == b || a >= vertices.size() || b >= vertices.size()) continue;
            EdgeKey key(a, b);
            auto it = edgeMapCache_.find(key);
            if (it == edgeMapCache_.end()) {
                uint32_t ei = static_cast<uint32_t>(edgesCache_.size());
                DerivedEdge e;
                e.v0 = key.a;
                e.v1 = key.b;
                e.faces.push_back(fi);
                e.selected = selectedEdges.count(key) > 0;
                e.sharp = sharpEdges.count(key) > 0;
                auto cit = edgeCreases.find(key);
                e.crease = (cit != edgeCreases.end()) ? cit->second : 0.0f;
                edgesCache_.push_back(std::move(e));
                edgeMapCache_.emplace(key, ei);
                vertexEdgesCache_[key.a].push_back(ei);
                vertexEdgesCache_[key.b].push_back(ei);
            } else {
                edgesCache_[it->second].faces.push_back(fi);
            }
        }
    }

    topologyDirty_ = false;
}

const std::vector<DerivedEdge>& Mesh::edges() const {
    ensureTopology();
    return edgesCache_;
}

int Mesh::findEdgeIndex(uint32_t a, uint32_t b) const {
    ensureTopology();
    auto it = edgeMapCache_.find(EdgeKey(a, b));
    return (it != edgeMapCache_.end()) ? static_cast<int>(it->second) : -1;
}

const std::vector<uint32_t>& Mesh::vertexEdges(uint32_t vi) const {
    ensureTopology();
    if (vi >= vertexEdgesCache_.size()) return kEmptyIndexList;
    return vertexEdgesCache_[vi];
}

const std::vector<uint32_t>& Mesh::vertexFaces(uint32_t vi) const {
    ensureTopology();
    if (vi >= vertexFacesCache_.size()) return kEmptyIndexList;
    return vertexFacesCache_[vi];
}

Vec3 Mesh::computeFaceNormal(uint32_t faceIdx) const {
    if (faceIdx >= faces.size()) return {0.0f, 1.0f, 0.0f};
    const auto& fv = faces[faceIdx].verts;
    if (fv.size() < 3) return {0.0f, 1.0f, 0.0f};
    // Newell's method handles arbitrary non-planar quads & n-gons cleanly.
    Vec3 n{};
    for (size_t i = 0; i < fv.size(); ++i) {
        uint32_t ia = fv[i];
        uint32_t ib = fv[(i + 1) % fv.size()];
        if (ia >= vertices.size() || ib >= vertices.size()) continue;
        const Vec3& curr = vertices[ia].pos;
        const Vec3& next = vertices[ib].pos;
        n.x += (curr.y - next.y) * (curr.z + next.z);
        n.y += (curr.z - next.z) * (curr.x + next.x);
        n.z += (curr.x - next.x) * (curr.y + next.y);
    }
    return n.lengthSq() > 0 ? n / n.length() : Vec3{0,1,0};
}

Vec3 Mesh::computeFaceCenter(uint32_t faceIdx) const {
    if (faceIdx >= faces.size()) return {};
    const auto& fv = faces[faceIdx].verts;
    if (fv.empty()) return {};
    Vec3 sum{};
    size_t cnt = 0;
    for (uint32_t vi : fv) {
        if (vi < vertices.size()) {
            sum += vertices[vi].pos;
            ++cnt;
        }
    }
    return cnt > 0 ? sum / static_cast<float>(cnt) : Vec3{};
}

float Mesh::computeFaceArea(uint32_t faceIdx) const {
    if (faceIdx >= faces.size()) return 0.0f;
    const auto& fv = faces[faceIdx].verts;
    if (fv.size() < 3) return 0.0f;
    // Newell's cross sum magnitude * 0.5 equals exact planar polygon area (even for concave polygons!).
    Vec3 n{};
    for (size_t i = 0; i < fv.size(); ++i) {
        uint32_t ia = fv[i];
        uint32_t ib = fv[(i + 1) % fv.size()];
        if (ia >= vertices.size() || ib >= vertices.size()) return 0.0f;
        const Vec3& curr = vertices[ia].pos;
        const Vec3& next = vertices[ib].pos;
        n.x += (curr.y - next.y) * (curr.z + next.z);
        n.y += (curr.z - next.z) * (curr.x + next.x);
        n.z += (curr.x - next.x) * (curr.y + next.y);
    }
    return 0.5f * n.length();
}

void Mesh::recomputeNormals() {
    for (auto& v : vertices) v.normal = {};
    for (uint32_t fi = 0; fi < static_cast<uint32_t>(faces.size()); ++fi) {
        const auto& fv = faces[fi].verts;
        if (fv.size() < 3) continue;
        Vec3 fn = computeFaceNormal(fi);
        faces[fi].normal = fn;
        float area = std::max(computeFaceArea(fi), 1e-6f);
        size_t n = fv.size();
        for (size_t i = 0; i < n; ++i) {
            uint32_t vp = fv[(i + n - 1) % n];
            uint32_t vc = fv[i];
            uint32_t vn = fv[(i + 1) % n];
            if (vp >= vertices.size() || vc >= vertices.size() || vn >= vertices.size()) continue;
            // Corner-angle * area weighting avoids pole & sliver artifacts (Max 1999).
            float ang = std::max(cornerAngle(vertices[vp].pos, vertices[vc].pos, vertices[vn].pos), 1e-4f);
            vertices[vc].normal += fn * (ang * std::sqrt(area));
        }
    }
    for (auto& v : vertices) {
        v.normal = v.normal.normalized({0.0f, 1.0f, 0.0f});
    }
    ++geometryVersion_;
}

AABB Mesh::bounds() const {
    AABB box;
    for (const auto& v : vertices) {
        if (v.pos.isFinite()) box.expand(v.pos);
    }
    return box;
}

std::vector<RenderTriangle> Mesh::triangulate() const {
    std::vector<RenderTriangle> out;
    out.reserve(faces.size() * 2);

    for (uint32_t fi = 0; fi < static_cast<uint32_t>(faces.size()); ++fi) {
        const auto& f = faces[fi];
        const auto& fv = f.verts;
        if (fv.size() < 3) continue;

        bool validIdx = true;
        for (uint32_t vi : fv) {
            if (vi >= vertices.size()) { validIdx = false; break; }
        }
        if (!validIdx) continue;

        if (fv.size() == 3) {
            out.push_back({fv[0], fv[1], fv[2], fi, f.materialIndex});
            continue;
        }

        // Build stable 2D projection basis in face plane.
        Vec3 n = computeFaceNormal(fi);
        Vec3 ref = (std::fabs(n.y) < 0.9f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
        Vec3 t1 = ref.cross(n).normalized({1.0f, 0.0f, 0.0f});
        Vec3 t2 = n.cross(t1).normalized({0.0f, 0.0f, 1.0f});

        if (fv.size() == 4) {
            Vec2 p0{vertices[fv[0]].pos.dot(t1), vertices[fv[0]].pos.dot(t2)};
            Vec2 p1{vertices[fv[1]].pos.dot(t1), vertices[fv[1]].pos.dot(t2)};
            Vec2 p2{vertices[fv[2]].pos.dot(t1), vertices[fv[2]].pos.dot(t2)};
            Vec2 p3{vertices[fv[3]].pos.dot(t1), vertices[fv[3]].pos.dot(t2)};
            if (isQuadConvexIn2D(p0, p1, p2, p3)) {
                // Split convex quad along shorter diagonal for best shading & aspect ratio.
                float d02 = (vertices[fv[0]].pos - vertices[fv[2]].pos).lengthSq();
                float d13 = (vertices[fv[1]].pos - vertices[fv[3]].pos).lengthSq();
                if (d02 <= d13) {
                    out.push_back({fv[0], fv[1], fv[2], fi, f.materialIndex});
                    out.push_back({fv[0], fv[2], fv[3], fi, f.materialIndex});
                } else {
                    out.push_back({fv[1], fv[2], fv[3], fi, f.materialIndex});
                    out.push_back({fv[1], fv[3], fv[0], fi, f.materialIndex});
                }
                continue;
            }
            // Concave quad falls through to ear clipping below so diagonal stays strictly interior!
        }

        // General n-gon (and concave quad) ear clipping in face-plane 2D basis.
        std::vector<uint32_t> poly = fv;
        std::vector<Vec2> pts;
        pts.reserve(poly.size());
        for (uint32_t vi : poly) {
            pts.push_back({vertices[vi].pos.dot(t1), vertices[vi].pos.dot(t2)});
        }

        // Evaluate ear predicates in a translated, unit-size frame.
        const Vec2 origin = pts.front();
        float extent = 0;
        for (auto& point : pts) {
            point = point - origin;
            extent = std::max(extent, point.length());
        }
        if (extent > 0) for (auto& point : pts) point = point / extent;

        auto polyArea = [&]() {
            float a = 0.0f;
            for (size_t i = 0; i < pts.size(); ++i) {
                const auto& p0 = pts[i];
                const auto& p1 = pts[(i + 1) % pts.size()];
                a += p0.x * p1.y - p1.x * p0.y;
            }
            return a;
        };
        float orient = polyArea() >= 0.0f ? 1.0f : -1.0f;

        size_t guard = poly.size() * poly.size() + 8;
        while (poly.size() > 3 && guard-- > 0) {
            bool clipped = false;
            size_t m = poly.size();
            for (size_t i = 0; i < m; ++i) {
                size_t prev = (i + m - 1) % m;
                size_t next = (i + 1) % m;
                Vec2 a = pts[prev], b = pts[i], c = pts[next];
                float cross = ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) * orient;
                if (cross <= 1e-7f) continue;
                if (m == 4) {
                    const Vec2& last = pts[(i+2)%4];
                    if ((last-c).cross(a-c)*orient <= 1e-7f) continue;
                }

                bool contains = false;
                for (size_t j = 0; j < m; ++j) {
                    if (j == prev || j == i || j == next) continue;
                    if (orient > 0.0f) {
                        if (pointInTri2D(pts[j], a, b, c)) { contains = true; break; }
                    } else {
                        if (pointInTri2D(pts[j], a, c, b)) { contains = true; break; }
                    }
                }
                if (!contains) {
                    out.push_back({poly[prev], poly[i], poly[next], fi, f.materialIndex});
                    poly.erase(poly.begin() + static_cast<ptrdiff_t>(i));
                    pts.erase(pts.begin() + static_cast<ptrdiff_t>(i));
                    clipped = true;
                    break;
                }
            }
            if (!clipped) break;
        }
        if (poly.size() >= 3) {
            for (size_t i = 1; i + 1 < poly.size(); ++i) {
                out.push_back({poly[0], poly[i], poly[i + 1], fi, f.materialIndex});
            }
        }
    }
    return out;
}

SplitRenderMesh Mesh::buildSplitRenderMesh() const {
    SplitRenderMesh res;
    ensureTopology();
    auto tris = triangulate();
    if (tris.empty()) return res;

    float cosThresh = std::cos(std::clamp(autoSmoothAngleDeg, 0.0f, 180.0f) * kDegToRad);

    // Precompute face normals (using cached normals if non-zero, otherwise Newell)
    std::vector<Vec3> fNormals(faces.size());
    for (uint32_t fi = 0; fi < static_cast<uint32_t>(faces.size()); ++fi) {
        fNormals[fi] = computeFaceNormal(fi);
    }

    // Compute per-(face, vertex) split smooth normal honoring:
    // - face.smooth || mesh.smoothShading
    // - sharpEdges breaks
    // - autoSmoothAngleDeg crease angle threshold
    struct CornerKey {
        uint32_t vert;
        int32_t nx, ny, nz;
        int32_t uq, vq;
        std::array<float,4> tangent;
        bool operator==(const CornerKey& o) const {
            return vert == o.vert && nx == o.nx && ny == o.ny && nz == o.nz && uq == o.uq && vq == o.vq && tangent==o.tangent;
        }
    };
    struct CornerKeyHash {
        size_t operator()(const CornerKey& k) const {
            size_t h = static_cast<size_t>(k.vert) * 2654435761u;
            h ^= static_cast<size_t>(k.nx) * 73856093u;
            h ^= static_cast<size_t>(k.ny) * 19349663u;
            h ^= static_cast<size_t>(k.nz) * 83492791u;
            h ^= static_cast<size_t>(k.uq) * 49979687u;
            h ^= static_cast<size_t>(k.vq) * 15485863u;
            return h;
        }
    };

    auto computeCornerNormal = [&](uint32_t fi, uint32_t vi) -> Vec3 {
        const Face& f = faces[fi];
        Vec3 fn = fNormals[fi];
        if (!smoothShading && !f.smooth) return fn;

        // Gather all incident faces around vertex vi that are smooth-connected to fi
        const auto& incFaces = vertexFaces(vi);
        if (incFaces.size() <= 1) return fn;

        Vec3 accum = fn;
        std::vector<uint32_t> fan{fi};
        for (size_t i=0; i<fan.size(); ++i) {
            for (uint32_t ei : vertexEdges(vi)) {
                const auto& e = edgesCache_[ei];
                if (e.sharp || e.faces.size()!=2) continue;
                if (e.faces[0]!=fan[i] && e.faces[1]!=fan[i]) continue;
                const auto other = e.faces[0]==fan[i] ? e.faces[1] : e.faces[0];
                if (!smoothShading && !faces[other].smooth) continue;
                if (fNormals[fan[i]].dot(fNormals[other]) < cosThresh) continue;
                if (std::find(fan.begin(), fan.end(), other)!=fan.end()) continue;
                fan.push_back(other);
                accum += fNormals[other];
            }
        }
        return accum.normalized(fn);
    };

    std::unordered_map<CornerKey, uint32_t, CornerKeyHash> vertPool;
    vertPool.reserve(vertices.size() * 2);
    res.vertices.reserve(vertices.size() * 2);
    res.indices.reserve(tris.size() * 3);
    res.triFaceIndex.reserve(tris.size());
    res.triMaterialIndex.reserve(tris.size());

    // Generated side walls often inherit identical UVs on both rings.
    // Give the entire face one local chart if any of its triangles collapses.
    std::vector<bool> needsChart(faces.size());
    for (const auto& tri : tris) {
        const auto& face = faces[tri.faceIndex];
        if (face.corners.size() == face.verts.size()) continue;
        auto ab = vertices[tri.v1].uv - vertices[tri.v0].uv;
        auto ac = vertices[tri.v2].uv - vertices[tri.v0].uv;
        if (std::abs(ab.x*ac.y - ab.y*ac.x) < 1e-12f) needsChart[tri.faceIndex] = true;
    }
    auto getCornerIdx = [&](uint32_t fi, uint32_t vi) -> uint32_t {
        Vec3 cn = computeCornerNormal(fi, vi);
        Vec2 uv = vertices[vi].uv;
        Vec4 tangent{0,0,0,0};
        const auto& face = faces[fi];
        if (face.corners.size() == face.verts.size()) {
            auto index = std::find(face.verts.begin(), face.verts.end(), vi) - face.verts.begin();
            const auto& corner = face.corners[index];
            uv = corner.uv;
            tangent = corner.tangent;
            if (corner.normal.lengthSq() > 1e-12f) cn = corner.normal.normalized();
        } else if (needsChart[fi]) {
            Vec3 n = fNormals[fi];
            Vec3 x = (vertices[face.verts[1]].pos - vertices[face.verts[0]].pos).normalized();
            Vec3 y = n.cross(x).normalized();
            Vec3 d = vertices[vi].pos - vertices[face.verts[0]].pos;
            uv = {d.dot(x), d.dot(y)};
        }
        CornerKey key{
            vi,
            std::bit_cast<int32_t>(cn.x),
            std::bit_cast<int32_t>(cn.y),
            std::bit_cast<int32_t>(cn.z),
            std::bit_cast<int32_t>(uv.x),
            std::bit_cast<int32_t>(uv.y),
            {tangent.x,tangent.y,tangent.z,tangent.w}
        };
        auto it = vertPool.find(key);
        if (it != vertPool.end()) return it->second;
        uint32_t idx = static_cast<uint32_t>(res.vertices.size());
        res.vertices.push_back({vertices[vi].pos, cn, uv, vi, tangent});
        vertPool.emplace(key, idx);
        return idx;
    };

    for (const auto& t : tris) {
        res.indices.push_back(getCornerIdx(t.faceIndex, t.v0));
        res.indices.push_back(getCornerIdx(t.faceIndex, t.v1));
        res.indices.push_back(getCornerIdx(t.faceIndex, t.v2));
        res.triFaceIndex.push_back(t.faceIndex);
        res.triMaterialIndex.push_back(t.materialIndex);
    }

    return res;
}

void Mesh::clearSelection() {
    for (auto& v : vertices) v.selected = false;
    for (auto& f : faces) f.selected = false;
    selectedEdges.clear();
    if (!topologyDirty_) {
        for (auto& e : edgesCache_) e.selected = false;
    }
    ++geometryVersion_;
}

void Mesh::selectAll(SelectMode mode) {
    if (mode == SelectMode::Vertex) {
        for (auto& v : vertices) v.selected = true;
    } else if (mode == SelectMode::Edge) {
        ensureTopology();
        for (auto& e : edgesCache_) {
            e.selected = true;
            selectedEdges.insert(EdgeKey(e.v0, e.v1));
        }
    } else if (mode == SelectMode::Face || mode == SelectMode::Object) {
        for (auto& f : faces) f.selected = true;
    }
    ++geometryVersion_;
}

void Mesh::invertSelection(SelectMode mode) {
    if (mode == SelectMode::Vertex) {
        for (auto& v : vertices) v.selected = !v.selected;
    } else if (mode == SelectMode::Edge) {
        ensureTopology();
        selectedEdges.clear();
        for (auto& e : edgesCache_) {
            e.selected = !e.selected;
            if (e.selected) selectedEdges.insert(EdgeKey(e.v0, e.v1));
        }
    } else if (mode == SelectMode::Face) {
        for (auto& f : faces) f.selected = !f.selected;
    }
    ++geometryVersion_;
}

size_t Mesh::selectedVertexCount() const {
    size_t c = 0;
    for (const auto& v : vertices) if (v.selected) ++c;
    return c;
}

size_t Mesh::selectedEdgeCount() const {
    ensureTopology();
    size_t c = 0;
    for (const auto& e : edgesCache_) if (e.selected) ++c;
    return c;
}

size_t Mesh::selectedFaceCount() const {
    size_t c = 0;
    for (const auto& f : faces) if (f.selected) ++c;
    return c;
}

Vec3 Mesh::selectionCentroid(SelectMode mode) const {
    std::unordered_set<uint32_t> vis;
    if (mode == SelectMode::Vertex) {
        for (uint32_t i = 0; i < vertices.size(); ++i)
            if (vertices[i].selected) vis.insert(i);
    } else if (mode == SelectMode::Edge) {
        for (const auto& e : selectedEdges) {
            if (e.a < vertices.size()) vis.insert(e.a);
            if (e.b < vertices.size()) vis.insert(e.b);
        }
    } else if (mode == SelectMode::Face) {
        for (const auto& f : faces) {
            if (!f.selected) continue;
            for (uint32_t vi : f.verts) {
                if (vi < vertices.size()) vis.insert(vi);
            }
        }
    }
    if (vis.empty()) return bounds().center();
    Vec3 sum{};
    for (uint32_t vi : vis) sum += vertices[vi].pos;
    return sum / static_cast<float>(vis.size());
}

void Mesh::setEdgeSelected(uint32_t a, uint32_t b, bool sel) {
    EdgeKey key(a, b);
    if (sel) selectedEdges.insert(key);
    else selectedEdges.erase(key);
    if (!topologyDirty_) {
        auto it = edgeMapCache_.find(key);
        if (it != edgeMapCache_.end()) edgesCache_[it->second].selected = sel;
    }
    ++geometryVersion_;
}

bool Mesh::isEdgeSelected(uint32_t a, uint32_t b) const {
    return selectedEdges.count(EdgeKey(a, b)) > 0;
}

void Mesh::setEdgeSharp(uint32_t a, uint32_t b, bool sharp) {
    EdgeKey key(a, b);
    if (sharp) sharpEdges.insert(key);
    else sharpEdges.erase(key);
    if (!topologyDirty_) {
        auto it = edgeMapCache_.find(key);
        if (it != edgeMapCache_.end()) edgesCache_[it->second].sharp = sharp;
    }
    ++geometryVersion_;
}

bool Mesh::isEdgeSharp(uint32_t a, uint32_t b) const {
    return sharpEdges.count(EdgeKey(a, b)) > 0;
}

void Mesh::setEdgeCrease(uint32_t a, uint32_t b, float crease) {
    EdgeKey key(a, b);
    float c = std::clamp(crease, 0.0f, 1.0f);
    if (c <= 1e-4f) edgeCreases.erase(key);
    else edgeCreases[key] = c;
    if (!topologyDirty_) {
        auto it = edgeMapCache_.find(key);
        if (it != edgeMapCache_.end()) edgesCache_[it->second].crease = c;
    }
    ++geometryVersion_;
}

float Mesh::edgeCrease(uint32_t a, uint32_t b) const {
    auto it = edgeCreases.find(EdgeKey(a, b));
    return (it != edgeCreases.end()) ? it->second : 0.0f;
}

void Mesh::compact(std::vector<int32_t>* oldToNew) {
    // Strip consecutive duplicates inside each face and drop degenerate faces.
    for (auto& f : faces) {
        std::vector<uint32_t> cleaned;
        cleaned.reserve(f.verts.size());
        const bool hasCorners = f.corners.size() == f.verts.size();
        for (size_t k = 0; k < f.verts.size(); ++k) {
            auto vi = f.verts[k];
            if (vi >= vertices.size()) { cleaned.clear(); break; }
            if (!cleaned.empty() && cleaned.back() == vi) continue;
            if (hasCorners) f.corners[cleaned.size()] = f.corners[k];
            cleaned.push_back(vi);
        }
        if (cleaned.size() >= 2 && cleaned.front() == cleaned.back()) cleaned.pop_back();
        f.corners.resize(hasCorners ? cleaned.size() : 0);
        f.verts = std::move(cleaned);
    }

    faces.erase(
        std::remove_if(faces.begin(), faces.end(), [&](const Face& f) {
            if (f.verts.size() < 3) return true;
            // Reject faces containing duplicate non-adjacent vertices
            for (size_t i = 0; i < f.verts.size(); ++i) {
                for (size_t j = i + 1; j < f.verts.size(); ++j) {
                    if (f.verts[i] == f.verts[j]) return true;
                }
            }
            return false;
        }),
        faces.end()
    );

    std::vector<int32_t> remap(vertices.size(), -1);
    std::vector<Vertex> newVerts;
    newVerts.reserve(vertices.size());

    for (auto& f : faces) {
        for (uint32_t& vi : f.verts) {
            if (remap[vi] < 0) {
                remap[vi] = static_cast<int32_t>(newVerts.size());
                newVerts.push_back(vertices[vi]);
            }
            vi = static_cast<uint32_t>(remap[vi]);
        }
    }

    auto remapEdgeSet = [&](const std::unordered_set<EdgeKey, EdgeKeyHash>& src) {
        std::unordered_set<EdgeKey, EdgeKeyHash> dst;
        for (const auto& ek : src) {
            if (ek.a < remap.size() && ek.b < remap.size() && remap[ek.a] >= 0 && remap[ek.b] >= 0 && remap[ek.a] != remap[ek.b]) {
                dst.insert(EdgeKey(static_cast<uint32_t>(remap[ek.a]), static_cast<uint32_t>(remap[ek.b])));
            }
        }
        return dst;
    };

    std::unordered_map<EdgeKey, float, EdgeKeyHash> newCreases;
    for (const auto& [ek, val] : edgeCreases) {
        if (ek.a < remap.size() && ek.b < remap.size() && remap[ek.a] >= 0 && remap[ek.b] >= 0 && remap[ek.a] != remap[ek.b]) {
            newCreases[EdgeKey(static_cast<uint32_t>(remap[ek.a]), static_cast<uint32_t>(remap[ek.b]))] = val;
        }
    }

    vertices = std::move(newVerts);
    selectedEdges = remapEdgeSet(selectedEdges);
    sharpEdges = remapEdgeSet(sharpEdges);
    edgeCreases = std::move(newCreases);
    if (oldToNew) *oldToNew = std::move(remap);
    markTopologyDirty();
    recomputeNormals();
}

bool Mesh::isValid() const {
    for (const auto& v : vertices) {
        if (!v.pos.isFinite()) return false;
    }
    for (const auto& f : faces) {
        if (f.verts.size() < 3) return false;
        for (size_t i = 0; i < f.verts.size(); ++i) {
            uint32_t vi = f.verts[i];
            if (vi >= vertices.size()) return false;
            for (size_t j = i + 1; j < f.verts.size(); ++j) {
                if (vi == f.verts[j]) return false;
            }
        }
    }
    return true;
}

MeshDiagnostics Mesh::diagnose(const Mat4* world) const {
    MeshDiagnostics d;
    d.valid = !evaluationFailed;
    d.vertexCount = static_cast<uint32_t>(vertices.size());
    d.faceCount = static_cast<uint32_t>(faces.size());

    for (const auto& v : vertices) {
        if (!v.pos.isFinite()) {
            d.hasNaN = true;
            d.valid = false;
        }
    }

    for (uint32_t fi = 0; fi < static_cast<uint32_t>(faces.size()); ++fi) {
        const auto& fv = faces[fi].verts;
        if (fv.size() < 3) {
            ++d.degenerateFaceCount;
            d.valid = false;
            continue;
        }
        bool dupOrOob = false;
        for (size_t i = 0; i < fv.size(); ++i) {
            if (fv[i] >= vertices.size()) { dupOrOob = true; break; }
            for (size_t j = i + 1; j < fv.size(); ++j) {
                if (fv[i] == fv[j]) { dupOrOob = true; break; }
            }
            if (dupOrOob) break;
        }
        if (dupOrOob) {
            ++d.degenerateFaceCount;
            d.valid = false;
            continue;
        }
        float area = computeFaceArea(fi);
        if (!(area > 0)) ++d.degenerateFaceCount;
        d.triangleCount += static_cast<uint32_t>(fv.size() - 2);
        if (fv.size() == 4) ++d.quadCount;
        else if (fv.size() > 4) ++d.ngonCount;
    }

    ensureTopology();
    d.edgeCount = static_cast<uint32_t>(edgesCache_.size());
    std::vector<int> direction(edgesCache_.size());
    for (const auto& f : faces) {
        for (size_t i=0; i<f.verts.size(); ++i) {
            auto a=f.verts[i], b=f.verts[(i+1)%f.verts.size()];
            auto it = edgeMapCache_.find(EdgeKey(a,b));
            if (it != edgeMapCache_.end()) direction[it->second] += a < b ? 1 : -1;
        }
    }
    for (size_t i=0; i<edgesCache_.size(); ++i) {
        const auto& e = edgesCache_[i];
        if (e.faces.size() == 1) ++d.boundaryEdgeCount;
        else if (e.faces.size() > 2 || direction[i] != 0) ++d.nonManifoldEdgeCount;
    }

    // Two closed fans touching only at a vertex are not a manifold.
    std::vector<uint32_t> visited(faces.size(),UINT32_MAX), queue;
    for (uint32_t vi=0; vi<vertices.size(); ++vi) {
        const auto& incident = vertexFacesCache_[vi];
        if (incident.empty()) continue;
        queue.assign(1,incident.front());
        visited[incident.front()] = vi;
        for (size_t i=0; i<queue.size(); ++i) {
            for (auto edge : vertexEdgesCache_[vi]) {
                const auto& pair = edgesCache_[edge].faces;
                if (pair.size()!=2 || (pair[0]!=queue[i] && pair[1]!=queue[i])) continue;
                auto other = pair[0]==queue[i] ? pair[1] : pair[0];
                if (visited[other] != vi) {
                    visited[other] = vi;
                    queue.push_back(other);
                }
            }
        }
        if (queue.size() != incident.size()) ++d.nonManifoldVertexCount;
    }
    double area = 0, volume = 0;
    auto triangles = triangulate();
    if (triangles.size() != d.triangleCount) d.valid = false;
    for (const auto& t : triangles) {
        Vec3 a = vertices[t.v0].pos;
        Vec3 u = vertices[t.v1].pos - a, v = vertices[t.v2].pos - a;
        if (world) {
            a = world->transformVector(a - vertices.front().pos);
            u = world->transformVector(u);
            v = world->transformVector(v);
        }
        Vec3 normal = u.cross(v);
        if (!(normal.lengthSq()>0)) ++d.degenerateFaceCount;
        area += normal.length() * .5;
        volume += a.dot(normal) / 6.0;
    }
    d.surfaceArea = float(area);
    d.manifold = (d.nonManifoldVertexCount == 0 && d.nonManifoldEdgeCount == 0 && d.degenerateFaceCount == 0 && d.valid);
    d.watertight = (d.manifold && d.boundaryEdgeCount == 0 && d.faceCount >= 4);
    d.eulerCharacteristic = static_cast<int32_t>(d.vertexCount) - static_cast<int32_t>(d.edgeCount) + static_cast<int32_t>(d.faceCount);
    d.signedVolume = d.valid ? float(volume) : 0.0f;
    return d;
}

uint32_t Mesh::repair() {
    uint32_t fixed = 0;
    for (auto& v : vertices) {
        if (!v.pos.isFinite()) {
            v.pos = {};
            ++fixed;
        }
        if (!v.uv.isFinite()) v.uv = {};
    }
    size_t oldF = faces.size();
    compact();
    if (faces.size() < oldF) fixed += static_cast<uint32_t>(oldF - faces.size());
    return fixed;
}

float Mesh::surfaceArea() const {
    double total = 0;
    for (const auto& t : triangulate()) {
        auto a=vertices[t.v0].pos;
        total += (vertices[t.v1].pos-a).cross(vertices[t.v2].pos-a).length()*.5;
    }
    return static_cast<float>(total);
}

float Mesh::signedVolume() const {
    auto tris = triangulate();
    double vol = 0.0;
    for (const auto& t : tris) {
        const Vec3& a = vertices[t.v0].pos;
        const Vec3& b = vertices[t.v1].pos;
        const Vec3& c = vertices[t.v2].pos;
        vol += static_cast<double>(a.dot(b.cross(c))) / 6.0;
    }
    return static_cast<float>(vol);
}

void Face::reverseWinding(bool invertNormals) {
    std::reverse(verts.begin(), verts.end());
    std::reverse(corners.begin(), corners.end());
    if (invertNormals) {
        for (auto& c : corners) {
            c.normal = -c.normal;
            c.tangent.w = -c.tangent.w;
        }
    }
}

void Face::transformCorners(const Mat4& matrix, const Mat4& normalMatrix, bool reflected) {
    for (auto& c : corners) {
        c.normal = normalMatrix.transformVector(c.normal).normalized({0,0,0});
        Vec3 t = matrix.transformVector({c.tangent.x, c.tangent.y, c.tangent.z}).normalized({0,0,0});
        c.tangent = {t.x, t.y, t.z, reflected ? -c.tangent.w : c.tangent.w};
    }
    if (reflected) reverseWinding(false);
}

void Mesh::append(const Mesh& other, const Mat4& xform, uint32_t materialOffset) {
    uint32_t baseV = static_cast<uint32_t>(vertices.size());
    vertices.reserve(vertices.size() + other.vertices.size());
    faces.reserve(faces.size() + other.faces.size());

    bool flipWinding = (xform.determinant3x3() < 0.0f);

    for (const auto& v : other.vertices) {
        Vertex nv;
        nv.pos = xform.transformPoint(v.pos);
        nv.uv = v.uv;
        nv.selected = false;
        vertices.push_back(nv);
    }
    const Mat4 normals = xform.inverse().transpose();
    for (const auto& f : other.faces) {
        Face nf = f;
        for (auto& vi : nf.verts) vi += baseV;
        nf.transformCorners(xform, normals, flipWinding);
        nf.materialIndex += materialOffset;
        nf.selected = false;
        faces.push_back(std::move(nf));
    }
    for (const auto& ek : other.sharpEdges) {
        sharpEdges.insert(EdgeKey(baseV + ek.a, baseV + ek.b));
    }
    for (const auto& [ek, c] : other.edgeCreases) {
        edgeCreases[EdgeKey(baseV + ek.a, baseV + ek.b)] = c;
    }
    markTopologyDirty();
    recomputeNormals();
}

void Mesh::projectUVs(UVProjection mode, float scale) {
    if (vertices.empty()) return;
    float s = std::max(scale, 1e-4f);
    AABB box = bounds();
    Vec3 c = box.center();
    Vec3 sz = box.size();
    float maxExt = std::max({sz.x, sz.y, sz.z, 1e-4f});

    recomputeNormals();

    for (auto& v : vertices) {
        Vec3 rel = v.pos - c;
        switch (mode) {
            case UVProjection::Box: {
                Vec3 an{std::fabs(v.normal.x), std::fabs(v.normal.y), std::fabs(v.normal.z)};
                if (an.x >= an.y && an.x >= an.z) {
                    v.uv = {(rel.z / maxExt + 0.5f) * s, (rel.y / maxExt + 0.5f) * s};
                } else if (an.y >= an.x && an.y >= an.z) {
                    v.uv = {(rel.x / maxExt + 0.5f) * s, (rel.z / maxExt + 0.5f) * s};
                } else {
                    v.uv = {(rel.x / maxExt + 0.5f) * s, (rel.y / maxExt + 0.5f) * s};
                }
                break;
            }
            case UVProjection::Planar:
                v.uv = {(rel.x / maxExt + 0.5f) * s, (rel.z / maxExt + 0.5f) * s};
                break;
            case UVProjection::Cylindrical: {
                float u = (std::atan2(rel.z, rel.x) / kTwoPi + 0.5f) * s;
                float vv = ((rel.y / std::max(sz.y, 1e-4f)) + 0.5f) * s;
                v.uv = {u, vv};
                break;
            }
            case UVProjection::Spherical: {
                Vec3 dir = rel.normalized({0.0f, 1.0f, 0.0f});
                float u = (std::atan2(dir.z, dir.x) / kTwoPi + 0.5f) * s;
                float vv = (std::asin(std::clamp(dir.y, -1.0f, 1.0f)) / kPi + 0.5f) * s;
                v.uv = {u, vv};
                break;
            }
        }
    }
    for (auto& face : faces) {
        face.corners.resize(face.verts.size());
        const Vec3 n = face.normal;
        float lo = s, hi = 0;
        for (size_t i=0; i<face.verts.size(); ++i) {
            auto& uv = face.corners[i].uv;
            const auto& vertex = vertices[face.verts[i]];
            uv = vertex.uv;
            if (mode == UVProjection::Box) {
                Vec3 d = (vertex.pos-c)/maxExt;
                int axis = std::abs(n.x)>std::abs(n.y) ? 0 : 1;
                if (std::abs(n.z)>std::abs(n[axis])) axis=2;
                uv = {(d[(axis+1)%3]+.5f)*s, (d[(axis+2)%3]+.5f)*s};
            }
            lo = std::min(lo,uv.x);
            hi = std::max(hi,uv.x);
        }
        if ((mode == UVProjection::Spherical || mode == UVProjection::Cylindrical) && hi-lo>s*.5f)
            for (auto& corner : face.corners) if (corner.uv.x < s*.5f) corner.uv.x += s;
    }
    ++geometryVersion_;
}

void Mesh::tagSourceFaces() {
    for (uint32_t fi = 0; fi < static_cast<uint32_t>(faces.size()); ++fi) {
        faces[fi].sourceFaceId = fi;
    }
}

size_t Mesh::triangleCount() const {
    size_t tris = 0;
    for (const auto& f : faces) {
        if (f.verts.size() >= 3) tris += (f.verts.size() - 2);
    }
    return tris;
}

size_t Mesh::quadCount() const {
    size_t q = 0;
    for (const auto& f : faces) if (f.verts.size() == 4) ++q;
    return q;
}

} // namespace tmesh
