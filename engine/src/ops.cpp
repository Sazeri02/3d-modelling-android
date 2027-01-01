#include "thumbmesh/modifiers.hpp"
#include "thumbmesh/ops.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace tmesh::ops {

Vec3 applyAxisLock(const Vec3& delta, AxisLock axis) {
    switch (axis) {
        case AxisLock::X:  return {delta.x, 0.0f, 0.0f};
        case AxisLock::Y:  return {0.0f, delta.y, 0.0f};
        case AxisLock::Z:  return {0.0f, 0.0f, delta.z};
        case AxisLock::XY: return {delta.x, delta.y, 0.0f};
        case AxisLock::XZ: return {delta.x, 0.0f, delta.z};
        case AxisLock::YZ: return {0.0f, delta.y, delta.z};
        case AxisLock::Free: return delta;
    }
    return delta;
}

namespace {

std::unordered_set<uint32_t> collectSelectedVertices(const Mesh& mesh, SelectMode mode) {
    std::unordered_set<uint32_t> out;
    if (mode == SelectMode::Object) {
        for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) out.insert(i);
    } else if (mode == SelectMode::Vertex) {
        for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i)
            if (mesh.vertices[i].selected) out.insert(i);
    } else if (mode == SelectMode::Edge) {
        for (const auto& ek : mesh.selectedEdges) {
            if (ek.a < mesh.vertices.size()) out.insert(ek.a);
            if (ek.b < mesh.vertices.size()) out.insert(ek.b);
        }
    } else if (mode == SelectMode::Face) {
        for (const auto& f : mesh.faces) {
            if (!f.selected) continue;
            for (uint32_t vi : f.verts) {
                if (vi < mesh.vertices.size()) out.insert(vi);
            }
        }
    }
    return out;
}

// Given a quad face and directed edge (u -> v), return opposite edge (outU -> outV)
// oriented with the SAME 0-side -> 1-side parameterization across the quad.
bool findOppositeQuadEdgeDirected(
    const Face& f,
    uint32_t u,
    uint32_t v,
    uint32_t& outU,
    uint32_t& outV
) {
    if (f.verts.size() != 4) return false;
    for (int i = 0; i < 4; ++i) {
        uint32_t a = f.verts[i];
        uint32_t b = f.verts[(i + 1) % 4];
        if (a == u && b == v) {
            // u is at i (adjacent to i+3), v is at i+1 (adjacent to i+2)
            outU = f.verts[(i + 3) % 4];
            outV = f.verts[(i + 2) % 4];
            return true;
        }
        if (a == v && b == u) {
            // u is at i+1 (adjacent to i+2), v is at i (adjacent to i+3)
            outU = f.verts[(i + 2) % 4];
            outV = f.verts[(i + 3) % 4];
            return true;
        }
    }
    return false;
}

// O(1) degree-4 quad pole edge loop step using cached vertexEdges adjacency.
int nextLoopEdge(const Mesh& mesh, uint32_t currentEdgeIdx, uint32_t pivotVert) {
    const auto& edges = mesh.edges();
    const auto& incident = mesh.vertexEdges(pivotVert);
    if (incident.size() != 4) return -1;

    std::unordered_set<uint32_t> curFaces(edges[currentEdgeIdx].faces.begin(), edges[currentEdgeIdx].faces.end());
    for (uint32_t ei : incident) {
        if (ei == currentEdgeIdx) continue;
        bool shares = false;
        for (uint32_t fi : edges[ei].faces) {
            if (curFaces.count(fi) > 0) { shares = true; break; }
        }
        if (!shares) return static_cast<int>(ei);
    }
    return -1;
}

Vec3 evalBevelProfile(const Vec3& pL, const Vec3& pR, const Vec3& corner, float t, float profile) {
    float u = 1.0f - t;
    Vec3 chordMid = (pL + pR) * 0.5f;
    float p = std::clamp(profile, 0.0f, 1.0f);
    if (p <= 0.5f) {
        float alpha = p / 0.5f;
        Vec3 ctrl = lerp(chordMid * 2.0f - corner, corner, alpha);
        return pL * (u * u) + ctrl * (2.0f * u * t) + pR * (t * t);
    } else {
        float alpha = (p - 0.5f) / 0.5f;
        Vec3 quadPt = pL * (u * u) + corner * (2.0f * u * t) + pR * (t * t);
        Vec3 sharpPt = (t < 0.5f) ? lerp(pL, corner, t * 2.0f) : lerp(corner, pR, (t - 0.5f) * 2.0f);
        return lerp(quadPt, sharpPt, alpha);
    }
}

struct DirHalfEdgeHash {
    size_t operator()(const std::pair<uint32_t, uint32_t>& p) const {
        return (static_cast<size_t>(p.first) << 32) ^ static_cast<size_t>(p.second);
    }
};

// Build ordered cyclic fan of incident faces around vertex `v`.
// Each entry: {faceIdx, incomingNeighbor (prev in face), outgoingNeighbor (next in face)}.
struct FanStep {
    uint32_t faceIdx;
    uint32_t prevVert;
    uint32_t nextVert;
};

std::vector<FanStep> buildVertexFan(const Mesh& mesh, uint32_t v, bool& outClosed) {
    const auto& incFaces = mesh.vertexFaces(v);
    outClosed = false;
    if (incFaces.empty()) return {};

    std::vector<FanStep> raw;
    raw.reserve(incFaces.size());
    // Map outgoing neighbor -> index in raw (for walking: face's prevVert matches neighbor's nextVert?
    // Wait: if face A has (prev -> v -> next), the adjacent face B across edge (v -> next)
    // traverses that shared edge in reverse (next -> v), so B has prevVert == next!)
    std::unordered_map<uint32_t, size_t> byPrevVert;
    std::unordered_set<uint32_t> allNextVerts;

    for (uint32_t fi : incFaces) {
        const auto& fv = mesh.faces[fi].verts;
        size_t n = fv.size();
        for (size_t i = 0; i < n; ++i) {
            if (fv[i] == v) {
                uint32_t pv = fv[(i + n - 1) % n];
                uint32_t nv = fv[(i + 1) % n];
                byPrevVert[pv] = raw.size();
                allNextVerts.insert(nv);
                raw.push_back({fi, pv, nv});
                break;
            }
        }
    }
    if (raw.empty()) return {};

    // Start at a boundary face (whose prevVert is not any face's nextVert) if open fan
    size_t startIdx = 0;
    for (size_t i = 0; i < raw.size(); ++i) {
        if (allNextVerts.count(raw[i].prevVert) == 0) {
            startIdx = i;
            break;
        }
    }

    std::vector<FanStep> ordered;
    std::vector<bool> used(raw.size(), false);
    size_t cur = startIdx;
    while (ordered.size() < raw.size() && !used[cur]) {
        used[cur] = true;
        ordered.push_back(raw[cur]);
        auto it = byPrevVert.find(raw[cur].nextVert);
        if (it == byPrevVert.end() || used[it->second]) break;
        cur = it->second;
    }

    outClosed = (ordered.size() == raw.size() && !ordered.empty() &&
                 ordered.back().nextVert == ordered.front().prevVert);

    // Append any disconnected non-manifold faces if present
    for (size_t i = 0; i < raw.size(); ++i) {
        if (!used[i]) ordered.push_back(raw[i]);
    }
    return ordered;
}

} // namespace

OpResult translateSelection(Mesh& mesh, SelectMode mode, const Vec3& delta, AxisLock axis) {
    auto verts = collectSelectedVertices(mesh, mode);
    if (verts.empty()) return {false, 0, "Nothing selected"};
    Vec3 d = applyAxisLock(delta, axis);
    for (uint32_t vi : verts) mesh.vertices[vi].pos += d;
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(verts.size()), "Moved selection"};
}

OpResult rotateSelection(Mesh& mesh, SelectMode mode, const Vec3& pivot, const Vec3& axis, float angleRad) {
    auto verts = collectSelectedVertices(mesh, mode);
    if (verts.empty()) return {false, 0, "Nothing selected"};
    Quat q = Quat::fromAxisAngle(axis, angleRad);
    for (uint32_t vi : verts) {
        mesh.vertices[vi].pos = pivot + q.rotate(mesh.vertices[vi].pos - pivot);
    }
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(verts.size()), "Rotated selection"};
}

OpResult scaleSelection(Mesh& mesh, SelectMode mode, const Vec3& pivot, const Vec3& scaleFactor, AxisLock axis) {
    auto verts = collectSelectedVertices(mesh, mode);
    if (verts.empty()) return {false, 0, "Nothing selected"};
    Vec3 sf = scaleFactor;
    if (axis == AxisLock::X) { sf.y = 1.0f; sf.z = 1.0f; }
    else if (axis == AxisLock::Y) { sf.x = 1.0f; sf.z = 1.0f; }
    else if (axis == AxisLock::Z) { sf.x = 1.0f; sf.y = 1.0f; }
    else if (axis == AxisLock::XY) { sf.z = 1.0f; }
    else if (axis == AxisLock::XZ) { sf.y = 1.0f; }
    else if (axis == AxisLock::YZ) { sf.x = 1.0f; }

    for (uint32_t vi : verts) {
        Vec3 rel = mesh.vertices[vi].pos - pivot;
        mesh.vertices[vi].pos = pivot + rel * sf;
    }
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(verts.size()), "Scaled selection"};
}

OpResult extrudeFaces(Mesh& mesh, float distance, AxisLock axis, ExtrudeMode extrudeMode,
                      std::vector<ExtrusionPoint>* motion) {
    if (motion) motion->clear();
    auto finish = [&] {
        if (!motion) return mesh.compact();
        std::vector<int32_t> remap;
        mesh.compact(&remap);
        for (auto& point : *motion) {
            if (remap[point.index] < 0) {
                motion->clear();
                return;
            }
            point.index = static_cast<uint32_t>(remap[point.index]);
        }
    };
    std::vector<uint32_t> selFaces;
    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.faces.size()); ++i) {
        if (mesh.faces[i].selected) selFaces.push_back(i);
    }
    if (selFaces.empty()) return {false, 0, "Select one or more faces first"};

    mesh.recomputeNormals();

    if (extrudeMode == ExtrudeMode::Individual) {
        for (uint32_t fi : selFaces) {
            Face fCopy = mesh.faces[fi];
            Vec3 moveDir = fCopy.normal;
            if (axis == AxisLock::X) moveDir = {1.0f, 0.0f, 0.0f};
            else if (axis == AxisLock::Y) moveDir = {0.0f, 1.0f, 0.0f};
            else if (axis == AxisLock::Z) moveDir = {0.0f, 0.0f, 1.0f};
            Vec3 delta = moveDir * distance;

            size_t n = fCopy.verts.size();
            std::vector<uint32_t> topVerts(n);
            for (size_t i = 0; i < n; ++i) {
                uint32_t ov = fCopy.verts[i];
                topVerts[i] = mesh.addVertex(mesh.vertices[ov].pos + delta, false, mesh.vertices[ov].uv);
                if (motion) motion->push_back({topVerts[i], mesh.vertices[ov].pos, moveDir});
            }
            mesh.faces[fi].verts = topVerts;
            mesh.faces[fi].selected = true;
            for (size_t i = 0; i < n; ++i) {
                size_t ni = (i + 1) % n;
                uint32_t nfi = mesh.addFace({fCopy.verts[i], fCopy.verts[ni], topVerts[ni], topVerts[i]}, fCopy.materialIndex, false);
                mesh.faces[nfi].smooth = fCopy.smooth;
            }
        }
        finish();
        return {true, static_cast<uint32_t>(selFaces.size()), "Extruded individual faces"};
    }

    // Region or AlongNormals extrusion
    struct DirEdge { uint32_t u, v; uint32_t mat; bool smooth; };
    std::unordered_map<EdgeKey, int, EdgeKeyHash> selEdgeCount;
    for (uint32_t fi : selFaces) {
        const auto& fv = mesh.faces[fi].verts;
        for (size_t i = 0; i < fv.size(); ++i) {
            selEdgeCount[EdgeKey(fv[i], fv[(i + 1) % fv.size()])]++;
        }
    }

    Vec3 avgNormal{};
    for (uint32_t fi : selFaces) avgNormal += mesh.faces[fi].normal;
    if (extrudeMode == ExtrudeMode::Region && avgNormal.lengthSq() < 1e-10f && axis == AxisLock::Free)
        return {false, 0, "Opposing faces need Individual or Along Normals"};
    avgNormal = avgNormal.normalized({0.0f, 1.0f, 0.0f});

    Vec3 regionMoveDir = avgNormal;
    if (axis == AxisLock::X) regionMoveDir = {1.0f, 0.0f, 0.0f};
    else if (axis == AxisLock::Y) regionMoveDir = {0.0f, 1.0f, 0.0f};
    else if (axis == AxisLock::Z) regionMoveDir = {0.0f, 0.0f, 1.0f};

    std::vector<DirEdge> boundary;
    std::unordered_set<uint32_t> oldVerts;
    std::unordered_map<uint32_t, Vec3> vertSelNormal;

    for (uint32_t fi : selFaces) {
        const auto& f = mesh.faces[fi];
        for (size_t i = 0; i < f.verts.size(); ++i) {
            uint32_t u = f.verts[i];
            uint32_t v = f.verts[(i + 1) % f.verts.size()];
            oldVerts.insert(u);
            vertSelNormal[u] += f.normal;
            if (selEdgeCount[EdgeKey(u, v)] == 1) {
                boundary.push_back({u, v, f.materialIndex, f.smooth});
            }
        }
    }

    if (extrudeMode == ExtrudeMode::Region) {
        for (const auto& e : boundary) {
            const auto edge = mesh.vertices[e.u].pos - mesh.vertices[e.v].pos;
            if (edge.cross(regionMoveDir).lengthSq() <= 1e-12f * edge.lengthSq())
                return {false, 0, "Extrusion parallel to a boundary edge"};
        }
    }
    std::unordered_map<uint32_t, uint32_t> dupMap;
    for (uint32_t vi : oldVerts) {
        Vec3 direction = extrudeMode == ExtrudeMode::AlongNormals
                       ? vertSelNormal[vi].normalized(avgNormal) : regionMoveDir;
        dupMap[vi] = mesh.addVertex(mesh.vertices[vi].pos + direction * distance, false, mesh.vertices[vi].uv);
        if (motion) motion->push_back({dupMap[vi], mesh.vertices[vi].pos, direction});
    }

    for (uint32_t fi : selFaces) {
        for (uint32_t& vi : mesh.faces[fi].verts) {
            vi = dupMap[vi];
        }
    }

    for (const auto& be : boundary) {
        uint32_t nu = dupMap[be.u];
        uint32_t nv = dupMap[be.v];
        uint32_t nfi = mesh.addFace({be.u, be.v, nv, nu}, be.mat, false);
        mesh.faces[nfi].smooth = be.smooth;
    }

    // Compact removes orphan vertices if an entire closed shell was extruded.
    finish();
    return {true, static_cast<uint32_t>(selFaces.size()), "Extruded faces"};
}

OpResult extrudeEdges(Mesh& mesh, const Vec3& delta) {
    if (mesh.selectedEdges.empty()) return {false, 0, "Select edges first"};
    mesh.ensureTopology();

    std::vector<EdgeKey> edges(mesh.selectedEdges.begin(), mesh.selectedEdges.end());
    std::unordered_map<uint32_t, uint32_t> dupMap;
    for (const auto& ek : edges) {
        if (!dupMap.count(ek.a)) dupMap[ek.a] = mesh.addVertex(mesh.vertices[ek.a].pos + delta, false, mesh.vertices[ek.a].uv);
        if (!dupMap.count(ek.b)) dupMap[ek.b] = mesh.addVertex(mesh.vertices[ek.b].pos + delta, false, mesh.vertices[ek.b].uv);
    }

    // Determine consistent directed half-edge orientation from incident faces when available.
    std::unordered_map<EdgeKey, std::pair<uint32_t, uint32_t>, EdgeKeyHash> oriented;
    std::unordered_map<EdgeKey, uint32_t, EdgeKeyHash> edgeMat;
    for (const auto& f : mesh.faces) {
        for (size_t i = 0; i < f.verts.size(); ++i) {
            uint32_t u = f.verts[i];
            uint32_t v = f.verts[(i + 1) % f.verts.size()];
            EdgeKey ek(u, v);
            if (mesh.selectedEdges.count(ek) && !oriented.count(ek)) {
                // New extruded quad should traverse opposite to existing face's (u->v), so (v->u)
                oriented[ek] = {v, u};
                edgeMat[ek] = f.materialIndex;
            }
        }
    }

    mesh.selectedEdges.clear();
    for (const auto& ek : edges) {
        uint32_t u = ek.a, v = ek.b;
        uint32_t mat = 0;
        if (auto it = oriented.find(ek); it != oriented.end()) {
            u = it->second.first;
            v = it->second.second;
            mat = edgeMat[ek];
        }
        uint32_t nu = dupMap[u];
        uint32_t nv = dupMap[v];
        mesh.addFace({u, v, nv, nu}, mat, false);
        mesh.selectedEdges.insert(EdgeKey(nu, nv));
    }
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(edges.size()), "Extruded edges"};
}

