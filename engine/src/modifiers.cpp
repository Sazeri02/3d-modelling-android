#include "thumbmesh/modifiers.hpp"
#include "thumbmesh/ops.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>

namespace tmesh {

namespace {

// --- Balanced CSG BSP Tree implementation (with UV preservation & AABB pruning) ---

constexpr float kCsgEps = 1e-4f;

struct CsgVertex {
    Vec3 pos;
    Vec3 normal;
    Vec2 uv;
};

struct CsgPolygon {
    std::vector<CsgVertex> vertices;
    uint32_t materialIndex = 0;
    bool smooth = false;
    uint32_t sourceFaceId = UINT32_MAX;
    Vec3 planeNormal{};
    float planeW = 0.0f;

    bool computePlane() {
        if (vertices.size() < 3) return false;
        Vec3 n{};
        for (size_t i = 0; i < vertices.size(); ++i) {
            const Vec3& a = vertices[i].pos;
            const Vec3& b = vertices[(i + 1) % vertices.size()].pos;
            n.x += (a.y - b.y) * (a.z + b.z);
            n.y += (a.z - b.z) * (a.x + b.x);
            n.z += (a.x - b.x) * (a.y + b.y);
        }
        float lenSq = n.lengthSq();
        if (lenSq < 1e-12f) return false;
        planeNormal = n / std::sqrt(lenSq);
        planeW = planeNormal.dot(vertices[0].pos);
        return true;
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

    int classify(const CsgPolygon& poly) const {
        enum { COPLANAR = 0, FRONT = 1, BACK = 2, SPANNING = 3 };
        int polyType = 0;
        for (const auto& v : poly.vertices) {
            float t = normal.dot(v.pos) - w;
            int type = (t < -kCsgEps) ? BACK : (t > kCsgEps ? FRONT : COPLANAR);
            polyType |= type;
        }
        return polyType;
    }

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
                f.reserve(n + 1);
                b.reserve(n + 1);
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
                            lerp(vi.normal, vj.normal, t).normalized(poly.planeNormal),
                            lerp(vi.uv, vj.uv, t)
                        };
                        f.push_back(mid);
                        b.push_back(mid);
                    }
                }
                if (f.size() >= 3) {
                    CsgPolygon fp;
                    fp.vertices = std::move(f);
                    fp.materialIndex = poly.materialIndex;
                    fp.smooth = poly.smooth;
                    fp.sourceFaceId = poly.sourceFaceId;
                    if (fp.computePlane()) front.push_back(std::move(fp));
                }
                if (b.size() >= 3) {
                    CsgPolygon bp;
                    bp.vertices = std::move(b);
                    bp.materialIndex = poly.materialIndex;
                    bp.smooth = poly.smooth;
                    bp.sourceFaceId = poly.sourceFaceId;
                    if (bp.computePlane()) back.push_back(std::move(bp));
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

    static size_t chooseBestSplitter(const std::vector<CsgPolygon>& polys) {
        size_t n = polys.size();
        if (n <= 4) return 0;
        size_t samples = std::min<size_t>(n, 14);
        size_t stride = std::max<size_t>(1, n / samples);
        size_t testStride = std::max<size_t>(1, n / 64);

        size_t bestIdx = 0;
        int bestScore = std::numeric_limits<int>::max();

        for (size_t i = 0; i < n; i += stride) {
            CsgPlane cand{polys[i].planeNormal, polys[i].planeW};
            int fCnt = 0, bCnt = 0, sCnt = 0;
            for (size_t j = 0; j < n; j += testStride) {
                int c = cand.classify(polys[j]);
                if (c == 1) ++fCnt;
                else if (c == 2) ++bCnt;
                else if (c == 3) ++sCnt;
            }
            int score = std::abs(fCnt - bCnt) + sCnt * 3;
            if (score < bestScore) {
                bestScore = score;
                bestIdx = i;
                if (score == 0) break;
            }
        }
        return bestIdx;
    }

    void build(const std::vector<CsgPolygon>& polys, int depth = 0) {
        if (polys.empty()) return;
        if (depth > 96) {
            polygons.insert(polygons.end(), polys.begin(), polys.end());
            return;
        }
        if (!hasPlane) {
            size_t splitIdx = chooseBestSplitter(polys);
            plane.normal = polys[splitIdx].planeNormal;
            plane.w = polys[splitIdx].planeW;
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
        p.smooth = mesh.faces[t.faceIndex].smooth;
        p.sourceFaceId = mesh.faces[t.faceIndex].sourceFaceId;
        p.vertices = {
            {mesh.vertices[t.v0].pos, mesh.vertices[t.v0].normal, mesh.vertices[t.v0].uv},
            {mesh.vertices[t.v1].pos, mesh.vertices[t.v1].normal, mesh.vertices[t.v1].uv},
            {mesh.vertices[t.v2].pos, mesh.vertices[t.v2].normal, mesh.vertices[t.v2].uv}
        };
        if (p.computePlane()) {
            polys.push_back(std::move(p));
        }
    }
    return polys;
}

Mesh csgPolygonsToMesh(const std::vector<CsgPolygon>& polys, bool smoothShading, float autoSmoothAngle) {
    Mesh out;
    out.smoothShading = smoothShading;
    out.autoSmoothAngleDeg = autoSmoothAngle;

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
    vMap.reserve(polys.size() * 2);

    auto getVert = [&](const CsgVertex& v) -> uint32_t {
        QuantKey k{
            static_cast<int64_t>(std::llround(v.pos.x * 20000.0)),
            static_cast<int64_t>(std::llround(v.pos.y * 20000.0)),
            static_cast<int64_t>(std::llround(v.pos.z * 20000.0))
        };
        auto it = vMap.find(k);
        if (it != vMap.end()) return it->second;
        uint32_t idx = out.addVertex(v.pos, false, v.uv);
        vMap.emplace(k, idx);
        return idx;
    };

    for (const auto& p : polys) {
        if (p.vertices.size() < 3) continue;
        std::vector<uint32_t> fv;
        fv.reserve(p.vertices.size());
        for (const auto& v : p.vertices) {
            uint32_t idx = getVert(v);
            if (fv.empty() || fv.back() != idx) fv.push_back(idx);
        }
        if (fv.size() >= 2 && fv.front() == fv.back()) fv.pop_back();
        if (fv.size() >= 3) {
            uint32_t nfi = out.addFace(fv, p.materialIndex, false);
            out.faces[nfi].smooth = p.smooth;
            out.faces[nfi].sourceFaceId = p.sourceFaceId;
        }
    }
    out.compact();
    return out;
}

Mesh mirrorSingleAxis(const Mesh& input, int axis, bool clip, float mergeThreshold, bool bisect) {
    Mesh out = input;

    if (bisect) {
        // Slice off the negative half cleanly so meshes centered at the origin mirror cleanly without self-overlap!
        Vec3 planeN{};
        planeN[axis] = 1.0f;
        bool hasPos = false, hasNeg = false;
        for (const auto& v : out.vertices) {
            if (v.pos[axis] > mergeThreshold) hasPos = true;
            else if (v.pos[axis] < -mergeThreshold) hasNeg = true;
        }
        if (hasPos && hasNeg) {
            ops::bisectMesh(out, {0, 0, 0}, planeN, true, false, false);
        }
    }

    for (auto& v : out.vertices) {
        if (clip && v.pos[axis] < 0.0f) v.pos[axis] = 0.0f;
    }

    // Remove internal faces lying completely on the symmetry plane BEFORE mirroring
    // (prevents internal non-manifold walls inside closed mirrored solids!).
    out.faces.erase(
        std::remove_if(out.faces.begin(), out.faces.end(), [&](const Face& f) {
            for (uint32_t vi : f.verts) {
                if (vi < out.vertices.size() && std::fabs(out.vertices[vi].pos[axis]) > mergeThreshold) {
                    return false;
                }
            }
            return true;
        }),
        out.faces.end()
    );

    uint32_t baseV = static_cast<uint32_t>(out.vertices.size());
    std::vector<uint32_t> remap(baseV);

    for (uint32_t i = 0; i < baseV; ++i) {
        Vec3 p = out.vertices[i].pos;
        if (std::fabs(p[axis]) <= mergeThreshold) {
            out.vertices[i].pos[axis] = 0.0f;
            remap[i] = i;
        } else {
            p[axis] = -p[axis];
            remap[i] = out.addVertex(p, false, out.vertices[i].uv);
        }
    }

    size_t origFaces = out.faces.size();
    out.faces.reserve(origFaces * 2);
    for (size_t fi = 0; fi < origFaces; ++fi) {
        const auto& f = out.faces[fi];
        std::vector<uint32_t> mv;
        mv.reserve(f.verts.size());
        for (auto it = f.verts.rbegin(); it != f.verts.rend(); ++it) {
            mv.push_back(remap[*it]);
        }
        uint32_t nfi = out.addFace(mv, f.materialIndex, false);
        out.faces[nfi].smooth = f.smooth;
        out.faces[nfi].sourceFaceId = f.sourceFaceId;
    }

    // Mirror sharp edges and creases cleanly
    std::vector<EdgeKey> origSharp(out.sharpEdges.begin(), out.sharpEdges.end());
    for (const auto& ek : origSharp) {
        if (ek.a < baseV && ek.b < baseV) {
            out.sharpEdges.insert(EdgeKey(remap[ek.a], remap[ek.b]));
        }
    }
    std::vector<std::pair<EdgeKey, float>> origCreases(out.edgeCreases.begin(), out.edgeCreases.end());
    for (const auto& [ek, c] : origCreases) {
        if (ek.a < baseV && ek.b < baseV) {
            out.edgeCreases[EdgeKey(remap[ek.a], remap[ek.b])] = c;
        }
    }

    out.compact();
    return out;
}

// Deterministic 3D smooth value noise for procedural Displace modifier
float hash3D(int ix, int iy, int iz, int seed) {
    uint32_t h = static_cast<uint32_t>(ix) * 374761393u +
                 static_cast<uint32_t>(iy) * 668265263u +
                 static_cast<uint32_t>(iz) * 2147483647u +
                 static_cast<uint32_t>(seed) * 1597334677u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= (h >> 16);
    return (static_cast<float>(h & 0x00FFFFFFu) / static_cast<float>(0x01000000u)) * 2.0f - 1.0f;
}

float valueNoise3D(const Vec3& p, int seed) {
    int ix = static_cast<int>(std::floor(p.x));
    int iy = static_cast<int>(std::floor(p.y));
    int iz = static_cast<int>(std::floor(p.z));
    float fx = p.x - static_cast<float>(ix);
    float fy = p.y - static_cast<float>(iy);
    float fz = p.z - static_cast<float>(iz);
    // Quintic smoothstep
    auto fade = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
    float ux = fade(fx), uy = fade(fy), uz = fade(fz);

    auto mixf = [](float a, float b, float t) { return a + (b - a) * t; };
    float c000 = hash3D(ix, iy, iz, seed);
    float c100 = hash3D(ix + 1, iy, iz, seed);
    float c010 = hash3D(ix, iy + 1, iz, seed);
    float c110 = hash3D(ix + 1, iy + 1, iz, seed);
    float c001 = hash3D(ix, iy, iz + 1, seed);
    float c101 = hash3D(ix + 1, iy, iz + 1, seed);
    float c011 = hash3D(ix, iy + 1, iz + 1, seed);
    float c111 = hash3D(ix + 1, iy + 1, iz + 1, seed);

    float x00 = mixf(c000, c100, ux);
    float x10 = mixf(c010, c110, ux);
    float x01 = mixf(c001, c101, ux);
    float x11 = mixf(c011, c111, ux);
    float y0 = mixf(x00, x10, uy);
    float y1 = mixf(x01, x11, uy);
    return mixf(y0, y1, uz);
}

float fbmNoise3D(const Vec3& p, int seed) {
    float val = 0.0f;
    float amp = 0.55f;
    float freq = 1.0f;
    for (int o = 0; o < 3; ++o) {
        val += amp * valueNoise3D(p * freq, seed + o * 17);
        freq *= 2.03f;
        amp *= 0.48f;
    }
    return val;
}

} // namespace

Mesh applyMirrorModifier(const Mesh& input, bool mx, bool my, bool mz, bool clip, float mergeThreshold, bool bisect) {
    Mesh m = input;
    if (mx) m = mirrorSingleAxis(m, 0, clip, mergeThreshold, bisect);
    if (my) m = mirrorSingleAxis(m, 1, clip, mergeThreshold, bisect);
    if (mz) m = mirrorSingleAxis(m, 2, clip, mergeThreshold, bisect);
    return m;
}

Mesh applyArrayModifier(const Mesh& input, int count, const Vec3& offset, const Vec3& rotDeg, const Vec3& stepScale) {
    int n = std::clamp(count, 1, 24);
    Mesh out;
    out.smoothShading = input.smoothShading;
    out.autoSmoothAngleDeg = input.autoSmoothAngleDeg;

    Quat stepQ = Quat::fromEulerDegrees(rotDeg);
    Quat curQ = Quat::identity();
    Vec3 curOffset{};
    Vec3 curScale{1.0f, 1.0f, 1.0f};
    Vec3 safeStepScale{
        std::clamp(stepScale.x, 0.25f, 4.0f),
        std::clamp(stepScale.y, 0.25f, 4.0f),
        std::clamp(stepScale.z, 0.25f, 4.0f)
    };

    for (int i = 0; i < n; ++i) {
        Mat4 xform = Mat4::trs(curOffset, curQ, curScale);
        out.append(input, xform, 0);
        curOffset += offset;
        curQ = (curQ * stepQ).normalized();
        curScale = curScale * safeStepScale;
    }
    return out;
}

Mesh applySolidifyModifier(const Mesh& input, float thickness, float offset, bool fillRim) {
    if (input.faces.empty()) return input;
    float thick = std::clamp(thickness, 0.002f, 2.0f);
    float off = std::clamp(offset, -1.0f, 1.0f);
    // off = -1 -> outer at 0, inner at -thick; off = 0 -> +/- 0.5*thick; off = +1 -> outer at +thick, inner at 0
    float outerShift = (off + 1.0f) * 0.5f * thick;
    float innerShift = (off - 1.0f) * 0.5f * thick;

    Mesh src = input;
    src.recomputeNormals();
    src.ensureTopology();

    Mesh out;
    out.smoothShading = src.smoothShading;
    out.autoSmoothAngleDeg = src.autoSmoothAngleDeg;
    size_t nV = src.vertices.size();
    out.vertices.reserve(nV * 2);

    // Compute angle-compensated vertex shell extrusion vectors so sharp corners stay crisp!
    std::vector<Vec3> shellVec(nV);
    for (uint32_t vi = 0; vi < static_cast<uint32_t>(nV); ++vi) {
        Vec3 vn = src.vertices[vi].normal;
        const auto& vFaces = src.vertexFaces(vi);
        float minDot = 1.0f;
        for (uint32_t fi : vFaces) {
            minDot = std::min(minDot, std::fabs(vn.dot(src.faces[fi].normal)));
        }
        float scale = 1.0f / std::max(minDot, 0.45f);
        shellVec[vi] = vn * scale;
    }

    // Outer shell vertices [0 .. nV-1], Inner shell vertices [nV .. 2*nV-1]
    for (size_t i = 0; i < nV; ++i) {
        out.addVertex(src.vertices[i].pos + shellVec[i] * outerShift, false, src.vertices[i].uv);
    }
    for (size_t i = 0; i < nV; ++i) {
        out.addVertex(src.vertices[i].pos + shellVec[i] * innerShift, false, src.vertices[i].uv);
    }

    // Outer faces (original winding) & Inner faces (reversed winding)
    for (const auto& f : src.faces) {
        uint32_t fo = out.addFace(f.verts, f.materialIndex, false);
        out.faces[fo].smooth = f.smooth;
        out.faces[fo].sourceFaceId = f.sourceFaceId;

        std::vector<uint32_t> rev;
        rev.reserve(f.verts.size());
        for (auto it = f.verts.rbegin(); it != f.verts.rend(); ++it) {
            rev.push_back(static_cast<uint32_t>(nV) + *it);
        }
        uint32_t fi = out.addFace(rev, f.materialIndex, false);
        out.faces[fi].smooth = f.smooth;
        out.faces[fi].sourceFaceId = f.sourceFaceId;
    }

    // Rim bridge quads along all open boundary half-edges
    if (fillRim) {
        for (const auto& f : src.faces) {
            size_t n = f.verts.size();
            for (size_t i = 0; i < n; ++i) {
                uint32_t u = f.verts[i];
                uint32_t v = f.verts[(i + 1) % n];
                int ei = src.findEdgeIndex(u, v);
                if (ei >= 0 && src.edges()[ei].faces.size() == 1) {
                    uint32_t iu = static_cast<uint32_t>(nV) + u;
                    uint32_t iv = static_cast<uint32_t>(nV) + v;
                    // Outer face traverses u->v, inner traverses iv->iu; rim traverses v->u->iu->iv!
                    uint32_t rfi = out.addFace({v, u, iu, iv}, f.materialIndex, false);
                    out.faces[rfi].smooth = false;
                }
            }
        }
    }

    out.compact();
    return out;
}

Mesh applyDeformModifier(const Mesh& input, DeformMode mode, int axis, float angleDeg, float factor) {
    if (input.vertices.empty()) return input;
    Mesh out = input;
    int ax = std::clamp(axis, 0, 2);
    int uAx = (ax + 1) % 3;
    int vAx = (ax + 2) % 3;

    AABB box = out.bounds();
    float minA = box.min[ax];
    float maxA = box.max[ax];
    float span = std::max(maxA - minA, 1e-4f);
    float centerA = (minA + maxA) * 0.5f;

    float angRad = std::clamp(angleDeg, -360.0f, 360.0f) * kDegToRad;

    for (auto& v : out.vertices) {
        Vec3 p = v.pos;
        float t = (p[ax] - centerA) / span; // [-0.5, +0.5]

        if (mode == DeformMode::Twist) {
            float theta = t * angRad;
            float c = std::cos(theta), s = std::sin(theta);
            float u = p[uAx], w = p[vAx];
            p[uAx] = u * c - w * s;
            p[vAx] = u * s + w * c;
        } else if (mode == DeformMode::Bend) {
            if (std::fabs(angRad) > 1e-4f) {
                float radius = span / angRad;
                float theta = (p[ax] - centerA) / radius;
                float r = radius - p[uAx];
                p[ax] = centerA + std::sin(theta) * r;
                p[uAx] = radius - std::cos(theta) * r;
            }
        } else if (mode == DeformMode::Taper) {
            float k = std::clamp(factor, -1.5f, 2.5f);
            float s = std::max(0.05f, 1.0f + t * k);
            p[uAx] *= s;
            p[vAx] *= s;
        }
        v.pos = p;
    }

    out.recomputeNormals();
    return out;
}

Mesh applyWireframeModifier(const Mesh& input, float thickness) {
    if (input.faces.empty()) return input;
    Mesh frame = input;
    float w = std::clamp(thickness, 0.005f, 0.35f);
    // Select all faces, inset each face individually, delete the inner openings, then solidify!
    for (auto& f : frame.faces) f.selected = true;
    ops::insetFaces(frame, std::clamp(w * 2.5f, 0.04f, 0.45f), 0.0f, true);
    ops::deleteSelection(frame, SelectMode::Face);
    if (frame.faces.empty()) return input;
    return applySolidifyModifier(frame, w, 0.0f, true);
}

Mesh applyDisplaceModifier(const Mesh& input, float strength, float scale, int seed) {
    if (input.vertices.empty()) return input;
    Mesh out = input;
    out.recomputeNormals();
    float str = std::clamp(strength, -2.0f, 2.0f);
    float freq = std::clamp(scale, 0.1f, 20.0f);

    for (auto& v : out.vertices) {
        float n = fbmNoise3D(v.pos * freq, seed);
        v.pos += v.normal * (n * str);
    }
    out.recomputeNormals();
    return out;
}

Mesh computeBooleanCSG(const Mesh& a, const Mesh& b, BooleanOp op) {
    if (a.faces.empty()) return (op == BooleanOp::Union) ? b : Mesh{};
    if (b.faces.empty()) return (op == BooleanOp::Intersect) ? Mesh{} : a;

    // Fast AABB early-out for non-overlapping meshes
    AABB boxA = a.bounds();
    AABB boxB = b.bounds();
    if (!boxA.intersects(boxB, 1e-4f)) {
        if (op == BooleanOp::Union) {
            Mesh combined = a;
            combined.append(b, Mat4::identity(), 0);
            return combined;
        }
        if (op == BooleanOp::Subtract) {
            return a;
        }
        return Mesh{};
    }

    auto polyA = meshToCsgPolygons(a);
    auto polyB = meshToCsgPolygons(b);
    if (polyA.empty()) return (op == BooleanOp::Union) ? b : Mesh{};
    if (polyB.empty()) return (op == BooleanOp::Intersect) ? Mesh{} : a;

    CsgNode nodeA, nodeB;
    nodeA.build(polyA);
    nodeB.build(polyB);

    std::vector<CsgPolygon> result;
    if (op == BooleanOp::Union) {
        nodeA.clipTo(nodeB);
        nodeB.clipTo(nodeA);
        nodeB.invert();
        nodeB.clipTo(nodeA);
        nodeB.invert();
        // Fixed: collect disjoint clipped sets directly without doubling nodeA!
        nodeA.allPolygons(result);
        nodeB.allPolygons(result);
    } else if (op == BooleanOp::Subtract) {
        nodeA.invert();
        nodeA.clipTo(nodeB);
        nodeB.clipTo(nodeA);
        nodeB.invert();
        nodeB.clipTo(nodeA);
        nodeB.invert();
        nodeA.invert();
        nodeB.invert();
        nodeA.allPolygons(result);
        nodeB.allPolygons(result);
    } else { // Intersect
        nodeA.invert();
        nodeB.clipTo(nodeA);
        nodeB.invert();
        nodeA.clipTo(nodeB);
        nodeB.clipTo(nodeA);
        nodeA.invert();
        nodeB.invert();
        nodeA.allPolygons(result);
        nodeB.allPolygons(result);
    }

    return csgPolygonsToMesh(result, a.smoothShading, a.autoSmoothAngleDeg);
}

Mesh evaluateModifier(const Mesh& input, const Modifier& mod, const Mesh* booleanTargetLocal) {
    if (!mod.enabled) return input;

    switch (mod.type) {
        case ModifierType::Mirror:
            return applyMirrorModifier(
                input, mod.mirrorX, mod.mirrorY, mod.mirrorZ,
                mod.mirrorClip, mod.mirrorMergeThreshold, mod.mirrorBisect
            );

        case ModifierType::Array:
            return applyArrayModifier(input, mod.arrayCount, mod.arrayOffset, mod.arrayRotationDeg, mod.arrayScale);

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
                ops::bevelEdges(copy, mod.bevelWidth, mod.bevelSegments, mod.bevelProfile);
            }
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

        case ModifierType::Solidify:
            return applySolidifyModifier(input, mod.solidifyThickness, mod.solidifyOffset, mod.solidifyRim);

        case ModifierType::Deform:
            return applyDeformModifier(input, mod.deformMode, mod.deformAxis, mod.deformAngleDeg, mod.deformFactor);

        case ModifierType::Wireframe:
            return applyWireframeModifier(input, mod.wireThickness);

        case ModifierType::Displace:
            return applyDisplaceModifier(input, mod.displaceStrength, mod.displaceScale, mod.displaceSeed);
    }
    return input;
}

} // namespace tmesh
