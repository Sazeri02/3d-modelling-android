#include "thumbmesh/modifiers.hpp"
#include "thumbmesh/ops.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>

namespace tmesh {

namespace {

// --- CSG BSP Tree implementation (inspired by classic csg.js) ---

constexpr float kCsgEps = 1e-4f;

struct CsgVertex {
    Vec3 pos;
    Vec3 normal;
};

struct CsgPolygon {
    std::vector<CsgVertex> vertices;
    uint32_t materialIndex = 0;
    Vec3 planeNormal{};
    float planeW = 0.0f;

    void computePlane() {
        if (vertices.size() < 3) return;
        Vec3 n{};
        for (size_t i = 0; i < vertices.size(); ++i) {
            const Vec3& a = vertices[i].pos;
            const Vec3& b = vertices[(i + 1) % vertices.size()].pos;
            n.x += (a.y - b.y) * (a.z + b.z);
            n.y += (a.z - b.z) * (a.x + b.x);
            n.z += (a.x - b.x) * (a.y + b.y);
        }
        planeNormal = n.normalized({0, 1, 0});
        planeW = planeNormal.dot(vertices[0].pos);
    }

    void flip() {
        std::reverse(vertices.begin(), vertices.end());
        for (auto& v : vertices) v.normal = -v.normal;
        planeNormal = -planeNormal;
        planeW = -planeW;
    }
};

struct CsgPlane {
    Vec3 normal{};
    float w = 0.0f;

    void flip() { normal = -normal; w = -w; }

    void splitPolygon(
        const CsgPolygon& poly,
        std::vector<CsgPolygon>& coplanarFront,
        std::vector<CsgPolygon>& coplanarBack,
        std::vector<CsgPolygon>& front,
        std::vector<CsgPolygon>& back
    ) const {
        enum { COPLANAR = 0, FRONT = 1, BACK = 2, SPANNING = 3 };
        int polyType = 0;
        std::vector<int> types(poly.vertices.size(), COPLANAR);

        for (size_t i = 0; i < poly.vertices.size(); ++i) {
            float t = normal.dot(poly.vertices[i].pos) - w;
            int type = (t < -kCsgEps) ? BACK : (t > kCsgEps ? FRONT : COPLANAR);
            polyType |= type;
            types[i] = type;
        }

        switch (polyType) {
            case COPLANAR:
                if (normal.dot(poly.planeNormal) > 0.0f) coplanarFront.push_back(poly);
                else coplanarBack.push_back(poly);
                break;
            case FRONT:
                front.push_back(poly);
                break;
            case BACK:
                back.push_back(poly);
                break;
            case SPANNING: {
                std::vector<CsgVertex> f, b;
                size_t n = poly.vertices.size();
                for (size_t i = 0; i < n; ++i) {
                    size_t j = (i + 1) % n;
                    int ti = types[i], tj = types[j];
                    const CsgVertex& vi = poly.vertices[i];
                    const CsgVertex& vj = poly.vertices[j];
                    if (ti != BACK) f.push_back(vi);
                    if (ti != FRONT) b.push_back(vi);
                    if ((ti | tj) == SPANNING) {
                        float denom = normal.dot(vj.pos - vi.pos);
                        float t = (std::fabs(denom) > 1e-8f) ? ((w - normal.dot(vi.pos)) / denom) : 0.5f;
                        t = std::clamp(t, 0.0f, 1.0f);
                        CsgVertex mid{
                            lerp(vi.pos, vj.pos, t),
                            lerp(vi.normal, vj.normal, t).normalized(poly.planeNormal)
                        };
                        f.push_back(mid);
                        b.push_back(mid);
                    }
                }
                if (f.size() >= 3) {
                    CsgPolygon fp;
                    fp.vertices = std::move(f);
                    fp.materialIndex = poly.materialIndex;
                    fp.computePlane();
                    front.push_back(std::move(fp));
                }
                if (b.size() >= 3) {
                    CsgPolygon bp;
                    bp.vertices = std::move(b);
                    bp.materialIndex = poly.materialIndex;
                    bp.computePlane();
                    back.push_back(std::move(bp));
                }
                break;
            }
        }
    }
};

struct CsgNode {
    CsgPlane plane;
    std::unique_ptr<CsgNode> front;
    std::unique_ptr<CsgNode> back;
    std::vector<CsgPolygon> polygons;
    bool hasPlane = false;

    void build(const std::vector<CsgPolygon>& polys, int depth = 0) {
        if (polys.empty() || depth > 48) {
            for (const auto& p : polys) polygons.push_back(p);
            return;
        }
        if (!hasPlane) {
            plane.normal = polys[0].planeNormal;
            plane.w = polys[0].planeW;
            hasPlane = true;
        }
        std::vector<CsgPolygon> fList, bList;
        for (const auto& p : polys) {
            plane.splitPolygon(p, polygons, polygons, fList, bList);
        }
        if (!fList.empty()) {
            if (!front) front = std::make_unique<CsgNode>();
            front->build(fList, depth + 1);
        }
        if (!bList.empty()) {
            if (!back) back = std::make_unique<CsgNode>();
            back->build(bList, depth + 1);
        }
    }