OpResult extrudeVertices(Mesh&, const Vec3&) {
    return {false, 0, "Select edges or faces to extrude. Loose edges are unsupported."};
}

OpResult insetFaces(Mesh& mesh, float thickness, float depth, bool individual) {
    std::vector<uint32_t> selFaces;
    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.faces.size()); ++i) {
        if (mesh.faces[i].selected) selFaces.push_back(i);
    }
    if (selFaces.empty()) return {false, 0, "Select faces first"};

    mesh.recomputeNormals();
    float tVal = std::clamp(thickness, 0.005f, 0.92f);

    if (individual || selFaces.size() == 1) {
        for (uint32_t fi : selFaces) {
            Face fCopy = mesh.faces[fi];
            Vec3 center = mesh.computeFaceCenter(fi);
            Vec3 fn = fCopy.normal;
            size_t n = fCopy.verts.size();
            if (n < 3) continue;

            // Compute average radius so thickness works smoothly as fraction OR world-scaled offset
            float avgRadius = 0.0f;
            for (uint32_t vi : fCopy.verts) avgRadius += (mesh.vertices[vi].pos - center).length();
            avgRadius = std::max(avgRadius / static_cast<float>(n), 1e-4f);

            // Compute uniform miter inward offset per corner, clamped against center collapse
            std::vector<uint32_t> inner(n);
            for (size_t i = 0; i < n; ++i) {
                uint32_t vp = fCopy.verts[(i + n - 1) % n];
                uint32_t vc = fCopy.verts[i];
                uint32_t vn = fCopy.verts[(i + 1) % n];
                Vec3 pPrev = mesh.vertices[vp].pos;
                Vec3 pCurr = mesh.vertices[vc].pos;
                Vec3 pNext = mesh.vertices[vn].pos;

                Vec3 eIn = (pCurr - pPrev).normalized();
                Vec3 eOut = (pNext - pCurr).normalized();
                Vec3 in1 = fn.cross(eIn).normalized();
                Vec3 in2 = fn.cross(eOut).normalized();
                Vec3 miter = (in1 + in2);
                float mLen = miter.length();
                Vec3 offsetVec;
                if (mLen > 1e-4f) {
                    Vec3 miterDir = miter / mLen;
                    float cosHalf = std::max(0.35f, miterDir.dot(in1));
                    float shortEdge = std::min((pPrev-pCurr).length(), (pNext-pCurr).length());
                    float dist = std::min({tVal * avgRadius, (center-pCurr).length() * 0.92f * cosHalf,
                                           0.45f * shortEdge * cosHalf});
                    offsetVec = miterDir * (dist / cosHalf);
                    // Guard: ensure offset moves toward face interior
                    if (offsetVec.dot(center - pCurr) < 0.0f) {
                        offsetVec = (center - pCurr) * std::clamp(tVal, 0.02f, 0.92f);
                    }
                } else {
                    offsetVec = (center - pCurr) * std::clamp(tVal, 0.02f, 0.92f);
                }

                Vec2 uv = lerp(mesh.vertices[vc].uv, mesh.vertices[vp].uv, 0.0f);
                inner[i] = mesh.addVertex(pCurr + offsetVec + fn * depth, false, uv);
            }

            mesh.faces[fi].verts = inner;
            mesh.faces[fi].selected = true;
            for (size_t i = 0; i < n; ++i) {
                size_t ni = (i + 1) % n;
                uint32_t nfi = mesh.addFace({fCopy.verts[i], fCopy.verts[ni], inner[ni], inner[i]}, fCopy.materialIndex, false);
                mesh.faces[nfi].smooth = fCopy.smooth;
            }
        }
        mesh.markTopologyDirty();
        mesh.recomputeNormals();
        return {true, static_cast<uint32_t>(selFaces.size()), "Inset faces"};
    }

    // Region inset: unified outer boundary inset for multi-face selection
    struct BEdge { uint32_t u, v; uint32_t mat; Vec3 fNormal; bool smooth; };
    std::unordered_map<EdgeKey, int, EdgeKeyHash> selEdgeCount;
    for (uint32_t fi : selFaces) {
        const auto& fv = mesh.faces[fi].verts;
        for (size_t i = 0; i < fv.size(); ++i) {
            selEdgeCount[EdgeKey(fv[i], fv[(i + 1) % fv.size()])]++;
        }
    }

    std::vector<BEdge> boundary;
    std::unordered_set<uint32_t> regionVerts;
    std::unordered_map<uint32_t, Vec3> vertNormalAccum;
    Vec3 regionCenter{};
    Vec3 regionNormal{};

    for (uint32_t fi : selFaces) {
        const auto& f = mesh.faces[fi];
        regionNormal += f.normal;
        for (size_t i = 0; i < f.verts.size(); ++i) {
            uint32_t u = f.verts[i];
            uint32_t v = f.verts[(i + 1) % f.verts.size()];
            regionVerts.insert(u);
            vertNormalAccum[u] += f.normal;
            if (selEdgeCount[EdgeKey(u, v)] == 1) {
                boundary.push_back({u, v, f.materialIndex, f.normal, f.smooth});
            }
        }
    }

    if (boundary.empty()) {
        // Entire closed shell selected: fall back to individual inset
        return insetFaces(mesh, thickness, depth, true);
    }

    regionNormal = regionNormal.normalized({0, 1, 0});
    for (uint32_t vi : regionVerts) regionCenter += mesh.vertices[vi].pos;
    regionCenter = regionCenter / static_cast<float>(regionVerts.size());

    float avgRad = 0.0f;
    for (const auto& be : boundary) avgRad += (mesh.vertices[be.u].pos - regionCenter).length();
    avgRad = std::max(avgRad / static_cast<float>(boundary.size()), 1e-4f);
    float worldInset = tVal * avgRad * 0.65f;

    // Accumulate inward edge normals per boundary vertex
    std::unordered_map<uint32_t, Vec3> boundInward;
    std::unordered_map<uint32_t, int> boundCount;
    for (const auto& be : boundary) {
        Vec3 eDir = (mesh.vertices[be.v].pos - mesh.vertices[be.u].pos).normalized();
        Vec3 inward = be.fNormal.cross(eDir).normalized();
        boundInward[be.u] += inward;
        boundCount[be.u]++;
        boundInward[be.v] += inward;
        boundCount[be.v]++;
    }

    std::unordered_map<uint32_t, uint32_t> dupMap;
    for (uint32_t vi : regionVerts) {
        Vec3 p = mesh.vertices[vi].pos;
        Vec3 vn = vertNormalAccum[vi].normalized(regionNormal);
        Vec3 shift = vn * depth;
        if (auto it = boundInward.find(vi); it != boundInward.end()) {
            Vec3 avgIn = it->second;
            float len = avgIn.length();
            if (len > 1e-4f) {
                Vec3 dir = avgIn / len;
                float miterScale = std::min(1.8f, static_cast<float>(boundCount[vi]) / len);
                float maxSafe = (regionCenter - p).length() * 0.85f;
                shift += dir * std::min(worldInset * miterScale, maxSafe);
            }
        }
        dupMap[vi] = mesh.addVertex(p + shift, false, mesh.vertices[vi].uv);
    }

    for (uint32_t fi : selFaces) {
        for (uint32_t& vi : mesh.faces[fi].verts) vi = dupMap[vi];
    }

    for (const auto& be : boundary) {
        uint32_t nu = dupMap[be.u];
        uint32_t nv = dupMap[be.v];
        uint32_t nfi = mesh.addFace({be.u, be.v, nv, nu}, be.mat, false);
        mesh.faces[nfi].smooth = be.smooth;
    }

    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(selFaces.size()), "Inset face region"};
}

static bool safeBevel(const Mesh& original, const Mesh& mesh) {
    for (const auto& t : mesh.triangulate()) {
        Vec3 a = mesh.vertices[t.v0].pos;
        Vec3 ab = mesh.vertices[t.v1].pos - a, ac = mesh.vertices[t.v2].pos - a;
        float areaSquared = ab.cross(ac).lengthSq();
        if (!std::isfinite(areaSquared) ||
            areaSquared <= std::max(1e-20f, ab.lengthSq()*ac.lengthSq()*1e-14f)) return false;
    }
    return !original.diagnose().watertight || mesh.diagnose().watertight;
}

