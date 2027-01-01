#include "thumbmesh/mesh.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace tmesh {

uint32_t Mesh::addVertex(const Vec3& pos, bool selected) {
    Vertex v;
    v.pos = pos;
    v.selected = selected;
    vertices.push_back(v);
    topologyDirty_ = true;
    return static_cast<uint32_t>(vertices.size() - 1);
}

uint32_t Mesh::addFace(const std::vector<uint32_t>& verts, uint32_t materialIndex, bool selected) {
    Face f;
    f.verts = verts;
    f.materialIndex = materialIndex;
    f.selected = selected;
    faces.push_back(std::move(f));
    topologyDirty_ = true;
    return static_cast<uint32_t>(faces.size() - 1);
}

void Mesh::clear() {
    vertices.clear();
    faces.clear();
    selectedEdges.clear();
    edgesCache_.clear();
    topologyDirty_ = true;
}

void Mesh::markTopologyDirty() {
    topologyDirty_ = true;
}

void Mesh::ensureTopology() const {
    if (!topologyDirty_) return;
    edgesCache_.clear();

    std::unordered_map<EdgeKey, uint32_t, EdgeKeyHash> edgeMap;
    edgeMap.reserve(faces.size() * 2);

    for (uint32_t fi = 0; fi < static_cast<uint32_t>(faces.size()); ++fi) {
        const auto& fv = faces[fi].verts;
        if (fv.size() < 3) continue;
        for (size_t i = 0; i < fv.size(); ++i) {
            uint32_t a = fv[i];
            uint32_t b = fv[(i + 1) % fv.size()];
            if (a == b) continue;
            EdgeKey key(a, b);
            auto it = edgeMap.find(key);
            if (it == edgeMap.end()) {
                uint32_t ei = static_cast<uint32_t>(edgesCache_.size());
                DerivedEdge e;
                e.v0 = key.a;
                e.v1 = key.b;
                e.faces.push_back(fi);
                e.selected = selectedEdges.count(key) > 0;
                edgesCache_.push_back(std::move(e));
                edgeMap.emplace(key, ei);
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
    EdgeKey key(a, b);
    for (size_t i = 0; i < edgesCache_.size(); ++i) {
        if (edgesCache_[i].v0 == key.a && edgesCache_[i].v1 == key.b) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

Vec3 Mesh::computeFaceNormal(uint32_t faceIdx) const {
    const auto& fv = faces[faceIdx].verts;
    if (fv.size() < 3) return {0.0f, 1.0f, 0.0f};
    // Newell's method handles arbitrary non-planar quads & n-gons cleanly.
    Vec3 n{};
    for (size_t i = 0; i < fv.size(); ++i) {
        const Vec3& curr = vertices[fv[i]].pos;
        const Vec3& next = vertices[fv[(i + 1) % fv.size()]].pos;
        n.x += (curr.y - next.y) * (curr.z + next.z);
        n.y += (curr.z - next.z) * (curr.x + next.x);
        n.z += (curr.x - next.x) * (curr.y + next.y);
    }
    return n.normalized({0.0f, 1.0f, 0.0f});
}

Vec3 Mesh::computeFaceCenter(uint32_t faceIdx) const {
    const auto& fv = faces[faceIdx].verts;
    if (fv.empty()) return {};
    Vec3 sum{};
    for (uint32_t vi : fv) sum += vertices[vi].pos;
    return sum / static_cast<float>(fv.size());
}

void Mesh::recomputeNormals() {
    for (auto& v : vertices) v.normal = {};
    for (uint32_t fi = 0; fi < static_cast<uint32_t>(faces.size()); ++fi) {
        Vec3 fn = computeFaceNormal(fi);
        faces[fi].normal = fn;
        for (uint32_t vi : faces[fi].verts) {
            if (vi < vertices.size()) vertices[vi].normal += fn;
        }
    }
    for (auto& v : vertices) {
        v.normal = v.normal.normalized({0.0f, 1.0f, 0.0f});
    }
}

AABB Mesh::bounds() const {
    AABB box;
    for (const auto& v : vertices) box.expand(v.pos);
    return box;
}

namespace {

bool pointInTri2D(const Vec2& p, const Vec2& a, const Vec2& b, const Vec2& c) {
    auto cross2 = [](const Vec2& u, const Vec2& v) { return u.x * v.y - u.y * v.x; };
    float c1 = cross2(b - a, p - a);
    float c2 = cross2(c - b, p - b);
    float c3 = cross2(a - c, p - c);
    return c1 >= -1e-6f && c2 >= -1e-6f && c3 >= -1e-6f;
}

} // namespace

std::vector<RenderTriangle> Mesh::triangulate() const {
    std::vector<RenderTriangle> out;
    out.reserve(faces.size() * 2);

    for (uint32_t fi = 0; fi < static_cast<uint32_t>(faces.size()); ++fi) {
        const auto& f = faces[fi];
        const auto& fv = f.verts;
        if (fv.size() < 3) continue;

        if (fv.size() == 3) {
            out.push_back({fv[0], fv[1], fv[2], fi, f.materialIndex});
            continue;
        }
        if (fv.size() == 4) {
            // Split along shorter diagonal for better quad shading.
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

        // General n-gon ear clipping in face-plane 2D basis.
        Vec3 n = computeFaceNormal(fi);
        Vec3 ref = (std::fabs(n.y) < 0.9f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
        Vec3 t1 = ref.cross(n).normalized();
        Vec3 t2 = n.cross(t1).normalized();

        std::vector<uint32_t> poly = fv;
        std::vector<Vec2> pts;
        pts.reserve(poly.size());
        for (uint32_t vi : poly) {
            pts.push_back({vertices[vi].pos.dot(t1), vertices[vi].pos.dot(t2)});
        }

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

                bool contains = false;
                for (size_t j = 0; j < m; ++j) {
                    if (j == prev || j == i || j == next) continue;
                    Vec2 p = orient > 0.0f ? pts[j] : Vec2{pts[j].x, pts[j].y};
                    if (orient > 0.0f) {
                        if (pointInTri2D(p, a, b, c)) { contains = true; break; }
                    } else {
                        if (pointInTri2D(p, a, c, b)) { contains = true; break; }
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

void Mesh::clearSelection() {
    for (auto& v : vertices) v.selected = false;
    for (auto& f : faces) f.selected = false;
    selectedEdges.clear();
    if (!topologyDirty_) {
        for (auto& e : edgesCache_) e.selected = false;
    }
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
            for (uint32_t vi : f.verts) vis.insert(vi);
        }
    }
    if (vis.empty()) return bounds().center();
    Vec3 sum{};
    for (uint32_t vi : vis) sum += vertices[vi].pos;
    return sum / static_cast<float>(vis.size());
}

void Mesh::compact() {
    // Drop degenerate faces first.
    faces.erase(
        std::remove_if(faces.begin(), faces.end(), [&](const Face& f) {
            if (f.verts.size() < 3) return true;
            for (uint32_t vi : f.verts) if (vi >= vertices.size()) return true;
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

    std::unordered_set<EdgeKey, EdgeKeyHash> newSelEdges;
    for (const auto& ek : selectedEdges) {
        if (ek.a < remap.size() && ek.b < remap.size() && remap[ek.a] >= 0 && remap[ek.b] >= 0) {
            newSelEdges.insert(EdgeKey(static_cast<uint32_t>(remap[ek.a]), static_cast<uint32_t>(remap[ek.b])));
        }
    }

    vertices = std::move(newVerts);
    selectedEdges = std::move(newSelEdges);
    topologyDirty_ = true;
    recomputeNormals();
}

void Mesh::setEdgeSelected(uint32_t a, uint32_t b, bool sel) {
    EdgeKey key(a, b);
    if (sel) selectedEdges.insert(key);
    else selectedEdges.erase(key);
    if (!topologyDirty_) {
        for (auto& e : edgesCache_) {
            if (e.v0 == key.a && e.v1 == key.b) {
                e.selected = sel;
                break;
            }
        }
    }
}

bool Mesh::isEdgeSelected(uint32_t a, uint32_t b) const {
    return selectedEdges.count(EdgeKey(a, b)) > 0;
}

bool Mesh::isValid() const {
    for (const auto& f : faces) {
        if (f.verts.size() < 3) return false;
        for (uint32_t vi : f.verts) {
            if (vi >= vertices.size()) return false;
        }
    }
    return true;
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

void Mesh::append(const Mesh& other, const Mat4& xform, uint32_t materialOffset) {
    uint32_t baseV = static_cast<uint32_t>(vertices.size());
    vertices.reserve(vertices.size() + other.vertices.size());
    faces.reserve(faces.size() + other.faces.size());

    for (const auto& v : other.vertices) {
        Vertex nv;
        nv.pos = xform.transformPoint(v.pos);
        nv.selected = false;
        vertices.push_back(nv);
    }
    for (const auto& f : other.faces) {
        Face nf;
        nf.verts.reserve(f.verts.size());
        for (uint32_t vi : f.verts) nf.verts.push_back(baseV + vi);
        nf.materialIndex = f.materialIndex + materialOffset;
        nf.selected = false;
        faces.push_back(std::move(nf));
    }
    topologyDirty_ = true;
    recomputeNormals();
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