    void invert() {
        for (auto& p : polygons) p.flip();
        plane.flip();
        if (front) front->invert();
        if (back) back->invert();
        std::swap(front, back);
    }

    std::vector<CsgPolygon> clipPolygons(const std::vector<CsgPolygon>& polys) const {
        if (!hasPlane) return polys;
        std::vector<CsgPolygon> fList, bList;
        for (const auto& p : polys) {
            plane.splitPolygon(p, fList, bList, fList, bList);
        }
        if (front) fList = front->clipPolygons(fList);
        if (back) bList = back->clipPolygons(bList);
        else bList.clear();
        fList.insert(fList.end(), bList.begin(), bList.end());
        return fList;
    }

    void clipTo(const CsgNode& other) {
        polygons = other.clipPolygons(polygons);
        if (front) front->clipTo(other);
        if (back) back->clipTo(other);
    }

    void allPolygons(std::vector<CsgPolygon>& out) const {
        out.insert(out.end(), polygons.begin(), polygons.end());
        if (front) front->allPolygons(out);
        if (back) back->allPolygons(out);
    }
};

std::vector<CsgPolygon> meshToCsgPolygons(const Mesh& mesh) {
    std::vector<CsgPolygon> polys;
    auto tris = mesh.triangulate();
    polys.reserve(tris.size());
    for (const auto& t : tris) {
        CsgPolygon p;
        p.materialIndex = t.materialIndex;
        p.vertices = {
            {mesh.vertices[t.v0].pos, mesh.vertices[t.v0].normal},
            {mesh.vertices[t.v1].pos, mesh.vertices[t.v1].normal},
            {mesh.vertices[t.v2].pos, mesh.vertices[t.v2].normal}
        };
        p.computePlane();
        if (p.planeNormal.lengthSq() > 0.1f) {
            polys.push_back(std::move(p));
        }
    }
    return polys;
}

Mesh csgPolygonsToMesh(const std::vector<CsgPolygon>& polys) {
    Mesh out;
    struct QuantKey {
        int64_t x, y, z;
        bool operator==(const QuantKey& o) const { return x == o.x && y == o.y && z == o.z; }
    };
    struct QuantHash {
        size_t operator()(const QuantKey& k) const {
            return (static_cast<size_t>(k.x) * 73856093u) ^
                   (static_cast<size_t>(k.y) * 19349663u) ^
                   (static_cast<size_t>(k.z) * 83492791u);
        }
    };
    std::unordered_map<QuantKey, uint32_t, QuantHash> vMap;
    auto getVert = [&](const Vec3& p) -> uint32_t {
        QuantKey k{
            static_cast<int64_t>(std::llround(p.x * 10000.0)),
            static_cast<int64_t>(std::llround(p.y * 10000.0)),
            static_cast<int64_t>(std::llround(p.z * 10000.0))
        };
        auto it = vMap.find(k);
        if (it != vMap.end()) return it->second;
        uint32_t idx = out.addVertex(p);
        vMap.emplace(k, idx);
        return idx;
    };

    for (const auto& p : polys) {
        if (p.vertices.size() < 3) continue;
        std::vector<uint32_t> fv;
        fv.reserve(p.vertices.size());
        for (const auto& v : p.vertices) {
            uint32_t idx = getVert(v.pos);
            if (fv.empty() || fv.back() != idx) fv.push_back(idx);
        }
        if (fv.size() >= 2 && fv.front() == fv.back()) fv.pop_back();
        if (fv.size() >= 3) {
            out.addFace(fv, p.materialIndex, false);
        }
    }
    out.compact();
    return out;
}

Mesh mirrorSingleAxis(const Mesh& input, int axis, bool clip, float mergeThreshold) {
    Mesh out = input;
    for (auto& v : out.vertices) {
        if (clip && v.pos[axis] < 0.0f) v.pos[axis] = 0.0f;
    }

    uint32_t baseV = static_cast<uint32_t>(out.vertices.size());
    std::vector<uint32_t> remap(baseV);

    for (uint32_t i = 0; i < baseV; ++i) {
        Vec3 p = out.vertices[i].pos;
        if (std::fabs(p[axis]) <= mergeThreshold) {
            out.vertices[i].pos[axis] = 0.0f;
            remap[i] = i;
        } else {
            p[axis] = -p[axis];
            remap[i] = out.addVertex(p, false);
        }
    }

    size_t origFaces = out.faces.size();
    for (size_t fi = 0; fi < origFaces; ++fi) {
        const auto& f = out.faces[fi];
        std::vector<uint32_t> mv;
        mv.reserve(f.verts.size());
        for (auto it = f.verts.rbegin(); it != f.verts.rend(); ++it) {
            mv.push_back(remap[*it]);
        }
        // Skip degenerate faces collapsed completely onto symmetry plane.
        bool allOnPlane = true;
        for (uint32_t vi : mv) {
            if (std::fabs(out.vertices[vi].pos[axis]) > mergeThreshold) {
                allOnPlane = false;
                break;
            }
        }
        if (!allOnPlane) {
            out.addFace(mv, f.materialIndex, false);
        }
    }
    out.markTopologyDirty();
    out.recomputeNormals();
    return out;
}

} // namespace

Mesh applyMirrorModifier(const Mesh& input, bool mx, bool my, bool mz, bool clip, float mergeThreshold) {
    Mesh m = input;
    if (mx) m = mirrorSingleAxis(m, 0, clip, mergeThreshold);
    if (my) m = mirrorSingleAxis(m, 1, clip, mergeThreshold);
    if (mz) m = mirrorSingleAxis(m, 2, clip, mergeThreshold);
    return m;
}

Mesh applyArrayModifier(const Mesh& input, int count, const Vec3& offset, const Vec3& rotDeg) {
    int n = std::clamp(count, 1, 24);
    Mesh out;
    Quat stepQ = Quat::fromEulerDegrees(rotDeg);
    Quat curQ = Quat::identity();
    Vec3 curOffset{};

    for (int i = 0; i < n; ++i) {
        Mat4 xform = Mat4::trs(curOffset, curQ, {1.0f, 1.0f, 1.0f});
        out.append(input, xform, 0);
        curOffset += offset;
        curQ = (curQ * stepQ).normalized();
    }
    return out;
}

Mesh computeBooleanCSG(const Mesh& a, const Mesh& b, BooleanOp op) {
    auto polyA = meshToCsgPolygons(a);
    auto polyB = meshToCsgPolygons(b);
    if (polyA.empty()) return b;
    if (polyB.empty()) return a;

    CsgNode nodeA, nodeB;
    nodeA.build(polyA);
    nodeB.build(polyB);

    if (op == BooleanOp::Union) {
        nodeA.clipTo(nodeB);
        nodeB.clipTo(nodeA);
        nodeB.invert();
        nodeB.clipTo(nodeA);
        nodeB.invert();
        std::vector<CsgPolygon> merged;
        nodeA.allPolygons(merged);
        nodeB.allPolygons(merged);
        nodeA.build(merged);
    } else if (op == BooleanOp::Subtract) {
        nodeA.invert();
        nodeA.clipTo(nodeB);
        nodeB.clipTo(nodeA);
        nodeB.invert();
        nodeB.clipTo(nodeA);
        nodeB.invert();
        std::vector<CsgPolygon> merged;
        nodeB.allPolygons(merged);
        nodeA.build(merged);
        nodeA.invert();
    } else { // Intersect
        nodeA.invert();
        nodeB.clipTo(nodeA);
        nodeB.invert();
        nodeA.clipTo(nodeB);
        nodeB.clipTo(nodeA);
        std::vector<CsgPolygon> merged;
        nodeB.allPolygons(merged);
        nodeA.build(merged);
        nodeA.invert();
    }

    std::vector<CsgPolygon> result;
    nodeA.allPolygons(result);
    return csgPolygonsToMesh(result);
}

Mesh evaluateModifier(const Mesh& input, const Modifier& mod, const Mesh* booleanTargetLocal) {
    if (!mod.enabled) return input;

    switch (mod.type) {
        case ModifierType::Mirror:
            return applyMirrorModifier(input, mod.mirrorX, mod.mirrorY, mod.mirrorZ, mod.mirrorClip, mod.mirrorMergeThreshold);

        case ModifierType::Array:
            return applyArrayModifier(input, mod.arrayCount, mod.arrayOffset, mod.arrayRotationDeg);

        case ModifierType::Bevel: {
            Mesh copy = input;
            copy.recomputeNormals();
            copy.ensureTopology();
            copy.selectedEdges.clear();
            float cosThresh = std::cos(mod.bevelAngleDeg * kDegToRad);
            for (const auto& e : copy.edges()) {
                if (e.faces.size() == 2) {
                    float d = copy.faces[e.faces[0]].normal.dot(copy.faces[e.faces[1]].normal);
                    if (d < cosThresh) {
                        copy.selectedEdges.insert(EdgeKey(e.v0, e.v1));
                    }
                }
            }
            if (!copy.selectedEdges.empty()) {
                ops::bevelEdges(copy, mod.bevelWidth, mod.bevelSegments);
            }
            // Preserve original face selection from input when previewing is not critical.
            return copy;
        }

        case ModifierType::Boolean: {
            if (!booleanTargetLocal || booleanTargetLocal->faces.empty()) return input;
            return computeBooleanCSG(input, *booleanTargetLocal, mod.booleanOp);
        }

        case ModifierType::Subdivision: {
            Mesh copy = input;
            ops::subdivideCatmullClark(copy, mod.subdivLevels);
            return copy;
        }
    }
    return input;
}

} // namespace tmesh