OpResult bevelEdges(Mesh& original, float width, int segments, float profile) {
    if (!(width > 0 && width <= 0.45f) || !std::isfinite(profile))
        return {false, 0, "Invalid bevel width or profile"};
    Mesh mesh = original;
    mesh.ensureTopology();
    mesh.recomputeNormals();
    const float w = width;
    int segs = std::clamp(segments, 1, 6);

    if (mesh.selectedEdges.empty()) return {false, 0, "Select edges first"};

    // Only keep edges that actually exist in the mesh and have 2 manifold incident faces
    std::unordered_set<EdgeKey, EdgeKeyHash> bevelSet;
    for (const auto& ek : mesh.selectedEdges) {
        int ei = mesh.findEdgeIndex(ek.a, ek.b);
        if (ei >= 0 && mesh.edges()[ei].faces.size() == 2) {
            bevelSet.insert(ek);
        }
    }
    if (bevelSet.empty()) return {false, 0, "Select manifold edges to bevel"};

    std::vector<Face> oldFaces = mesh.faces;
    std::vector<Vertex> oldVerts = mesh.vertices;
    std::vector<DerivedEdge> oldEdges = mesh.edges();

    // Map directed half-edge (u -> v) -> faceIdx (in oldFaces)
    std::unordered_map<std::pair<uint32_t, uint32_t>, uint32_t, DirHalfEdgeHash> halfEdgeFace;
    halfEdgeFace.reserve(oldFaces.size() * 4);
    for (uint32_t fi = 0; fi < static_cast<uint32_t>(oldFaces.size()); ++fi) {
        const auto& fv = oldFaces[fi].verts;
        for (size_t i = 0; i < fv.size(); ++i) {
            halfEdgeFace[{fv[i], fv[(i + 1) % fv.size()]}] = fi;
        }
    }

    std::unordered_set<uint32_t> touchedVerts;
    for (const auto& ek : bevelSet) {
        touchedVerts.insert(ek.a);
        touchedVerts.insert(ek.b);
    }

    // For every touched vertex, build ordered cyclic fan BEFORE modifying mesh
    std::unordered_map<uint32_t, std::vector<FanStep>> vertFans;
    std::unordered_map<uint32_t, bool> vertFanClosed;
    for (uint32_t v : touchedVerts) {
        bool closed = false;
        vertFans[v] = buildVertexFan(mesh, v, closed);
        vertFanClosed[v] = closed;
    }

    // Reset faces & selection; keep original vertices (unused ones cleaned up via compact())
    mesh.faces.clear();
    mesh.selectedEdges.clear();

    // Replacements for corner (faceIdx, oldVertIdx) -> list of new vertex indices in face CCW order
    std::map<std::pair<uint32_t, uint32_t>, std::vector<uint32_t>> cornerReplace;
    // Direct bevel endpoint vertex for (faceIdx, oldVertIdx) touching a beveled edge
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> bevelCornerVert;
    // Shared edge-slide vertex when 2 faces share a non-beveled spoke (v -> neighbor)
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> spokeSlideVert;

    auto getSpokeSlideVert = [&](uint32_t v, uint32_t nbr) -> uint32_t {
        auto key = std::make_pair(v, nbr);
        auto it = spokeSlideVert.find(key);
        if (it != spokeSlideVert.end()) return it->second;
        Vec3 p = oldVerts[v].pos;
        Vec3 q = oldVerts[nbr].pos;
        float len = (q - p).length();
        float d = std::min(w, len * 0.42f);
        float t = (len > 1e-6f) ? (d / len) : 0.0f;
        uint32_t nv = mesh.addVertex(p + (q - p) * t, false, lerp(oldVerts[v].uv, oldVerts[nbr].uv, t));
        spokeSlideVert[key] = nv;
        return nv;
    };

    // Helper: compute mitered corner inside face fi when BOTH prev & next edges at v are beveled
    auto makeFaceMiterCorner = [&](uint32_t fi, uint32_t v, uint32_t vPrev, uint32_t vNext) -> uint32_t {
        Vec3 p = oldVerts[v].pos;
        Vec3 pPrev = oldVerts[vPrev].pos;
        Vec3 pNext = oldVerts[vNext].pos;
        Vec3 fn = oldFaces[fi].normal;

        float lPrev = (pPrev - p).length();
        float lNext = (pNext - p).length();
        float dPrev = std::min(w, lPrev * 0.42f);
        float dNext = std::min(w, lNext * 0.42f);

        Vec3 dirPrev = (pPrev - p).normalized();
        Vec3 dirNext = (pNext - p).normalized();
        // Inward edge normals in face plane: edge (vPrev->v) has inward fn x (p - pPrev) = -fn x dirPrev
        Vec3 inPrev = (-fn.cross(dirPrev)).normalized();
        Vec3 inNext = fn.cross(dirNext).normalized();
        Vec3 bisector = inPrev + inNext;
        Vec3 newPos;
        if (bisector.lengthSq() > 1e-6f) {
            Vec3 bDir = bisector.normalized();
            float cosH = std::max(0.35f, bDir.dot(inNext));
            float dist = std::min({dPrev, dNext}) / cosH;
            Vec3 fc{};
            for (uint32_t fvi : oldFaces[fi].verts) fc += oldVerts[fvi].pos;
            fc = fc / static_cast<float>(oldFaces[fi].verts.size());
            float maxDist = (fc - p).length() * 0.85f;
            newPos = p + bDir * std::min(dist, maxDist);
        } else {
            newPos = p + inNext * std::min(dPrev, dNext);
        }
        return mesh.addVertex(newPos, false, oldVerts[v].uv);
    };

    // Pass 1: Compute per-(face, v) bevel corner vertices for every face bordering a beveled edge.
    for (uint32_t v : touchedVerts) {
        const auto& fan = vertFans[v];
        for (const auto& step : fan) {
            bool prevBev = bevelSet.count(EdgeKey(v, step.prevVert)) > 0;
            bool nextBev = bevelSet.count(EdgeKey(v, step.nextVert)) > 0;
            if (prevBev && nextBev) {
                uint32_t nv = makeFaceMiterCorner(step.faceIdx, v, step.prevVert, step.nextVert);
                bevelCornerVert[{step.faceIdx, v}] = nv;
                cornerReplace[{step.faceIdx, v}] = {nv};
            } else if (prevBev && !nextBev) {
                uint32_t nv = getSpokeSlideVert(v, step.nextVert);
                bevelCornerVert[{step.faceIdx, v}] = nv;
                cornerReplace[{step.faceIdx, v}] = {nv};
            } else if (!prevBev && nextBev) {
                uint32_t nv = getSpokeSlideVert(v, step.prevVert);
                bevelCornerVert[{step.faceIdx, v}] = nv;
                cornerReplace[{step.faceIdx, v}] = {nv};
            }
        }
    }

    // Pass 2: Build profile chains for every beveled edge end (v, bevelEdgeKey).
    // Cache by unordered pair of endpoint vertices (pA, pB) around vertex v so two meeting
    // beveled edges at a valence k=2 vertex automatically SHARE the exact same profile vertices!
    struct ProfileKey {
        uint32_t vOrig;
        uint32_t a;
        uint32_t b;
        bool operator==(const ProfileKey& o) const { return vOrig == o.vOrig && a == o.a && b == o.b; }
    };
    struct ProfileKeyHash {
        size_t operator()(const ProfileKey& k) const {
            return (static_cast<size_t>(k.vOrig) * 73856093u) ^
                   (static_cast<size_t>(k.a) * 19349663u) ^
                   (static_cast<size_t>(k.b) * 83492791u);
        }
    };
    std::unordered_map<ProfileKey, std::vector<uint32_t>, ProfileKeyHash> profileCache;

    // Returns ordered chain of (segs + 1) vertices from pStart to pEnd around oldVerts[vOrig].
    auto getProfileChain = [&](uint32_t vOrig, uint32_t pStart, uint32_t pEnd) -> std::vector<uint32_t> {
        bool flipped = (pStart > pEnd);
        uint32_t ka = flipped ? pEnd : pStart;
        uint32_t kb = flipped ? pStart : pEnd;
        ProfileKey pk{vOrig, ka, kb};
        auto it = profileCache.find(pk);
        if (it == profileCache.end()) {
            std::vector<uint32_t> chain;
            chain.reserve(static_cast<size_t>(segs) + 1);
            chain.push_back(ka);
            for (int s = 1; s < segs; ++s) {
                float t = static_cast<float>(s) / static_cast<float>(segs);
                Vec3 pos = evalBevelProfile(mesh.vertices[ka].pos, mesh.vertices[kb].pos, oldVerts[vOrig].pos, t, profile);
                Vec2 uv = lerp(mesh.vertices[ka].uv, mesh.vertices[kb].uv, t);
                chain.push_back(mesh.addVertex(pos, false, uv));
            }
            chain.push_back(kb);
            it = profileCache.emplace(pk, std::move(chain)).first;
        }
        std::vector<uint32_t> out = it->second;
        if (flipped) std::reverse(out.begin(), out.end());
        return out;
    };

    // Map (vOrig, beveledNeighbor) -> profile chain going from faceL (edge vOrig->nbr) to faceR (edge nbr->vOrig)
    // Wait: let's store per directed edge (u -> v) the left/right face endpoints clearly!
    struct BevelEdgeData {
        uint32_t u, v;
        uint32_t fL, fR;
        uint32_t uL, vL;
        uint32_t uR, vR;
        std::vector<uint32_t> chainU; // from uL -> uR (segs+1)
        std::vector<uint32_t> chainV; // from vL -> vR (segs+1)
    };
    std::vector<BevelEdgeData> bevelEdgeList;
    bevelEdgeList.reserve(bevelSet.size());
    // Also index by (vOrig, nbr) -> chain ordered along fan direction (from face before spoke to face after spoke)
    std::map<std::pair<uint32_t, uint32_t>, std::vector<uint32_t>> spokeProfileChain;

    for (const auto& ek : bevelSet) {
        auto itL = halfEdgeFace.find({ek.a, ek.b});
        auto itR = halfEdgeFace.find({ek.b, ek.a});
        if (itL == halfEdgeFace.end() || itR == halfEdgeFace.end()) continue;

        BevelEdgeData bd;
        bd.u = ek.a;
        bd.v = ek.b;
        bd.fL = itL->second;
        bd.fR = itR->second;
        bd.uL = bevelCornerVert[{bd.fL, bd.u}];
        bd.vL = bevelCornerVert[{bd.fL, bd.v}];
        bd.uR = bevelCornerVert[{bd.fR, bd.u}];
        bd.vR = bevelCornerVert[{bd.fR, bd.v}];
        bd.chainU = getProfileChain(bd.u, bd.uL, bd.uR);
        bd.chainV = getProfileChain(bd.v, bd.vL, bd.vR);

        // At vertex u: face fL has outgoing spoke (u -> v), face fR has incoming spoke (v -> u).
        // So walking the fan at u (fL -> fR across spoke u->v) goes from uL to uR!
        spokeProfileChain[{bd.u, bd.v}] = bd.chainU;
        // At vertex v: face fR has outgoing spoke (v -> u), face fL has incoming spoke (u -> v).
        // So walking the fan at v (fR -> fL across spoke v->u) goes from vR to vL!
        std::vector<uint32_t> revV = bd.chainV;
        std::reverse(revV.begin(), revV.end());
        spokeProfileChain[{bd.v, bd.u}] = std::move(revV);

        bevelEdgeList.push_back(std::move(bd));
    }

    // Pass 3: Handle non-beveled faces at touched vertices & build corner patches (zero holes, zero T-junctions!).
    struct PendingCap {
        std::vector<uint32_t> verts;
        uint32_t materialIndex;
        bool smooth;
    };
    std::vector<PendingCap> cornerCaps;

    for (uint32_t v : touchedVerts) {
        const auto& fan = vertFans[v];
        if (fan.empty()) continue;

        // Identify spoke indices (0..fan.size()-1) where fan[i].nextVert is a beveled spoke.
        std::vector<size_t> bevSpokeIdx;
        for (size_t i = 0; i < fan.size(); ++i) {
            if (bevelSet.count(EdgeKey(v, fan[i].nextVert)) > 0) {
                bevSpokeIdx.push_back(i);
            }
        }
        size_t k = bevSpokeIdx.size();
        if (k == 0) continue;

        uint32_t mat = oldFaces[fan[0].faceIdx].materialIndex;
        bool smooth = oldFaces[fan[0].faceIdx].smooth;

        if (k == 1) {
            // Exactly 1 beveled spoke leaving vertex v (spoke = fan[b].nextVert, between fan[b] and fan[(b+1)%m]).
            size_t b = bevSpokeIdx[0];
            size_t m = fan.size();
            if (!vertFanClosed[v] || m < 3) continue;

            // fan[b] has nextVert beveled -> replaced by spokeSlideVert(v, fan[b].prevVert) = qLast
            // fan[(b+1)%m] has prevVert beveled -> replaced by spokeSlideVert(v, fan[(b+1)%m].nextVert) = qFirst
            // Remaining faces in fan order are: fan[(b+2)%m], ..., fan[(b+m-1)%m] (total m - 2 faces).
            auto chainIt = spokeProfileChain.find({v, fan[b].nextVert});
            if (chainIt == spokeProfileChain.end()) continue;
            // chain runs from fan[b]'s corner (qLast) -> fan[(b+1)%m]'s corner (qFirst).
            // Going around the remaining sector from fan[(b+1)%m] -> fan[(b+2)%m] -> ... -> fan[b],
            // the remaining face(s) connect qFirst -> ... -> qLast, which is the REVERSE of chain!
            std::vector<uint32_t> revChain = chainIt->second;
            std::reverse(revChain.begin(), revChain.end());

            if (m == 3) {
                // Single non-beveled face fan[(b+2)%3]: replace v directly with revChain [qFirst .. qLast]!
                uint32_t midFace = fan[(b + 2) % 3].faceIdx;
                cornerReplace[{midFace, v}] = revChain;
            } else {
                // Valence >= 4: insert qFirst before v on fan[(b+2)%m], insert qLast after v on fan[(b+m-1)%m],
                // and cap the wedge (v, qLast, ...chain..., qFirst) — wait check winding!
                // fan[(b+2)%m] has prevVert == fan[(b+1)%m].nextVert (which holds qFirst!).
                // Its old path was (prevVert -> v -> nextVert); inserting qFirst makes it (prevVert -> qFirst -> v -> nextVert)!
                uint32_t fAfter = fan[(b + 2) % m].faceIdx;
                uint32_t fBefore = fan[(b + m - 1) % m].faceIdx;
                uint32_t qFirst = revChain.front();
                uint32_t qLast = revChain.back();
                cornerReplace[{fAfter, v}] = {qFirst, v};
                cornerReplace[{fBefore, v}] = {v, qLast};
                // Wedge cap shares:
                // - with fAfter: (v -> qFirst), opposite of fAfter's (qFirst -> v)!
                // - with bevel strip: revChain (qFirst -> ... -> qLast), opposite of strip's (qLast -> ... -> qFirst)!
                // - with fBefore: (qLast -> v), opposite of fBefore's (v -> qLast)!
                std::vector<uint32_t> cap;
                cap.reserve(revChain.size() + 1);
                cap.push_back(v);
                for (uint32_t cv : revChain) cap.push_back(cv);
                cornerCaps.push_back({std::move(cap), mat, smooth});
            }
            continue;
        }

        // k >= 2 beveled spokes around vertex v!
        // Walk sectors between consecutive beveled spokes.
        // Sector s runs from face (bevSpokeIdx[s] + 1) % m to bevSpokeIdx[(s + 1) % k].
        bool needsCornerFill = (k >= 3);
        std::vector<uint32_t> ring; // closed CCW boundary ring around corner v (viewed from outside)
        size_t m = fan.size();

        for (size_t s = 0; s < k; ++s) {
            size_t bCurr = bevSpokeIdx[s];
            size_t bNext = bevSpokeIdx[(s + 1) % k];

            // First, append the bevel spoke profile chain across spoke bCurr (from fan[bCurr] -> fan[(bCurr+1)%m])
            auto cit = spokeProfileChain.find({v, fan[bCurr].nextVert});
            if (cit != spokeProfileChain.end()) {
                for (uint32_t rv : cit->second) {
                    if (ring.empty() || ring.back() != rv) ring.push_back(rv);
                }
            }

            // Count faces in sector after bCurr up to and including bNext
            size_t sectorCount = (bNext + m - bCurr) % m;
            if (sectorCount == 0) sectorCount = m;

            if (sectorCount == 1) {
                // Single face fan[bNext] between two beveled spokes -> 1 miter corner (already the end of chain!)
            } else if (sectorCount == 2) {
                // Two faces sharing 1 non-beveled spoke -> 1 shared spokeSlideVert (already the end of chain!)
            } else if (sectorCount == 3) {
                // Middle face fan[(bCurr + 2) % m] bridges qStart -> qEnd!
                needsCornerFill = true;
                uint32_t fMid = fan[(bCurr + 2) % m].faceIdx;
                uint32_t qStart = bevelCornerVert[{fan[(bCurr + 1) % m].faceIdx, v}];
                uint32_t qEnd = bevelCornerVert[{fan[bNext].faceIdx, v}];
                cornerReplace[{fMid, v}] = {qStart, qEnd};
                if (ring.empty() || ring.back() != qStart) ring.push_back(qStart);
                if (ring.back() != qEnd) ring.push_back(qEnd);
            } else {
                // >= 4 faces in sector: keep v in middle faces, split first & last untouched faces
                needsCornerFill = true;
                uint32_t fFirst = fan[(bCurr + 2) % m].faceIdx;
                uint32_t fLast = fan[(bNext + m - 1) % m].faceIdx;
                uint32_t qStart = bevelCornerVert[{fan[(bCurr + 1) % m].faceIdx, v}];
                uint32_t qEnd = bevelCornerVert[{fan[bNext].faceIdx, v}];
                cornerReplace[{fFirst, v}] = {qStart, v};
                cornerReplace[{fLast, v}] = {v, qEnd};
                if (ring.empty() || ring.back() != qStart) ring.push_back(qStart);
                ring.push_back(v);
                ring.push_back(qEnd);
            }
        }

        if (ring.size() >= 2 && ring.front() == ring.back()) ring.pop_back();

        if (needsCornerFill && vertFanClosed[v] && ring.size() >= 3) {
            // Check ring orientation against average incident face normal at v:
            // Because we walked the fan in the direction (prev -> next) around v,
            // wait: around a CCW vertex fan on the outside of a cube, walking from face A (prev -> v -> next)
            // to face B across (v -> next) walks CLOCKWISE around v when viewed from outside!
            // Therefore, reversing `ring` makes it CCW when viewed from outside!
            // Let's verify using exact half-edge match with spokeProfileChain!
            // On beveled spoke (u -> v): bevel strip's last edge at u goes from chainU[0] (fL) -> chainU[segs] (fR)
            // in the strip face `{v_r, u_r, u_{r+1}, v_{r+1}}`! Notice strip traverses `(u_r -> u_{r+1})`,
            // which is FORWARD along chainU! So the corner patch adjacent to strip MUST traverse `(u_{r+1} -> u_r)`,
            // which is the REVERSE of `ring`!!
            std::reverse(ring.begin(), ring.end());

            if (segs == 1) {
                cornerCaps.push_back({ring, mat, smooth});
            } else {
                // Smooth multi-segment corner dome: compute rounded center vertex
                Vec3 centroid{};
                Vec2 uvCentroid{};
                for (uint32_t rv : ring) {
                    centroid += mesh.vertices[rv].pos;
                    uvCentroid += mesh.vertices[rv].uv;
                }
                centroid = centroid / static_cast<float>(ring.size());
                uvCentroid = uvCentroid / static_cast<float>(ring.size());
                // Blend centroid toward original corner according to profile for smooth spherical dome!
                float domeFactor = std::clamp(profile * 0.72f, 0.0f, 0.85f);
                Vec3 domePos = lerp(centroid, oldVerts[v].pos, domeFactor);
                uint32_t cVert = mesh.addVertex(domePos, false, uvCentroid);

                if (segs == 2 && ring.size() == k * 2) {
                    // Pure quad corner grid! Every vertex ring[2*i] is a corner, ring[2*i+1] is edge midpoint.
                    // Wait: after reversing `ring`, identify which parity is the corner vs midpoint!
                    // Easier: for each even/odd check if ring[0] is in bevelCornerVert?
                    // Actually, before reversal, index 0 was a corner (`chain[0]`), index 1 was midpoint, ...,
                    // index 2k-1 was midpoint. After reversing, index 0 is midpoint, index 1 is corner!
                    // Rotating by 1 places corners at even indices (0, 2, 4...) and midpoints at odd indices!
                    size_t R = ring.size();
                    for (size_t i = 0; i < k; ++i) {
                        uint32_t mPrev = ring[(2 * i) % R];
                        uint32_t cCurr = ring[(2 * i + 1) % R];
                        uint32_t mNext = ring[(2 * i + 2) % R];
                        cornerCaps.push_back({{mPrev, cCurr, mNext, cVert}, mat, true});
                    }
                } else {
                    size_t R = ring.size();
                    for (size_t i = 0; i < R; ++i) {
                        cornerCaps.push_back({{ring[i], ring[(i + 1) % R], cVert}, mat, true});
                    }
                }
            }
        }
    }

    // Pass 4: Emit rebuilt original faces using cornerReplace
    for (uint32_t fi = 0; fi < static_cast<uint32_t>(oldFaces.size()); ++fi) {
        const auto& f = oldFaces[fi];
        std::vector<uint32_t> newVerts;
        newVerts.reserve(f.verts.size() + 4);
        for (uint32_t vi : f.verts) {
            auto it = cornerReplace.find({fi, vi});
            if (it != cornerReplace.end()) {
                for (uint32_t nv : it->second) {
                    if (newVerts.empty() || newVerts.back() != nv) newVerts.push_back(nv);
                }
            } else {
                if (newVerts.empty() || newVerts.back() != vi) newVerts.push_back(vi);
            }
        }
        if (newVerts.size() >= 2 && newVerts.front() == newVerts.back()) newVerts.pop_back();
        if (newVerts.size() >= 3) {
            uint32_t nfi = mesh.addFace(newVerts, f.materialIndex, f.selected);
            mesh.faces[nfi].smooth = f.smooth;
            mesh.faces[nfi].sourceFaceId = f.sourceFaceId;
        }
    }

    // Pass 5: Emit bevel strip quads with topologically guaranteed outward CCW winding!
    for (const auto& bd : bevelEdgeList) {
        uint32_t mat = oldFaces[bd.fL].materialIndex;
        bool smooth = (segs > 1) || oldFaces[bd.fL].smooth || oldFaces[bd.fR].smooth;
        for (int r = 0; r < segs; ++r) {
            uint32_t u0 = bd.chainU[r];
            uint32_t v0 = bd.chainV[r];
            uint32_t u1 = bd.chainU[r + 1];
            uint32_t v1 = bd.chainV[r + 1];
            uint32_t nfi = mesh.addFace({v0, u0, u1, v1}, mat, false);
            mesh.faces[nfi].smooth = smooth;
            if (r == segs / 2) {
                mesh.selectedEdges.insert(EdgeKey(u0, v0));
            }
        }
    }

    // Pass 6: Emit corner caps
    for (const auto& cap : cornerCaps) {
        if (cap.verts.size() >= 3) {
            uint32_t nfi = mesh.addFace(cap.verts, cap.materialIndex, false);
            mesh.faces[nfi].smooth = cap.smooth;
        }
    }

    mesh.compact();
    if (!safeBevel(original, mesh))
        return {false, 0, "Bevel would collapse or break the surface. Adjust width or segments."};
    original = std::move(mesh);
    return {true, static_cast<uint32_t>(bevelEdgeList.size()), "Beveled edges"};
}

OpResult bevelFaces(Mesh& mesh, float width, int segments, float profile) {
    std::unordered_map<EdgeKey, int, EdgeKeyHash> counts;
    for (const auto& f : mesh.faces) {
        if (!f.selected) continue;
        for (size_t i = 0; i < f.verts.size(); ++i) {
            counts[EdgeKey(f.verts[i], f.verts[(i + 1) % f.verts.size()])]++;
        }
    }
    if (counts.empty()) return {false, 0, "Select faces first"};

    auto previousEdges = std::move(mesh.selectedEdges);
    mesh.selectedEdges.clear();
    for (const auto& [ek, cnt] : counts) {
        if (cnt == 1) mesh.selectedEdges.insert(ek);
    }
    // If entire closed shell is selected (no boundary edges), bevel all edges of selected faces!
    if (mesh.selectedEdges.empty()) {
        for (const auto& [ek, cnt] : counts) {
            mesh.selectedEdges.insert(ek);
        }
    }
    auto result = bevelEdges(mesh, width, segments, profile);
    if (!result.ok) mesh.selectedEdges = std::move(previousEdges);
    return result;
}

OpResult bevelVertices(Mesh& original, float width) {
    if (!(width > 0 && width <= 0.45f)) return {false, 0, "Invalid bevel width"};
    Mesh mesh = original;
    mesh.ensureTopology();
    mesh.recomputeNormals();
    const float w = width;

    std::unordered_set<uint32_t> selVerts;
    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
        if (mesh.vertices[i].selected) selVerts.insert(i);
    }
    if (selVerts.empty()) return {false, 0, "Select vertices to bevel"};

    std::vector<Face> oldFaces = mesh.faces;
    std::vector<Vertex> oldVerts = mesh.vertices;

    std::unordered_map<uint32_t, std::vector<FanStep>> fans;
    std::unordered_map<uint32_t, bool> closedMap;
    for (uint32_t v : selVerts) {
        bool closed = false;
        fans[v] = buildVertexFan(mesh, v, closed);
        closedMap[v] = closed;
    }

    mesh.faces.clear();
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> edgeSplit;
    auto getSplit = [&](uint32_t v, uint32_t nbr) -> uint32_t {
        auto key = std::make_pair(v, nbr);
        auto it = edgeSplit.find(key);
        if (it != edgeSplit.end()) return it->second;
        Vec3 p = oldVerts[v].pos;
        Vec3 q = oldVerts[nbr].pos;
        float len = (q - p).length();
        float d = std::min(w, len * 0.42f);
        float t = (len > 1e-6f) ? (d / len) : 0.0f;
        uint32_t nv = mesh.addVertex(p + (q - p) * t, true, lerp(oldVerts[v].uv, oldVerts[nbr].uv, t));
        edgeSplit[key] = nv;
        return nv;
    };

    for (const auto& f : oldFaces) {
        std::vector<uint32_t> nv;
        size_t n = f.verts.size();
        for (size_t i = 0; i < n; ++i) {
            uint32_t v = f.verts[i];
            if (!selVerts.count(v)) {
                nv.push_back(v);
            } else {
                uint32_t vp = f.verts[(i + n - 1) % n];
                uint32_t vn = f.verts[(i + 1) % n];
                nv.push_back(getSplit(v, vp));
                nv.push_back(getSplit(v, vn));
            }
        }
        uint32_t nfi = mesh.addFace(nv, f.materialIndex, f.selected);
        mesh.faces[nfi].smooth = f.smooth;
    }

    // Add chamfer cap polygon at each closed beveled vertex
    for (uint32_t v : selVerts) {
        if (!closedMap[v] || fans[v].size() < 3) continue;
        std::vector<uint32_t> cap;
        cap.reserve(fans[v].size());
        for (const auto& step : fans[v]) {
            cap.push_back(getSplit(v, step.prevVert));
        }
        // Walking fan is CW from outside -> reverse for CCW outward normal!
        std::reverse(cap.begin(), cap.end());
        uint32_t mat = oldFaces[fans[v][0].faceIdx].materialIndex;
        mesh.addFace(cap, mat, true);
    }

    for (uint32_t v : selVerts) {
        if (v < mesh.vertices.size()) mesh.vertices[v].selected = false;
    }
    mesh.compact();
    if (!safeBevel(original, mesh))
        return {false, 0, "Vertex bevel would collapse or break the surface. Adjust width."};
    original = std::move(mesh);
    return {true, static_cast<uint32_t>(selVerts.size()), "Beveled vertices"};
}

OpResult loopCut(Mesh& mesh, uint32_t edgeIndex, float slide, int cuts) {
    mesh.ensureTopology();
    const auto& edges = mesh.edges();
    if (edgeIndex >= edges.size()) return {false, 0, "Pick an edge on a quad loop"};

    int numCuts = std::clamp(cuts, 1, 8);
    float slideClamped = std::clamp(slide, 0.05f, 0.95f);

    // Traverse quad ring propagating CONSISTENT directed orientation (uSide0 -> vSide1)
    // so multi-cut and off-center slide NEVER zigzag!
    std::unordered_map<EdgeKey, std::pair<uint32_t, uint32_t>, EdgeKeyHash> directedRing;
    std::unordered_set<uint32_t> visitedFaces;
    std::queue<std::tuple<uint32_t, uint32_t, uint32_t>> q; // edgeIdx, uSide0, vSide1

    EdgeKey startKey(edges[edgeIndex].v0, edges[edgeIndex].v1);
    directedRing[startKey] = {edges[edgeIndex].v0, edges[edgeIndex].v1};
    q.push({edgeIndex, edges[edgeIndex].v0, edges[edgeIndex].v1});

    while (!q.empty()) {
        auto [ei, u0, v1] = q.front();
        q.pop();
        const auto& e = edges[ei];
        for (uint32_t fi : e.faces) {
            if (visitedFaces.count(fi)) continue;
            const auto& f = mesh.faces[fi];
            if (f.verts.size() != 4) continue;
            uint32_t oppU = 0, oppV = 0;
            if (!findOppositeQuadEdgeDirected(f, u0, v1, oppU, oppV)) continue;
            visitedFaces.insert(fi);
            EdgeKey oppKey(oppU, oppV);
            if (!directedRing.count(oppKey)) {
                directedRing[oppKey] = {oppU, oppV};
                int nextIdx = mesh.findEdgeIndex(oppU, oppV);
                if (nextIdx >= 0) q.push({static_cast<uint32_t>(nextIdx), oppU, oppV});
            }
        }
    }

    if (visitedFaces.empty()) return {false, 0, "Edge is not part of a quad ring"};

    // Compute cut parameters t_k in (0, 1)
    std::vector<float> tValues(static_cast<size_t>(numCuts));
    if (numCuts == 1) {
        tValues[0] = slideClamped;
    } else {
        float shift = (slideClamped - 0.5f) * (1.0f / static_cast<float>(numCuts + 1));
        for (int k = 0; k < numCuts; ++k) {
            float base = static_cast<float>(k + 1) / static_cast<float>(numCuts + 1);
            tValues[static_cast<size_t>(k)] = std::clamp(base + shift, 0.02f, 0.98f);
        }
    }

    // Create `numCuts` split vertices along each ring edge in consistent (uSide0 -> vSide1) direction.
    std::unordered_map<EdgeKey, std::vector<uint32_t>, EdgeKeyHash> splitVerts;
    for (const auto& [ek, dirPair] : directedRing) {
        uint32_t u = dirPair.first;
        uint32_t v = dirPair.second;
        std::vector<uint32_t> sv;
        sv.reserve(static_cast<size_t>(numCuts));
        for (float t : tValues) {
            Vec3 p = lerp(mesh.vertices[u].pos, mesh.vertices[v].pos, t);
            Vec2 uv = lerp(mesh.vertices[u].uv, mesh.vertices[v].uv, t);
            sv.push_back(mesh.addVertex(p, false, uv));
        }
        splitVerts[ek] = std::move(sv);
    }

    // A strip ending at a triangle or cap still splits its shared edge.
    // Splice those vertices into every unvisited neighbor in local winding order.
    for (uint32_t fi = 0; fi < mesh.faces.size(); ++fi) {
        if (visitedFaces.count(fi)) continue;
        auto& face = mesh.faces[fi];
        std::vector<uint32_t> loop;
        for (size_t i = 0; i < face.verts.size(); ++i) {
            const uint32_t u = face.verts[i], v = face.verts[(i+1) % face.verts.size()];
            loop.push_back(u);
            auto it = splitVerts.find(EdgeKey(u,v));
            if (it == splitVerts.end()) continue;
            const auto& chain = it->second;
            if (directedRing.at(it->first).first == u)
                loop.insert(loop.end(), chain.begin(), chain.end());
            else loop.insert(loop.end(), chain.rbegin(), chain.rend());
        }
        face.verts = std::move(loop);
    }
    for (const auto& [key, chain] : splitVerts) {
        bool sharp = mesh.sharpEdges.erase(key) > 0;
        float crease = mesh.edgeCrease(key.a, key.b);
        mesh.edgeCreases.erase(key);
        auto [prev, end] = directedRing.at(key);
        auto inherit = [&](uint32_t next) {
            EdgeKey edge(prev, next);
            if (sharp) mesh.sharpEdges.insert(edge);
            if (crease > 0) mesh.edgeCreases[edge] = crease;
            prev = next;
        };
        for (auto vi : chain) inherit(vi);
        inherit(end);
    }

    // Split each visited quad into (numCuts + 1) clean quads
    mesh.selectedEdges.clear();
    uint32_t newEdgeCount = 0;

    for (uint32_t fi : visitedFaces) {
        Face f = mesh.faces[fi];
        int cutIdx = -1;
        for (int i = 0; i < 2; ++i) {
            EdgeKey e0(f.verts[i], f.verts[i + 1]);
            EdgeKey e2(f.verts[(i + 2) % 4], f.verts[(i + 3) % 4]);
            if (directedRing.count(e0) && directedRing.count(e2)) {
                cutIdx = i;
                break;
            }
        }
        if (cutIdx < 0) continue;

        uint32_t v0 = f.verts[cutIdx];
        uint32_t v1 = f.verts[(cutIdx + 1) % 4];
        uint32_t v2 = f.verts[(cutIdx + 2) % 4];
        uint32_t v3 = f.verts[(cutIdx + 3) % 4];

        EdgeKey ek01(v0, v1);
        EdgeKey ek32(v3, v2);
        auto dir01 = directedRing[ek01];
        auto dir32 = directedRing[ek32];

        // Build chain along edge v0 -> v1
        std::vector<uint32_t> rowA;
        rowA.reserve(static_cast<size_t>(numCuts) + 2);
        rowA.push_back(v0);
        const auto& sv01 = splitVerts[ek01];
        if (dir01.first == v0) {
            for (uint32_t sv : sv01) rowA.push_back(sv);
        } else {
            for (auto it = sv01.rbegin(); it != sv01.rend(); ++it) rowA.push_back(*it);
        }
        rowA.push_back(v1);

        // Build parallel chain along edge v3 -> v2
        std::vector<uint32_t> rowB;
        rowB.reserve(static_cast<size_t>(numCuts) + 2);
        rowB.push_back(v3);
        const auto& sv32 = splitVerts[ek32];
        if (dir32.first == v3) {
            for (uint32_t sv : sv32) rowB.push_back(sv);
        } else {
            for (auto it = sv32.rbegin(); it != sv32.rend(); ++it) rowB.push_back(*it);
        }
        rowB.push_back(v2);

        // First slice replaces original face, remaining slices appended
        mesh.faces[fi].verts = {rowA[0], rowA[1], rowB[1], rowB[0]};
        mesh.faces[fi].selected = false;
        for (int k = 1; k <= numCuts; ++k) {
            uint32_t nfi = mesh.addFace({rowA[k], rowA[k + 1], rowB[k + 1], rowB[k]}, f.materialIndex, false);
            mesh.faces[nfi].smooth = f.smooth;
            mesh.faces[nfi].sourceFaceId = f.sourceFaceId;
            mesh.selectedEdges.insert(EdgeKey(rowA[k], rowB[k]));
            ++newEdgeCount;
        }
    }

    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, newEdgeCount, "Added loop cut"};
}

OpResult subdivideCatmullClark(Mesh& mesh, int levels) {
    int lv = std::clamp(levels, 1, 3);
    if (mesh.faces.empty()) return {false, 0, "Empty mesh"};

    for (int step = 0; step < lv; ++step) {
        mesh.ensureTopology();
        const auto& edges = mesh.edges();
        size_t numV = mesh.vertices.size();
        size_t numF = mesh.faces.size();
        size_t numE = edges.size();

        // 1. Face points (position + UV)
        std::vector<Vec3> facePoints(numF);
        std::vector<Vec2> faceUVs(numF);
        for (size_t fi = 0; fi < numF; ++fi) {
            const auto& fv = mesh.faces[fi].verts;
            Vec3 p{}; Vec2 uv{};
            for (uint32_t vi : fv) {
                p += mesh.vertices[vi].pos;
                uv += mesh.vertices[vi].uv;
            }
            float inv = fv.empty() ? 1.0f : (1.0f / static_cast<float>(fv.size()));
            facePoints[fi] = p * inv;
            faceUVs[fi] = uv * inv;
        }

        // 2. Edge points (with OpenSubdiv semi-sharp crease weighting)
        std::vector<Vec3> edgePoints(numE);
        std::vector<Vec2> edgeUVs(numE);
        std::vector<Vec3> edgeMidpoints(numE);
        for (uint32_t ei = 0; ei < static_cast<uint32_t>(numE); ++ei) {
            const auto& e = edges[ei];
            Vec3 mid = (mesh.vertices[e.v0].pos + mesh.vertices[e.v1].pos) * 0.5f;
            edgeMidpoints[ei] = mid;
            edgeUVs[ei] = (mesh.vertices[e.v0].uv + mesh.vertices[e.v1].uv) * 0.5f;
            if (e.faces.size() == 2) {
                Vec3 smoothPt = (mesh.vertices[e.v0].pos + mesh.vertices[e.v1].pos +
                                 facePoints[e.faces[0]] + facePoints[e.faces[1]]) * 0.25f;
                float crease = std::clamp(e.crease, 0.0f, 1.0f);
                edgePoints[ei] = (crease > 1e-4f) ? lerp(smoothPt, mid, crease) : smoothPt;
            } else {
                edgePoints[ei] = mid;
            }
        }

        // 3. Updated original vertices (smooth, crease, corner, boundary rules)
        Mesh next;
        next.smoothShading = mesh.smoothShading;
        next.autoSmoothAngleDeg = mesh.autoSmoothAngleDeg;
        next.vertices.reserve(numV + numF + numE);

        for (uint32_t vi = 0; vi < static_cast<uint32_t>(numV); ++vi) {
            const Vec3& P = mesh.vertices[vi].pos;
            const auto& vEdges = mesh.vertexEdges(vi);
            const auto& vFaces = mesh.vertexFaces(vi);

            std::vector<uint32_t> boundaryEdges;
            std::vector<uint32_t> creasedEdges;
            float creaseSum = 0.0f;
            for (uint32_t ei : vEdges) {
                if (edges[ei].faces.size() < 2) boundaryEdges.push_back(ei);
                if (edges[ei].crease > 1e-4f) {
                    creasedEdges.push_back(ei);
                    creaseSum += edges[ei].crease;
                }
            }

            Vec3 smoothPos = P;
            if (!vFaces.empty() && !vEdges.empty()) {
                Vec3 F{};
                for (uint32_t fi : vFaces) F += facePoints[fi];
                F = F / static_cast<float>(vFaces.size());

                Vec3 R{};
                for (uint32_t ei : vEdges) R += edgeMidpoints[ei];
                R = R / static_cast<float>(vEdges.size());

                float n = static_cast<float>(vEdges.size());
                smoothPos = (F + 2.0f * R + (n - 3.0f) * P) / n;
            }

            Vec3 finalPos = smoothPos;
            if (!boundaryEdges.empty()) {
                if (boundaryEdges.size() == 2) {
                    uint32_t o0 = (edges[boundaryEdges[0]].v0 == vi) ? edges[boundaryEdges[0]].v1 : edges[boundaryEdges[0]].v0;
                    uint32_t o1 = (edges[boundaryEdges[1]].v0 == vi) ? edges[boundaryEdges[1]].v1 : edges[boundaryEdges[1]].v0;
                    finalPos = (P * 6.0f + mesh.vertices[o0].pos + mesh.vertices[o1].pos) * 0.125f;
                } else {
                    finalPos = P; // corner of open boundary stays pinned
                }
            } else if (creasedEdges.size() == 2) {
                uint32_t o0 = (edges[creasedEdges[0]].v0 == vi) ? edges[creasedEdges[0]].v1 : edges[creasedEdges[0]].v0;
                uint32_t o1 = (edges[creasedEdges[1]].v0 == vi) ? edges[creasedEdges[1]].v1 : edges[creasedEdges[1]].v0;
                Vec3 creasePos = (P * 6.0f + mesh.vertices[o0].pos + mesh.vertices[o1].pos) * 0.125f;
                float avgCrease = std::clamp(creaseSum * 0.5f, 0.0f, 1.0f);
                finalPos = lerp(smoothPos, creasePos, avgCrease);
            } else if (creasedEdges.size() >= 3) {
                float avgCrease = std::clamp(creaseSum / static_cast<float>(creasedEdges.size()), 0.0f, 1.0f);
                finalPos = lerp(smoothPos, P, avgCrease);
            }

            next.addVertex(finalPos, mesh.vertices[vi].selected, mesh.vertices[vi].uv);
        }

        uint32_t faceVertBase = static_cast<uint32_t>(next.vertices.size());
        for (size_t fi = 0; fi < numF; ++fi) next.addVertex(facePoints[fi], false, faceUVs[fi]);

        uint32_t edgeVertBase = static_cast<uint32_t>(next.vertices.size());
        for (size_t ei = 0; ei < numE; ++ei) next.addVertex(edgePoints[ei], false, edgeUVs[ei]);

        // Propagate creases & sharp flags onto the 2 child half-edges of each parent edge
        for (uint32_t ei = 0; ei < static_cast<uint32_t>(numE); ++ei) {
            const auto& e = edges[ei];
            uint32_t ev = edgeVertBase + ei;
            if (e.sharp) {
                next.sharpEdges.insert(EdgeKey(e.v0, ev));
                next.sharpEdges.insert(EdgeKey(e.v1, ev));
            }
            if (e.crease > 1e-4f) {
                // Fully sharp crease (1.0) stays 1.0; semi-sharp decays smoothly
                float nextCrease = (e.crease >= 0.999f) ? 1.0f : std::max(0.0f, e.crease - 0.35f);
                if (nextCrease > 1e-4f) {
                    next.edgeCreases[EdgeKey(e.v0, ev)] = nextCrease;
                    next.edgeCreases[EdgeKey(e.v1, ev)] = nextCrease;
                }
            }
        }

        // 4. Connect each n-gon into n quads
        next.faces.reserve(numF * 4);
        for (size_t fi = 0; fi < numF; ++fi) {
            const auto& f = mesh.faces[fi];
            size_t n = f.verts.size();
            uint32_t fvi = faceVertBase + static_cast<uint32_t>(fi);
            for (size_t i = 0; i < n; ++i) {
                uint32_t vPrev = f.verts[(i + n - 1) % n];
                uint32_t vCurr = f.verts[i];
                uint32_t vNext = f.verts[(i + 1) % n];
                int eiPrev = mesh.findEdgeIndex(vPrev, vCurr);
                int eiNext = mesh.findEdgeIndex(vCurr, vNext);
                if (eiPrev < 0 || eiNext < 0) continue;
                uint32_t ePrev = edgeVertBase + static_cast<uint32_t>(eiPrev);
                uint32_t eNext = edgeVertBase + static_cast<uint32_t>(eiNext);
                uint32_t nfi = next.addFace({vCurr, eNext, fvi, ePrev}, f.materialIndex, f.selected);
                next.faces[nfi].smooth = f.smooth;
                next.faces[nfi].sourceFaceId = f.sourceFaceId;
            }
        }

        next.recomputeNormals();
        mesh = std::move(next);
    }

    return {true, static_cast<uint32_t>(mesh.faces.size()), "Catmull-Clark subdivided"};
}

OpResult subdivideSimple(Mesh& mesh, int levels) {
    int lv = std::clamp(levels, 1, 3);
    if (mesh.faces.empty()) return {false, 0, "Empty mesh"};
    for (int step = 0; step < lv; ++step) {
        mesh.ensureTopology();
        const auto& edges = mesh.edges();
        std::unordered_map<EdgeKey, uint32_t, EdgeKeyHash> eMid;
        for (const auto& e : edges) {
            Vec3 mid = (mesh.vertices[e.v0].pos + mesh.vertices[e.v1].pos) * 0.5f;
            Vec2 uv = (mesh.vertices[e.v0].uv + mesh.vertices[e.v1].uv) * 0.5f;
            eMid[EdgeKey(e.v0, e.v1)] = mesh.addVertex(mid, false, uv);
        }
        for (const auto& [edge, mid] : eMid) {
            for (auto* set : {&mesh.sharpEdges, &mesh.selectedEdges}) {
                if (set->erase(edge)) {
                    set->emplace(edge.a, mid);
                    set->emplace(mid, edge.b);
                }
            }
            if (auto item = mesh.edgeCreases.extract(edge); item)
                mesh.edgeCreases[{edge.a,mid}] = mesh.edgeCreases[{mid,edge.b}] = item.mapped();
        }
        std::vector<Face> oldFaces = mesh.faces;
        mesh.faces.clear();
        for (const auto& f : oldFaces) {
            Vec3 c{}; Vec2 uv{};
            for (uint32_t vi : f.verts) {
                c += mesh.vertices[vi].pos;
                uv += mesh.vertices[vi].uv;
            }
            float inv = 1.0f / static_cast<float>(f.verts.size());
            uint32_t cIdx = mesh.addVertex(c * inv, false, uv * inv);

            size_t n = f.verts.size();
            for (size_t i = 0; i < n; ++i) {
                uint32_t vp = f.verts[(i + n - 1) % n];
                uint32_t vc = f.verts[i];
                uint32_t vn = f.verts[(i + 1) % n];
                uint32_t nfi = mesh.addFace({vc, eMid[EdgeKey(vc, vn)], cIdx, eMid[EdgeKey(vp, vc)]}, f.materialIndex, f.selected);
                mesh.faces[nfi].smooth = f.smooth;
                mesh.faces[nfi].sourceFaceId = f.sourceFaceId;
            }
        }
        mesh.markTopologyDirty();
        mesh.recomputeNormals();
    }
    return {true, static_cast<uint32_t>(mesh.faces.size()), "Subdivided mesh"};
}

// +1 if an existing face traverses the boundary in the proposed direction.
static int boundaryDirection(const Mesh& mesh, uint32_t u, uint32_t v) {
    int ei = mesh.findEdgeIndex(u, v);
    if (ei < 0) return 0;
    const auto& edge = mesh.edges()[ei];
    if (edge.faces.size() != 1) return 2;
    const auto& loop = mesh.faces[edge.faces.front()].verts;
    for (size_t i = 0; i < loop.size(); ++i)
        if (loop[i] == u) return loop[(i+1)%loop.size()] == v ? 1 : -1;
    return 0;
}

OpResult bridgeSelectedEdges(Mesh& mesh, int segments) {
    if (mesh.selectedEdges.size() < 2) {
        return {false, 0, "Select 2 edges or 2 edge loops to bridge"};
    }
    int segs = std::clamp(segments, 1, 8);

    // Group selected edges into connected chains/loops.
    std::unordered_map<uint32_t, std::vector<uint32_t>> adj;
    for (const auto& ek : mesh.selectedEdges) {
        adj[ek.a].push_back(ek.b);
        adj[ek.b].push_back(ek.a);
    }

    std::unordered_set<uint32_t> visited;
    struct Chain { std::vector<uint32_t> verts; bool closed = false; };
    std::vector<Chain> chains;

    for (const auto& [vStart, nbrs] : adj) {
        if (visited.count(vStart)) continue;
        // Prefer starting at degree-1 endpoint for open chains
        uint32_t start = vStart;
        std::queue<uint32_t> bfs;
        std::vector<uint32_t> comp;
        bfs.push(vStart);
        visited.insert(vStart);
        while (!bfs.empty()) {
            uint32_t u = bfs.front(); bfs.pop();
            comp.push_back(u);
            if (adj[u].size() == 1) start = u;
            for (uint32_t w : adj[u]) {
                if (!visited.count(w)) { visited.insert(w); bfs.push(w); }
            }
        }
        // Walk linear chain from `start`
        Chain ch;
        std::unordered_set<uint32_t> usedV;
        uint32_t cur = start;
        uint32_t prev = UINT32_MAX;
        while (true) {
            ch.verts.push_back(cur);
            usedV.insert(cur);
            uint32_t next = UINT32_MAX;
            for (uint32_t w : adj[cur]) {
                if (w != prev && !usedV.count(w)) { next = w; break; }
            }
            if (next == UINT32_MAX) {
                // Check if closed loop
                if (ch.verts.size() >= 3) {
                    for (uint32_t w : adj[cur]) {
                        if (w == ch.verts.front()) { ch.closed = true; break; }
                    }
                }
                break;
            }
            prev = cur;
            cur = next;
        }
        if (ch.verts.size() >= 2) chains.push_back(std::move(ch));
    }

    if (chains.size() != 2) {
        return {false, 0, "Select 2 separate edges or matching edge loops"};
    }

    auto& c0 = chains[0];
    auto& c1 = chains[1];
    if (c0.verts.size() != c1.verts.size() || c0.closed != c1.closed) {
        return {false, 0, "Edge loops must have matching vertex counts"};
    }

    size_t n = c0.verts.size();
    if (n < 2) return {false, 0, "Need two boundary chains"};
    if (boundaryDirection(mesh, c0.verts[0], c0.verts[1]) == 1)
        std::reverse(c0.verts.begin(), c0.verts.end());
    // Minimize total squared bridge edge length across alignment shifts & reversal (avoids bowtie twist!)
    std::vector<uint32_t> bestC1 = c1.verts;
    float bestCost = std::numeric_limits<float>::max();

    auto testOrder = [&](const std::vector<uint32_t>& cand) {
        float cost = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            auto j = (i+1)%n;
            if ((c0.closed || j != 0) && (boundaryDirection(mesh, c0.verts[i], c0.verts[j]) != -1 ||
                                          boundaryDirection(mesh, cand[i], cand[j]) != 1)) return;
            cost += (mesh.vertices[c0.verts[i]].pos - mesh.vertices[cand[i]].pos).lengthSq();
        }
        if (cost < bestCost) { bestCost = cost; bestC1 = cand; }
    };

    if (c0.closed) {
        for (int rev = 0; rev < 2; ++rev) {
            std::vector<uint32_t> base = c1.verts;
            if (rev) std::reverse(base.begin(), base.end());
            for (size_t shift = 0; shift < n; ++shift) {
                std::vector<uint32_t> rot(n);
                for (size_t i = 0; i < n; ++i) rot[i] = base[(i + shift) % n];
                testOrder(rot);
            }
        }
    } else {
        testOrder(c1.verts);
        std::vector<uint32_t> rev = c1.verts;
        std::reverse(rev.begin(), rev.end());
        testOrder(rev);
    }

    if (bestCost == std::numeric_limits<float>::max()) return {false, 0, "Select aligned boundary chains"};
    // Build intermediate rings if segs > 1
    std::vector<std::vector<uint32_t>> rings(static_cast<size_t>(segs) + 1);
    rings[0] = c0.verts;
    rings[static_cast<size_t>(segs)] = bestC1;
    for (int s = 1; s < segs; ++s) {
        float t = static_cast<float>(s) / static_cast<float>(segs);
        rings[static_cast<size_t>(s)].resize(n);
        for (size_t i = 0; i < n; ++i) {
            Vec3 p = lerp(mesh.vertices[c0.verts[i]].pos, mesh.vertices[bestC1[i]].pos, t);
            Vec2 uv = lerp(mesh.vertices[c0.verts[i]].uv, mesh.vertices[bestC1[i]].uv, t);
            rings[static_cast<size_t>(s)][i] = mesh.addVertex(p, false, uv);
        }
    }

    uint32_t created = 0;
    size_t stepCount = c0.closed ? n : (n - 1);
    for (int s = 0; s < segs; ++s) {
        for (size_t i = 0; i < stepCount; ++i) {
            size_t ni = (i + 1) % n;
            mesh.addFace({rings[s][i], rings[s][ni], rings[s + 1][ni], rings[s + 1][i]}, 0, true);
            ++created;
        }
    }
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, created, "Bridged edge loops"};
}

OpResult fillSelection(Mesh& mesh, SelectMode mode) {
    std::vector<uint32_t> ordered;
    if (mode == SelectMode::Edge && !mesh.selectedEdges.empty()) {
        std::unordered_map<uint32_t, std::vector<uint32_t>> adj;
        for (const auto& ek : mesh.selectedEdges) {
            adj[ek.a].push_back(ek.b);
            adj[ek.b].push_back(ek.a);
        }
        uint32_t start = mesh.selectedEdges.begin()->a;
        for (const auto& [v, nbrs] : adj) {
            if (nbrs.size() == 1) { start = v; break; }
        }
        std::unordered_set<uint32_t> seen;
        uint32_t cur = start;
        while (true) {
            ordered.push_back(cur);
            seen.insert(cur);
            uint32_t next = UINT32_MAX;
            for (uint32_t w : adj[cur]) {
                if (!seen.count(w)) { next = w; break; }
            }
            if (next == UINT32_MAX) break;
            cur = next;
        }
        if (seen.size() != adj.size()) return {false, 0, "Select a single continuous boundary"};
    } else {
        std::vector<uint32_t> sel;
        for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
            if (mesh.vertices[i].selected) sel.push_back(i);
        }
        if (sel.size() < 3) return {false, 0, "Select 3+ vertices or an edge loop to fill"};
        // Sort selected vertices cyclically around their best-fit plane
        Vec3 center{};
        for (uint32_t vi : sel) center += mesh.vertices[vi].pos;
        center = center / static_cast<float>(sel.size());
        Vec3 n = (mesh.vertices[sel[1]].pos - mesh.vertices[sel[0]].pos)
                     .cross(mesh.vertices[sel[2]].pos - mesh.vertices[sel[0]].pos)
                     .normalized({0, 1, 0});
        Vec3 ref = (std::fabs(n.y) < 0.9f) ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        Vec3 bx = ref.cross(n).normalized();
        Vec3 by = n.cross(bx).normalized();
        std::sort(sel.begin(), sel.end(), [&](uint32_t a, uint32_t b) {
            Vec3 da = mesh.vertices[a].pos - center;
            Vec3 db = mesh.vertices[b].pos - center;
            return std::atan2(da.dot(by), da.dot(bx)) < std::atan2(db.dot(by), db.dot(bx));
        });
        ordered = std::move(sel);
    }

    if (ordered.size() < 3) return {false, 0, "Need at least 3 vertices to create a face"};
    int dir = 0;
    for (size_t i = 0; i < ordered.size(); ++i) {
        int d = boundaryDirection(mesh, ordered[i], ordered[(i+1)%ordered.size()]);
        if (d == 2 || (d && dir && d != dir)) return {false, 0, "Inconsistent boundary"};
        if (d) dir = d;
    }
    if (dir == 1) std::reverse(ordered.begin(), ordered.end());
    mesh.addFace(ordered, 0, true);
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, 1, "Filled face"};
}

OpResult pokeFaces(Mesh& mesh, float offset) {
    mesh.recomputeNormals();
    std::vector<uint32_t> sel;
    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.faces.size()); ++i) {
        if (mesh.faces[i].selected) sel.push_back(i);
    }
    if (sel.empty()) return {false, 0, "Select faces to poke"};

    uint32_t created = 0;
    for (uint32_t fi : sel) {
        Face f = mesh.faces[fi];
        size_t n = f.verts.size();
        if (n < 3) continue;
        Vec3 center = mesh.computeFaceCenter(fi) + f.normal * offset;
        Vec2 uv{};
        for (uint32_t vi : f.verts) uv += mesh.vertices[vi].uv;
        uv = uv * (1.0f / static_cast<float>(n));
        uint32_t cIdx = mesh.addVertex(center, true, uv);

        mesh.faces[fi].verts = {f.verts[0], f.verts[1], cIdx};
        mesh.faces[fi].selected = true;
        for (size_t i = 1; i < n; ++i) {
            uint32_t nfi = mesh.addFace({f.verts[i], f.verts[(i + 1) % n], cIdx}, f.materialIndex, true);
            mesh.faces[nfi].smooth = f.smooth;
            ++created;
        }
    }
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, created + static_cast<uint32_t>(sel.size()), "Poked faces"};
}

OpResult triangulateSelection(Mesh& mesh) {
    bool anySel = mesh.selectedFaceCount() > 0;
    auto allTris = mesh.triangulate();
    std::vector<Face> nextFaces;
    nextFaces.reserve(allTris.size());

    // Keep unselected faces intact if any face was selected
    std::unordered_set<uint32_t> triTargets;
    for (uint32_t fi = 0; fi < static_cast<uint32_t>(mesh.faces.size()); ++fi) {
        if (!anySel || mesh.faces[fi].selected) {
            if (mesh.faces[fi].verts.size() > 3) triTargets.insert(fi);
            else nextFaces.push_back(mesh.faces[fi]);
        } else {
            nextFaces.push_back(mesh.faces[fi]);
        }
    }
    if (triTargets.empty()) return {false, 0, "Already triangulated"};

    for (const auto& t : allTris) {
        if (!triTargets.count(t.faceIndex)) continue;
        Face nf;
        nf.verts = {t.v0, t.v1, t.v2};
        nf.materialIndex = mesh.faces[t.faceIndex].materialIndex;
        nf.smooth = mesh.faces[t.faceIndex].smooth;
        nf.selected = mesh.faces[t.faceIndex].selected;
        nf.sourceFaceId = mesh.faces[t.faceIndex].sourceFaceId;
        nextFaces.push_back(std::move(nf));
    }
    mesh.faces = std::move(nextFaces);
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(triTargets.size()), "Triangulated faces"};
}

OpResult quadrangulateSelection(Mesh& mesh, float maxAngleDeg) {
    mesh.recomputeNormals();
    mesh.ensureTopology();
    bool anySel = mesh.selectedFaceCount() > 0;
    float cosMax = std::cos(std::clamp(maxAngleDeg, 1.0f, 90.0f) * kDegToRad);

    struct PairCand {
        uint32_t f0, f1;
        uint32_t a, b; // shared edge
        float score;
    };
    std::vector<PairCand> cands;
    for (const auto& e : mesh.edges()) {
        if (e.faces.size() != 2) continue;
        uint32_t f0 = e.faces[0], f1 = e.faces[1];
        if (mesh.faces[f0].verts.size() != 3 || mesh.faces[f1].verts.size() != 3) continue;
        if (anySel && (!mesh.faces[f0].selected || !mesh.faces[f1].selected)) continue;
        if (mesh.faces[f0].materialIndex != mesh.faces[f1].materialIndex) continue;
        float dotN = mesh.faces[f0].normal.dot(mesh.faces[f1].normal);
        if (dotN < cosMax) continue;
        float edgeLen = (mesh.vertices[e.v0].pos - mesh.vertices[e.v1].pos).length();
        // Prefer coplanar pairs sharing the longest diagonal
        cands.push_back({f0, f1, e.v0, e.v1, dotN * 2.0f + edgeLen});
    }
    if (cands.empty()) return {false, 0, "No coplanar triangle pairs found"};

    std::sort(cands.begin(), cands.end(), [](const PairCand& x, const PairCand& y) { return x.score > y.score; });

    std::vector<bool> consumed(mesh.faces.size(), false);
    std::vector<Face> newQuads;
    uint32_t mergedPairs = 0;

    for (const auto& c : cands) {
        if (consumed[c.f0] || consumed[c.f1]) continue;
        const auto& v0 = mesh.faces[c.f0].verts;
        const auto& v1 = mesh.faces[c.f1].verts;

        // Find opposite vertex in f1 (the vertex not on shared edge)
        uint32_t opp1 = UINT32_MAX;
        for (uint32_t vi : v1) {
            if (vi != c.a && vi != c.b) { opp1 = vi; break; }
        }
        if (opp1 == UINT32_MAX) continue;

        // Insert opp1 into f0's CCW loop between the shared edge vertices
        std::vector<uint32_t> quad;
        quad.reserve(4);
        for (size_t i = 0; i < 3; ++i) {
            uint32_t u = v0[i];
            uint32_t w = v0[(i + 1) % 3];
            quad.push_back(u);
            if ((u == c.a && w == c.b) || (u == c.b && w == c.a)) {
                quad.push_back(opp1);
            }
        }
        if (quad.size() != 4) continue;

        // Reject degenerate/non-convex bowtie quads
        Vec3 n = mesh.faces[c.f0].normal;
        bool convex = true;
        for (int i = 0; i < 4; ++i) {
            Vec3 p0 = mesh.vertices[quad[i]].pos;
            Vec3 p1 = mesh.vertices[quad[(i + 1) % 4]].pos;
            Vec3 p2 = mesh.vertices[quad[(i + 2) % 4]].pos;
            if ((p1 - p0).cross(p2 - p1).dot(n) <= 1e-6f) { convex = false; break; }
        }
        if (!convex) continue;

        consumed[c.f0] = true;
        consumed[c.f1] = true;
        Face qf;
        qf.verts = std::move(quad);
        qf.materialIndex = mesh.faces[c.f0].materialIndex;
        qf.smooth = mesh.faces[c.f0].smooth;
        qf.selected = mesh.faces[c.f0].selected;
        newQuads.push_back(std::move(qf));
        ++mergedPairs;
    }

    if (mergedPairs == 0) return {false, 0, "No convex quads formed"};

    std::vector<Face> result;
    result.reserve(mesh.faces.size() - mergedPairs);
    for (size_t i = 0; i < mesh.faces.size(); ++i) {
        if (!consumed[i]) result.push_back(std::move(mesh.faces[i]));
    }
    for (auto& q : newQuads) result.push_back(std::move(q));
    mesh.faces = std::move(result);
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, mergedPairs, "Converted tris to quads"};
}

OpResult dissolveEdges(Mesh& mesh) {
    if (mesh.selectedEdges.empty()) return {false, 0, "Select interior edges to dissolve"};
    std::vector<EdgeKey> toDissolve(mesh.selectedEdges.begin(), mesh.selectedEdges.end());
    uint32_t dissolved = 0;

    for (const auto& ek : toDissolve) {
        mesh.ensureTopology();
        int ei = mesh.findEdgeIndex(ek.a, ek.b);
        if (ei < 0) continue;
        const auto& e = mesh.edges()[ei];
        if (e.faces.size() != 2) continue;

        uint32_t f0Idx = e.faces[0];
        uint32_t f1Idx = e.faces[1];
        if (f0Idx == f1Idx) continue;
        const auto& v0 = mesh.faces[f0Idx].verts;
        const auto& v1 = mesh.faces[f1Idx].verts;

        // Find position of shared edge in f0 (u -> w) and reverse (w -> u) in f1
        int pos0 = -1;
        uint32_t u = 0, w = 0;
        for (size_t i = 0; i < v0.size(); ++i) {
            uint32_t a = v0[i], b = v0[(i + 1) % v0.size()];
            if (EdgeKey(a, b) == ek) { pos0 = static_cast<int>(i); u = a; w = b; break; }
        }
        int pos1 = -1;
        for (size_t i = 0; i < v1.size(); ++i) {
            if (v1[i] == w && v1[(i + 1) % v1.size()] == u) { pos1 = static_cast<int>(i); break; }
        }
        if (pos0 < 0 || pos1 < 0) continue;

        // Splice f1's perimeter (skipping w -> u) into f0's perimeter between u and w
        std::vector<uint32_t> merged;
        merged.reserve(v0.size() + v1.size() - 2);
        // f0 from w (pos0+1) around to u (pos0)
        for (size_t k = 1; k <= v0.size(); ++k) {
            merged.push_back(v0[(pos0 + k) % v0.size()]);
        }
        // f1 from after u (pos1+2) around to before w (pos1-1)
        for (size_t k = 2; k < v1.size(); ++k) {
            merged.push_back(v1[(pos1 + k) % v1.size()]);
        }

        // Verify no duplicate vertices in merged polygon
        std::unordered_set<uint32_t> uniq(merged.begin(), merged.end());
        if (uniq.size() != merged.size() || merged.size() < 3) continue;

        mesh.faces[f0Idx].verts = std::move(merged);
        mesh.faces.erase(mesh.faces.begin() + static_cast<ptrdiff_t>(f1Idx));
        mesh.selectedEdges.erase(ek);
        mesh.markTopologyDirty();
        ++dissolved;
    }

    if (dissolved == 0) return {false, 0, "Selected edges cannot be dissolved"};
    mesh.compact();
    return {true, dissolved, "Dissolved edges"};
}

OpResult connectVertices(Mesh& mesh) {
    std::unordered_set<uint32_t> sel;
    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
        if (mesh.vertices[i].selected) sel.insert(i);
    }
    if (sel.size() < 2) return {false, 0, "Select 2+ vertices on a face to connect"};

    uint32_t splits = 0;
    size_t origCount = mesh.faces.size();
    mesh.selectedEdges.clear();

    for (size_t fi = 0; fi < origCount; ++fi) {
        const auto& fv = mesh.faces[fi].verts;
        if (fv.size() < 4) continue;
        std::vector<size_t> hitIdx;
        for (size_t i = 0; i < fv.size(); ++i) {
            if (sel.count(fv[i])) hitIdx.push_back(i);
        }
        if (hitIdx.size() != 2) continue;
        size_t i0 = hitIdx[0], i1 = hitIdx[1];
        size_t n = fv.size();
        // Must not already be adjacent
        if ((i0 + 1) % n == i1 || (i1 + 1) % n == i0) continue;

        std::vector<uint32_t> polyA, polyB;
        for (size_t k = i0; ; k = (k + 1) % n) {
            polyA.push_back(fv[k]);
            if (k == i1) break;
        }
        for (size_t k = i1; ; k = (k + 1) % n) {
            polyB.push_back(fv[k]);
            if (k == i0) break;
        }
        uint32_t mat = mesh.faces[fi].materialIndex;
        bool smooth = mesh.faces[fi].smooth;
        uint32_t va = fv[i0], vb = fv[i1];
        mesh.faces[fi].verts = std::move(polyA);
        uint32_t nfi = mesh.addFace(polyB, mat, false);
        mesh.faces[nfi].smooth = smooth;
        mesh.selectedEdges.insert(EdgeKey(va, vb));
        ++splits;
    }

    if (splits == 0) return {false, 0, "Select 2 non-adjacent vertices on a quad/n-gon"};
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, splits, "Connected vertices"};
}

OpResult bisectMesh(
    Mesh& mesh,
    const Vec3& planePoint,
    const Vec3& planeNormalIn,
    bool clearInner,
    bool clearOuter,
    bool fillCap
) {
    if (mesh.faces.empty()) return {false, 0, "Empty mesh"};
    Vec3 pn = planeNormalIn.normalized({0, 1, 0});
    float pw = pn.dot(planePoint);
    if (fillCap && clearInner != clearOuter && mesh.diagnose().watertight) {
        const float side = clearInner ? 1.f : -1.f;
        if (!trimClosedMesh(mesh, pn*side, pw*side)) return {false, 0, "Cannot cap this cut"};
        return {true, 1, "Bisected and capped mesh"};
    }
    constexpr float kPlaneEps = 1e-5f;

    std::vector<float> dists(mesh.vertices.size());
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        dists[i] = pn.dot(mesh.vertices[i].pos) - pw;
    }

    std::unordered_map<EdgeKey, uint32_t, EdgeKeyHash> cutEdgeVert;
    auto getCutVert = [&](uint32_t a, uint32_t b) -> uint32_t {
        EdgeKey ek(a, b);
        auto it = cutEdgeVert.find(ek);
        if (it != cutEdgeVert.end()) return it->second;
        float da = dists[a], db = dists[b];
        float denom = da - db;
        float t = (std::fabs(denom) > 1e-8f) ? std::clamp(da / denom, 0.0f, 1.0f) : 0.5f;
        Vec3 p = lerp(mesh.vertices[a].pos, mesh.vertices[b].pos, t);
        Vec2 uv = lerp(mesh.vertices[a].uv, mesh.vertices[b].uv, t);
        uint32_t nv = mesh.addVertex(p, false, uv);
        cutEdgeVert.emplace(ek, nv);
        return nv;
    };

    std::vector<Face> outFaces;
    outFaces.reserve(mesh.faces.size() * 2);
    mesh.selectedEdges.clear();
    std::vector<std::pair<uint32_t, uint32_t>> capEdges;
    uint32_t splitCount = 0;

    for (const auto& f : mesh.faces) {
        std::vector<uint32_t> posPoly, negPoly;
        size_t n = f.verts.size();
        bool hasPos = false, hasNeg = false;
        for (uint32_t vi : f.verts) {
            if (dists[vi] > kPlaneEps) hasPos = true;
            else if (dists[vi] < -kPlaneEps) hasNeg = true;
        }

        if (!hasPos && !hasNeg) {
            if (!clearOuter) outFaces.push_back(f);
            continue;
        }
        if (!hasNeg) {
            if (!clearOuter) outFaces.push_back(f);
            continue;
        }
        if (!hasPos) {
            if (!clearInner) outFaces.push_back(f);
            continue;
        }

        // Face spans plane: clip into posPoly and negPoly
        uint32_t cutA = UINT32_MAX, cutB = UINT32_MAX;
        for (size_t i = 0; i < n; ++i) {
            uint32_t u = f.verts[i];
            uint32_t v = f.verts[(i + 1) % n];
            float du = dists[u], dv = dists[v];
            if (du >= -kPlaneEps) posPoly.push_back(u);
            if (du <= kPlaneEps) negPoly.push_back(u);

            if ((du > kPlaneEps && dv < -kPlaneEps) || (du < -kPlaneEps && dv > kPlaneEps)) {
                uint32_t cv = getCutVert(u, v);
                posPoly.push_back(cv);
                negPoly.push_back(cv);
                if (du > 0.0f) cutA = cv; // crossing pos -> neg
                else cutB = cv;           // crossing neg -> pos
            }
        }

        auto dedup = [](std::vector<uint32_t>& poly) {
            std::vector<uint32_t> clean;
            for (uint32_t vi : poly) {
                if (clean.empty() || clean.back() != vi) clean.push_back(vi);
            }
            if (clean.size() >= 2 && clean.front() == clean.back()) clean.pop_back();
            poly = std::move(clean);
        };
        dedup(posPoly);
        dedup(negPoly);

        if (!clearOuter && posPoly.size() >= 3) {
            Face pf = f;
            pf.verts = std::move(posPoly);
            outFaces.push_back(std::move(pf));
        }
        if (!clearInner && negPoly.size() >= 3) {
            Face nf = f;
            nf.verts = std::move(negPoly);
            outFaces.push_back(std::move(nf));
        }
        if (cutA != UINT32_MAX && cutB != UINT32_MAX && cutA != cutB) {
            mesh.selectedEdges.insert(EdgeKey(cutA, cutB));
            capEdges.push_back({cutA, cutB});
            ++splitCount;
        }
    }

    mesh.faces = std::move(outFaces);

    // Optional cap fill when one side was cleared
    if (fillCap && (clearInner != clearOuter) && capEdges.size() >= 3) {
        std::unordered_map<uint32_t, std::vector<uint32_t>> adj;
        for (const auto& [a, b] : capEdges) {
            adj[a].push_back(b);
            adj[b].push_back(a);
        }
        std::unordered_set<uint32_t> visited;
        for (const auto& [startV, nbrs] : adj) {
            if (visited.count(startV)) continue;
            std::vector<uint32_t> loop;
            uint32_t cur = startV;
            while (!visited.count(cur)) {
                visited.insert(cur);
                loop.push_back(cur);
                uint32_t next = UINT32_MAX;
                for (uint32_t w : adj[cur]) {
                    if (!visited.count(w)) { next = w; break; }
                }
                if (next == UINT32_MAX) break;
                cur = next;
            }
            if (loop.size() >= 3) {
                uint32_t fi = mesh.addFace(loop, 0, true);
                Vec3 capN = mesh.computeFaceNormal(fi);
                Vec3 desiredN = clearOuter ? pn : -pn;
                if (capN.dot(desiredN) < 0.0f) {
                    mesh.faces[fi].reverseWinding();
                }
            }
        }
    }

    mesh.compact();
    return {splitCount > 0 || clearInner || clearOuter, splitCount, "Bisected mesh"};
}

OpResult smoothSelection(Mesh& mesh, SelectMode mode, int iterations, float lambda) {
    auto verts = collectSelectedVertices(mesh, mode);
    if (verts.empty()) return {false, 0, "Nothing selected to smooth"};
    mesh.ensureTopology();

    int iters = std::clamp(iterations, 1, 20);
    float lam = std::clamp(lambda, 0.05f, 0.85f);
    float mu = -lam * 1.04f; // Taubin volume-preserving inflation pass!

    auto stepPass = [&](float factor) {
        std::vector<Vec3> nextPos(mesh.vertices.size());
        for (size_t i = 0; i < mesh.vertices.size(); ++i) nextPos[i] = mesh.vertices[i].pos;

        for (uint32_t vi : verts) {
            const auto& ve = mesh.vertexEdges(vi);
            if (ve.empty()) continue;
            Vec3 avg{};
            for (uint32_t ei : ve) {
                const auto& e = mesh.edges()[ei];
                uint32_t other = (e.v0 == vi) ? e.v1 : e.v0;
                avg += mesh.vertices[other].pos;
            }
            avg = avg / static_cast<float>(ve.size());
            nextPos[vi] = mesh.vertices[vi].pos + (avg - mesh.vertices[vi].pos) * factor;
        }
        for (uint32_t vi : verts) mesh.vertices[vi].pos = nextPos[vi];
    };

    for (int it = 0; it < iters; ++it) {
        stepPass(lam);
        stepPass(mu);
    }

    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(verts.size()), "Smoothed selection"};
}

OpResult flattenSelection(Mesh& mesh, SelectMode mode, AxisLock axis) {
    auto verts = collectSelectedVertices(mesh, mode);
    if (verts.size() < 2) return {false, 0, "Select 2+ elements to flatten"};

    Vec3 center{};
    for (uint32_t vi : verts) center += mesh.vertices[vi].pos;
    center = center / static_cast<float>(verts.size());

    if (axis == AxisLock::X) {
        for (uint32_t vi : verts) mesh.vertices[vi].pos.x = center.x;
    } else if (axis == AxisLock::Y) {
        for (uint32_t vi : verts) mesh.vertices[vi].pos.y = center.y;
    } else if (axis == AxisLock::Z) {
        for (uint32_t vi : verts) mesh.vertices[vi].pos.z = center.z;
    } else {
        // Project onto average normal plane of selected vertices
        mesh.recomputeNormals();
        Vec3 avgN{};
        for (uint32_t vi : verts) avgN += mesh.vertices[vi].normal;
        avgN = avgN.normalized({0, 1, 0});
        for (uint32_t vi : verts) {
            float d = (mesh.vertices[vi].pos - center).dot(avgN);
            mesh.vertices[vi].pos -= avgN * d;
        }
    }
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(verts.size()), "Flattened selection"};
}

OpResult weldAllByDistance(Mesh& mesh, float weldDistance) {
    if (mesh.vertices.size() < 2) return {false, 0, "Not enough vertices"};
    float dist = std::max(weldDistance, 1e-6f);
    float invCell = 1.0f / dist;
    float distSq = dist * dist;

    struct CellKey {
        int64_t x, y, z;
        bool operator==(const CellKey& o) const { return x == o.x && y == o.y && z == o.z; }
    };
    struct CellHash {
        size_t operator()(const CellKey& k) const {
            return (static_cast<size_t>(k.x) * 73856093u) ^
                   (static_cast<size_t>(k.y) * 19349663u) ^
                   (static_cast<size_t>(k.z) * 83492791u);
        }
    };

    std::unordered_map<CellKey, std::vector<uint32_t>, CellHash> grid;
    grid.reserve(mesh.vertices.size());
    std::vector<uint32_t> remap(mesh.vertices.size());
    uint32_t merged = 0;

    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
        const Vec3& p = mesh.vertices[i].pos;
        int64_t cx = static_cast<int64_t>(std::floor(p.x * invCell));
        int64_t cy = static_cast<int64_t>(std::floor(p.y * invCell));
        int64_t cz = static_cast<int64_t>(std::floor(p.z * invCell));

        uint32_t found = i;
        for (int64_t dx = -1; dx <= 1 && found == i; ++dx) {
            for (int64_t dy = -1; dy <= 1 && found == i; ++dy) {
                for (int64_t dz = -1; dz <= 1 && found == i; ++dz) {
                    auto it = grid.find({cx + dx, cy + dy, cz + dz});
                    if (it == grid.end()) continue;
                    for (uint32_t cand : it->second) {
                        if ((mesh.vertices[cand].pos - p).lengthSq() <= distSq) {
                            found = cand;
                            break;
                        }
                    }
                }
            }
        }
        remap[i] = found;
        if (found == i) {
            grid[{cx, cy, cz}].push_back(i);
        } else {
            ++merged;
        }
    }

    if (merged == 0) return {false, 0, "No vertices within weld distance"};

    for (auto& f : mesh.faces) {
        for (uint32_t& vi : f.verts) vi = remap[vi];
    }
    mesh.compact();
    return {true, merged, "Welded vertices"};
}

OpResult mergeSelectedVertices(Mesh& original, float weldDistance) {
    Mesh mesh = original;
    std::vector<uint32_t> sel;
    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
        if (mesh.vertices[i].selected) sel.push_back(i);
    }
    if (sel.size() < 2) return {false, 0, "Select 2+ vertices to merge"};

    std::unordered_map<uint32_t, uint32_t> remap;
    uint32_t mergedCount = 0;

    if (weldDistance < 0.0f) {
        Vec3 center{};
        Vec2 uvCenter{};
        for (uint32_t vi : sel) {
            center += mesh.vertices[vi].pos;
            uvCenter += mesh.vertices[vi].uv;
        }
        float inv = 1.0f / static_cast<float>(sel.size());
        uint32_t target = sel[0];
        mesh.vertices[target].pos = center * inv;
        mesh.vertices[target].uv = uvCenter * inv;
        for (size_t i = 1; i < sel.size(); ++i) {
            remap[sel[i]] = target;
            ++mergedCount;
        }
    } else {
        float distSq = weldDistance * weldDistance;
        for (size_t i = 0; i < sel.size(); ++i) {
            if (remap.count(sel[i])) continue;
            for (size_t j = i + 1; j < sel.size(); ++j) {
                if (remap.count(sel[j])) continue;
                if ((mesh.vertices[sel[i]].pos - mesh.vertices[sel[j]].pos).lengthSq() <= distSq) {
                    remap[sel[j]] = sel[i];
                    ++mergedCount;
                }
            }
        }
    }

    if (mergedCount == 0) return {false, 0, "No vertices within weld distance"};

    for (auto& f : mesh.faces) {
        for (uint32_t& vi : f.verts) {
            if (auto it = remap.find(vi); it != remap.end()) vi = it->second;
        }
    }

    mesh.compact();
    if (mesh.faces.empty()) return {false, 0, "Merge would remove the whole mesh"};
    original = std::move(mesh);
    return {true, mergedCount, "Merged vertices"};
}

OpResult symmetrizeMesh(Mesh& mesh, int axis, bool positiveToNegative, float mergeThreshold) {
    int ax = std::clamp(axis, 0, 2);
    Vec3 planeN{};
    planeN[ax] = positiveToNegative ? 1.0f : -1.0f;

    // Bisect along symmetry plane clearing the target half (no cap so we can mirror-weld seamlessly)
    bisectMesh(mesh, {0, 0, 0}, planeN, true, false, false);

    uint32_t baseV = static_cast<uint32_t>(mesh.vertices.size());
    std::vector<uint32_t> remap(baseV);
    for (uint32_t i = 0; i < baseV; ++i) {
        Vec3 p = mesh.vertices[i].pos;
        if (std::fabs(p[ax]) <= mergeThreshold) {
            mesh.vertices[i].pos[ax] = 0.0f;
            remap[i] = i;
        } else {
            p[ax] = -p[ax];
            remap[i] = mesh.addVertex(p, false, mesh.vertices[i].uv);
        }
    }
    size_t origFaces = mesh.faces.size();
    for (size_t fi = 0; fi < origFaces; ++fi) {
        const auto& f = mesh.faces[fi];
        std::vector<uint32_t> mv;
        mv.reserve(f.verts.size());
        for (auto it = f.verts.rbegin(); it != f.verts.rend(); ++it) mv.push_back(remap[*it]);
        uint32_t nfi = mesh.addFace(mv, f.materialIndex, false);
        mesh.faces[nfi].smooth = f.smooth;
    }
    mesh.compact();
    return {true, static_cast<uint32_t>(mesh.faces.size()), "Symmetrized mesh"};
}

OpResult deleteSelection(Mesh& mesh, SelectMode mode) {
    uint32_t removed = 0;
    if (mode == SelectMode::Face) {
        auto old = mesh.faces.size();
        mesh.faces.erase(
            std::remove_if(mesh.faces.begin(), mesh.faces.end(), [](const Face& f) { return f.selected; }),
            mesh.faces.end()
        );
        removed = static_cast<uint32_t>(old - mesh.faces.size());
    } else if (mode == SelectMode::Vertex) {
        auto old = mesh.faces.size();
        mesh.faces.erase(
            std::remove_if(mesh.faces.begin(), mesh.faces.end(), [&](const Face& f) {
                for (uint32_t vi : f.verts) if (mesh.vertices[vi].selected) return true;
                return false;
            }),
            mesh.faces.end()
        );
        removed = static_cast<uint32_t>(old - mesh.faces.size());
    } else if (mode == SelectMode::Edge) {
        auto old = mesh.faces.size();
        mesh.faces.erase(
            std::remove_if(mesh.faces.begin(), mesh.faces.end(), [&](const Face& f) {
                for (size_t i = 0; i < f.verts.size(); ++i) {
                    if (mesh.selectedEdges.count(EdgeKey(f.verts[i], f.verts[(i + 1) % f.verts.size()]))) return true;
                }
                return false;
            }),
            mesh.faces.end()
        );
        removed = static_cast<uint32_t>(old - mesh.faces.size());
        mesh.selectedEdges.clear();
    }
    if (removed == 0) return {false, 0, "Nothing deleted"};
    mesh.compact();
    return {true, removed, "Deleted selection"};
}

OpResult duplicateSelectedFaces(Mesh& mesh, const Vec3& offset) {
    std::vector<Face> toDup;
    for (auto& f : mesh.faces) {
        if (f.selected) {
            toDup.push_back(f);
            f.selected = false;
        }
    }
    if (toDup.empty()) return {false, 0, "Select faces first"};

    std::unordered_map<uint32_t, uint32_t> dupMap;
    for (const auto& f : toDup) {
        std::vector<uint32_t> nv;
        nv.reserve(f.verts.size());
        for (uint32_t vi : f.verts) {
            if (!dupMap.count(vi)) {
                dupMap[vi] = mesh.addVertex(mesh.vertices[vi].pos + offset, false, mesh.vertices[vi].uv);
            }
            nv.push_back(dupMap[vi]);
        }
        uint32_t nfi = mesh.addFace(nv, f.materialIndex, true);
        mesh.faces[nfi].smooth = f.smooth;
    }
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(toDup.size()), "Duplicated faces"};
}

OpResult flipNormals(Mesh& mesh) {
    uint32_t count = 0;
    bool anySel = mesh.selectedFaceCount() > 0;
    for (auto& f : mesh.faces) {
        if (!anySel || f.selected) {
            f.reverseWinding();
            ++count;
        }
    }
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {count > 0, count, "Flipped normals"};
}

OpResult recalculateNormalsOutside(Mesh& mesh) {
    if (mesh.faces.empty()) return {false, 0, "Empty mesh"};
    mesh.ensureTopology();

    size_t nF = mesh.faces.size();
    std::vector<bool> visited(nF, false);
    uint32_t flippedCount = 0;

    // Helper: check if face fi traverses edge (a->b) in same direction as (u->v)
    auto edgeDirInFace = [&](uint32_t fi, uint32_t u, uint32_t v) -> int {
        const auto& fv = mesh.faces[fi].verts;
        for (size_t i = 0; i < fv.size(); ++i) {
            uint32_t a = fv[i], b = fv[(i + 1) % fv.size()];
            if (a == u && b == v) return +1;
            if (a == v && b == u) return -1;
        }
        return 0;
    };

    for (uint32_t seed = 0; seed < static_cast<uint32_t>(nF); ++seed) {
        if (visited[seed]) continue;
        std::vector<uint32_t> component;
        std::queue<uint32_t> q;
        visited[seed] = true;
        q.push(seed);

        while (!q.empty()) {
            uint32_t fi = q.front();
            q.pop();
            component.push_back(fi);
            const auto& fv = mesh.faces[fi].verts;
            for (size_t i = 0; i < fv.size(); ++i) {
                uint32_t u = fv[i], v = fv[(i + 1) % fv.size()];
                int ei = mesh.findEdgeIndex(u, v);
                if (ei < 0) continue;
                const auto& e = mesh.edges()[ei];
                if (e.faces.size() != 2) continue;
                uint32_t nfi = (e.faces[0] == fi) ? e.faces[1] : e.faces[0];
                if (visited[nfi]) continue;
                // Adjacent consistent faces MUST traverse shared edge in OPPOSITE directions!
                if (edgeDirInFace(nfi, u, v) == +1) {
                    mesh.faces[nfi].reverseWinding();
                    ++flippedCount;
                }
                visited[nfi] = true;
                q.push(nfi);
            }
        }

        // Compute component signed volume; if negative, invert entire component so normals point outward!
        double compVol = 0.0;
        Vec3 compCenter{};
        size_t vCnt = 0;
        for (uint32_t fi : component) {
            const auto& fv = mesh.faces[fi].verts;
            for (uint32_t vi : fv) { compCenter += mesh.vertices[vi].pos; ++vCnt; }
        }
        if (vCnt > 0) compCenter = compCenter / static_cast<float>(vCnt);

        for (uint32_t fi : component) {
            const auto& fv = mesh.faces[fi].verts;
            for (size_t i = 1; i + 1 < fv.size(); ++i) {
                Vec3 a = mesh.vertices[fv[0]].pos - compCenter;
                Vec3 b = mesh.vertices[fv[i]].pos - compCenter;
                Vec3 c = mesh.vertices[fv[i + 1]].pos - compCenter;
                compVol += static_cast<double>(a.dot(b.cross(c))) / 6.0;
            }
        }
        // A point on this shell is inside an odd number of other shells
        // exactly when the shell bounds a cavity.
        bool cavity = false;
        if (component.size() < mesh.faces.size()) {
            std::unordered_set<uint32_t> own(component.begin(), component.end());
            Ray ray{mesh.vertices[mesh.faces[component.front()].verts.front()].pos,
                    Vec3{1.f, 0.347983f, 0.736531f}.normalized()};
            for (const auto& t : mesh.triangulate()) {
                if (own.count(t.faceIndex)) continue;
                float distance;
                Vec3 hit;
                if (rayTriangleIntersect(ray, mesh.vertices[t.v0].pos, mesh.vertices[t.v1].pos,
                                         mesh.vertices[t.v2].pos, distance, hit)) cavity = !cavity;
            }
        }
        if (cavity ? compVol > 0 : compVol < 0) {
            for (uint32_t fi : component) {
                mesh.faces[fi].reverseWinding();
            }
            flippedCount += static_cast<uint32_t>(component.size());
        }
    }

    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, flippedCount, "Recalculated normals outside"};
}

OpResult assignMaterialToSelectedFaces(Mesh& mesh, uint32_t materialIndex) {
    uint32_t count = 0;
    bool anySel = mesh.selectedFaceCount() > 0;
    for (auto& f : mesh.faces) {
        if (!anySel || f.selected) {
            f.materialIndex = materialIndex;
            ++count;
        }
    }
    if (count > 0) mesh.markGeometryDirty();
    return {count > 0, count, "Assigned material"};
}

OpResult setEdgeCreaseOnSelection(Mesh& mesh, float crease) {
    if (mesh.selectedEdges.empty()) return {false, 0, "Select edges first"};
    uint32_t cnt = 0;
    for (const auto& ek : mesh.selectedEdges) {
        mesh.setEdgeCrease(ek.a, ek.b, crease);
        ++cnt;
    }
    return {cnt > 0, cnt, "Updated edge crease"};
}

OpResult setEdgeSharpOnSelection(Mesh& mesh, bool sharp) {
    if (mesh.selectedEdges.empty()) return {false, 0, "Select edges first"};
    uint32_t cnt = 0;
    for (const auto& ek : mesh.selectedEdges) {
        mesh.setEdgeSharp(ek.a, ek.b, sharp);
        ++cnt;
    }
    return {cnt > 0, cnt, sharp ? "Marked sharp edges" : "Cleared sharp edges"};
}

OpResult setSmoothShading(Mesh& mesh, bool smooth) {
    bool anySel = mesh.selectedFaceCount() > 0;
    if (!anySel) {
        mesh.smoothShading = smooth;
        for (auto& f : mesh.faces) f.smooth = smooth;
    } else {
        for (auto& f : mesh.faces) {
            if (f.selected) f.smooth = smooth;
        }
        if (smooth) mesh.smoothShading = true;
    }
    mesh.markGeometryDirty();
    return {true, static_cast<uint32_t>(mesh.faces.size()), smooth ? "Smooth shading enabled" : "Flat shading enabled"};
}

OpResult selectEdgeLoop(Mesh& mesh, uint32_t startEdgeIndex, bool additive) {
    mesh.ensureTopology();
    const auto& edges = mesh.edges();
    if (startEdgeIndex >= edges.size()) return {false, 0, "Invalid edge"};

    if (!additive) mesh.selectedEdges.clear();

    std::unordered_set<uint32_t> visited;
    auto walk = [&](uint32_t startEdge, uint32_t firstVert) {
        uint32_t curEdge = startEdge;
        uint32_t curVert = firstVert;
        while (!visited.count(curEdge)) {
            visited.insert(curEdge);
            int nextE = nextLoopEdge(mesh, curEdge, curVert);
            if (nextE < 0) break;
            curEdge = static_cast<uint32_t>(nextE);
            curVert = (edges[curEdge].v0 == curVert) ? edges[curEdge].v1 : edges[curEdge].v0;
        }
    };

    visited.insert(startEdgeIndex);
    int eA = nextLoopEdge(mesh, startEdgeIndex, edges[startEdgeIndex].v0);
    if (eA >= 0) {
        uint32_t v = (edges[eA].v0 == edges[startEdgeIndex].v0) ? edges[eA].v1 : edges[eA].v0;
        walk(static_cast<uint32_t>(eA), v);
    }
    int eB = nextLoopEdge(mesh, startEdgeIndex, edges[startEdgeIndex].v1);
    if (eB >= 0) {
        uint32_t v = (edges[eB].v0 == edges[startEdgeIndex].v1) ? edges[eB].v1 : edges[eB].v0;
        walk(static_cast<uint32_t>(eB), v);
    }

    for (uint32_t ei : visited) {
        mesh.selectedEdges.insert(EdgeKey(edges[ei].v0, edges[ei].v1));
    }
    mesh.markTopologyDirty();
    return {true, static_cast<uint32_t>(visited.size()), "Selected edge loop"};
}

OpResult selectEdgeRing(Mesh& mesh, uint32_t startEdgeIndex, bool additive) {
    mesh.ensureTopology();
    const auto& edges = mesh.edges();
    if (startEdgeIndex >= edges.size()) return {false, 0, "Invalid edge"};

    if (!additive) mesh.selectedEdges.clear();
    std::unordered_set<EdgeKey, EdgeKeyHash> visited;
    std::queue<uint32_t> q;
    visited.insert(EdgeKey(edges[startEdgeIndex].v0, edges[startEdgeIndex].v1));
    q.push(startEdgeIndex);

    while (!q.empty()) {
        uint32_t ei = q.front(); q.pop();
        const auto& e = edges[ei];
        for (uint32_t fi : e.faces) {
            uint32_t c = 0, d = 0;
            if (!findOppositeQuadEdgeDirected(mesh.faces[fi], e.v0, e.v1, c, d)) continue;
            EdgeKey ek(c, d);
            if (!visited.count(ek)) {
                visited.insert(ek);
                int ni = mesh.findEdgeIndex(c, d);
                if (ni >= 0) q.push(static_cast<uint32_t>(ni));
            }
        }
    }
    for (const auto& ek : visited) mesh.selectedEdges.insert(ek);
    mesh.markTopologyDirty();
    return {true, static_cast<uint32_t>(visited.size()), "Selected edge ring"};
}

OpResult selectLinkedFaces(Mesh& mesh, uint32_t startFaceIndex, bool additive) {
    if (startFaceIndex >= mesh.faces.size()) return {false, 0, "Invalid face"};
    mesh.ensureTopology();
    if (!additive) {
        for (auto& f : mesh.faces) f.selected = false;
    }

    std::queue<uint32_t> q;
    std::unordered_set<uint32_t> visited;
    q.push(startFaceIndex);
    visited.insert(startFaceIndex);

    while (!q.empty()) {
        uint32_t fi = q.front(); q.pop();
        mesh.faces[fi].selected = true;
        const auto& fv = mesh.faces[fi].verts;
        for (size_t i = 0; i < fv.size(); ++i) {
            int ei = mesh.findEdgeIndex(fv[i], fv[(i + 1) % fv.size()]);
            if (ei < 0) continue;
            for (uint32_t nfi : mesh.edges()[ei].faces) {
                if (!visited.count(nfi)) {
                    visited.insert(nfi);
                    q.push(nfi);
                }
            }
        }
    }
    mesh.markGeometryDirty();
    return {true, static_cast<uint32_t>(visited.size()), "Selected linked faces"};
}

OpResult growSelection(Mesh& mesh, SelectMode mode) {
    mesh.ensureTopology();
    uint32_t added = 0;
    if (mode == SelectMode::Vertex) {
        std::vector<uint32_t> toAdd;
        for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
            if (!mesh.vertices[i].selected) continue;
            for (uint32_t ei : mesh.vertexEdges(i)) {
                const auto& e = mesh.edges()[ei];
                uint32_t o = (e.v0 == i) ? e.v1 : e.v0;
                if (!mesh.vertices[o].selected) toAdd.push_back(o);
            }
        }
        for (uint32_t vi : toAdd) {
            if (!mesh.vertices[vi].selected) { mesh.vertices[vi].selected = true; ++added; }
        }
    } else if (mode == SelectMode::Edge) {
        std::unordered_set<uint32_t> verts;
        for (const auto& ek : mesh.selectedEdges) { verts.insert(ek.a); verts.insert(ek.b); }
        for (uint32_t vi : verts) {
            for (uint32_t ei : mesh.vertexEdges(vi)) {
                EdgeKey ek(mesh.edges()[ei].v0, mesh.edges()[ei].v1);
                if (!mesh.selectedEdges.count(ek)) { mesh.selectedEdges.insert(ek); ++added; }
            }
        }
        if (added > 0) mesh.markTopologyDirty();
    } else if (mode == SelectMode::Face) {
        std::unordered_set<uint32_t> verts;
        for (const auto& f : mesh.faces) {
            if (!f.selected) continue;
            for (uint32_t vi : f.verts) verts.insert(vi);
        }
        for (uint32_t vi : verts) {
            for (uint32_t fi : mesh.vertexFaces(vi)) {
                if (!mesh.faces[fi].selected) { mesh.faces[fi].selected = true; ++added; }
            }
        }
    }
    if (added > 0) mesh.markGeometryDirty();
    return {added > 0, added, "Grew selection"};
}

OpResult shrinkSelection(Mesh& mesh, SelectMode mode) {
    mesh.ensureTopology();
    uint32_t removed = 0;
    if (mode == SelectMode::Vertex) {
        std::vector<uint32_t> toClear;
        for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
            if (!mesh.vertices[i].selected) continue;
            for (uint32_t ei : mesh.vertexEdges(i)) {
                const auto& e = mesh.edges()[ei];
                uint32_t o = (e.v0 == i) ? e.v1 : e.v0;
                if (!mesh.vertices[o].selected) { toClear.push_back(i); break; }
            }
        }
        for (uint32_t vi : toClear) { mesh.vertices[vi].selected = false; ++removed; }
    } else if (mode == SelectMode::Edge) {
        std::vector<EdgeKey> toClear;
        for (const auto& ek : mesh.selectedEdges) {
            bool onBoundary = false;
            for (uint32_t vi : {ek.a, ek.b}) {
                for (uint32_t ei : mesh.vertexEdges(vi)) {
                    EdgeKey nek(mesh.edges()[ei].v0, mesh.edges()[ei].v1);
                    if (!mesh.selectedEdges.count(nek)) { onBoundary = true; break; }
                }
                if (onBoundary) break;
            }
            if (onBoundary) toClear.push_back(ek);
        }
        for (const auto& ek : toClear) { mesh.selectedEdges.erase(ek); ++removed; }
        if (removed > 0) mesh.markTopologyDirty();
    } else if (mode == SelectMode::Face) {
        std::vector<uint32_t> toClear;
        for (uint32_t fi = 0; fi < static_cast<uint32_t>(mesh.faces.size()); ++fi) {
            if (!mesh.faces[fi].selected) continue;
            bool touchesUnsel = false;
            for (uint32_t vi : mesh.faces[fi].verts) {
                for (uint32_t nfi : mesh.vertexFaces(vi)) {
                    if (!mesh.faces[nfi].selected) { touchesUnsel = true; break; }
                }
                if (touchesUnsel) break;
            }
            if (touchesUnsel) toClear.push_back(fi);
        }
        for (uint32_t fi : toClear) { mesh.faces[fi].selected = false; ++removed; }
    }
    if (removed > 0) mesh.markGeometryDirty();
    return {removed > 0, removed, "Shrank selection"};
}

OpResult selectCoplanarFaces(Mesh& mesh, float angleTolDeg) {
    mesh.recomputeNormals();
    mesh.ensureTopology();
    float cosTol = std::cos(std::clamp(angleTolDeg, 0.5f, 89.0f) * kDegToRad);
    std::queue<uint32_t> q;
    std::unordered_set<uint32_t> visited;
    for (uint32_t fi = 0; fi < static_cast<uint32_t>(mesh.faces.size()); ++fi) {
        if (mesh.faces[fi].selected) { q.push(fi); visited.insert(fi); }
    }
    if (q.empty()) return {false, 0, "Select a seed face first"};

    while (!q.empty()) {
        uint32_t fi = q.front(); q.pop();
        Vec3 fn = mesh.faces[fi].normal;
        const auto& fv = mesh.faces[fi].verts;
        for (size_t i = 0; i < fv.size(); ++i) {
            int ei = mesh.findEdgeIndex(fv[i], fv[(i + 1) % fv.size()]);
            if (ei < 0) continue;
            for (uint32_t nfi : mesh.edges()[ei].faces) {
                if (visited.count(nfi)) continue;
                if (fn.dot(mesh.faces[nfi].normal) >= cosTol) {
                    visited.insert(nfi);
                    mesh.faces[nfi].selected = true;
                    q.push(nfi);
                }
            }
        }
    }
    mesh.markGeometryDirty();
    return {true, static_cast<uint32_t>(visited.size()), "Selected coplanar faces"};
}

OpResult selectBoundaryEdges(Mesh& mesh) {
    mesh.ensureTopology();
    mesh.selectedEdges.clear();
    uint32_t count = 0;
    for (const auto& e : mesh.edges()) {
        if (e.faces.size() == 1) {
            mesh.selectedEdges.insert(EdgeKey(e.v0, e.v1));
            ++count;
        }
    }
    mesh.markTopologyDirty();
    return {count > 0, count, "Selected boundary edges"};
}

OpResult selectSharpEdges(Mesh& mesh, float angleDeg) {
    mesh.recomputeNormals();
    mesh.ensureTopology();
    float cosThresh = std::cos(std::clamp(angleDeg, 1.0f, 179.0f) * kDegToRad);
    mesh.selectedEdges.clear();
    uint32_t count = 0;
    for (const auto& e : mesh.edges()) {
        if (e.faces.size() == 2) {
            float d = mesh.faces[e.faces[0]].normal.dot(mesh.faces[e.faces[1]].normal);
            if (d < cosThresh) {
                mesh.selectedEdges.insert(EdgeKey(e.v0, e.v1));
                ++count;
            }
        }
    }
    mesh.markTopologyDirty();
    return {count > 0, count, "Selected sharp edges"};
}

OpResult selectNonManifold(Mesh& mesh) {
    mesh.ensureTopology();
    mesh.selectedEdges.clear();
    uint32_t count = 0;
    for (const auto& e : mesh.edges()) {
        if (e.faces.size() != 2) {
            mesh.selectedEdges.insert(EdgeKey(e.v0, e.v1));
            ++count;
        }
    }
    mesh.markTopologyDirty();
    return {count > 0, count, "Selected non-manifold edges"};
}

OpResult convertSelection(Mesh& mesh, SelectMode fromMode, SelectMode toMode) {
    if (fromMode == toMode) return {true, 0, "Same selection mode"};
    mesh.ensureTopology();
    auto verts = collectSelectedVertices(mesh, fromMode);
    if (verts.empty()) return {false, 0, "Nothing selected"};

    uint32_t count = 0;
    if (toMode == SelectMode::Vertex) {
        for (auto& v : mesh.vertices) v.selected = false;
        for (uint32_t vi : verts) { mesh.vertices[vi].selected = true; ++count; }
    } else if (toMode == SelectMode::Edge) {
        mesh.selectedEdges.clear();
        for (const auto& e : mesh.edges()) {
            if (verts.count(e.v0) && verts.count(e.v1)) {
                mesh.selectedEdges.insert(EdgeKey(e.v0, e.v1));
                ++count;
            }
        }
        mesh.markTopologyDirty();
    } else if (toMode == SelectMode::Face) {
        for (auto& f : mesh.faces) {
            bool allIn = !f.verts.empty();
            for (uint32_t vi : f.verts) if (!verts.count(vi)) { allIn = false; break; }
            f.selected = allIn;
            if (allIn) ++count;
        }
    }
    mesh.markGeometryDirty();
    return {count > 0, count, "Converted selection"};
}

} // namespace tmesh::ops
