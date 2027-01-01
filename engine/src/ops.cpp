#include "thumbmesh/ops.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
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
            for (uint32_t vi : f.verts) out.insert(vi);
        }
    }
    return out;
}

// Given a quad face and one of its directed edges (a->b), return the opposite edge (c->d) or false.
bool findOppositeQuadEdge(const Face& f, uint32_t a, uint32_t b, uint32_t& outC, uint32_t& outD) {
    if (f.verts.size() != 4) return false;
    for (int i = 0; i < 4; ++i) {
        uint32_t u = f.verts[i];
        uint32_t v = f.verts[(i + 1) % 4];
        if ((u == a && v == b) || (u == b && v == a)) {
            outC = f.verts[(i + 2) % 4];
            outD = f.verts[(i + 3) % 4];
            return true;
        }
    }
    return false;
}

// For edge loop traversal across a vertex v coming from u: pick outgoing edge of degree-4 quad pole.
int nextLoopEdge(const Mesh& mesh, uint32_t currentEdgeIdx, uint32_t pivotVert) {
    const auto& edges = mesh.edges();
    std::vector<int> incident;
    for (size_t i = 0; i < edges.size(); ++i) {
        if (edges[i].v0 == pivotVert || edges[i].v1 == pivotVert) {
            incident.push_back(static_cast<int>(i));
        }
    }
    if (incident.size() != 4) return -1;

    // Exclude edges sharing a face with currentEdgeIdx.
    std::unordered_set<uint32_t> curFaces(edges[currentEdgeIdx].faces.begin(), edges[currentEdgeIdx].faces.end());
    for (int ei : incident) {
        if (ei == static_cast<int>(currentEdgeIdx)) continue;
        bool shares = false;
        for (uint32_t fi : edges[ei].faces) {
            if (curFaces.count(fi) > 0) { shares = true; break; }
        }
        if (!shares) return ei;
    }
    return -1;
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
    for (uint32_t vi : verts) {
        Vec3 rel = mesh.vertices[vi].pos - pivot;
        mesh.vertices[vi].pos = pivot + rel * sf;
    }
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(verts.size()), "Scaled selection"};
}

OpResult extrudeFaces(Mesh& mesh, float distance, AxisLock axis) {
    std::vector<uint32_t> selFaces;
    std::unordered_set<uint32_t> selSet;
    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.faces.size()); ++i) {
        if (mesh.faces[i].selected) {
            selFaces.push_back(i);
            selSet.insert(i);
        }
    }
    if (selFaces.empty()) return {false, 0, "Select one or more faces first"};

    mesh.recomputeNormals();
    Vec3 avgNormal{};
    for (uint32_t fi : selFaces) avgNormal += mesh.faces[fi].normal;
    avgNormal = avgNormal.normalized({0.0f, 1.0f, 0.0f});

    Vec3 moveDir = avgNormal;
    if (axis == AxisLock::X) moveDir = {1.0f, 0.0f, 0.0f};
    else if (axis == AxisLock::Y) moveDir = {0.0f, 1.0f, 0.0f};
    else if (axis == AxisLock::Z) moveDir = {0.0f, 0.0f, 1.0f};
    Vec3 delta = moveDir * distance;

    // Directed boundary half-edges belonging to selected faces whose opposite edge is NOT inside selSet.
    struct DirEdge { uint32_t u, v; uint32_t mat; };
    std::unordered_map<EdgeKey, int, EdgeKeyHash> selEdgeCount;
    for (uint32_t fi : selFaces) {
        const auto& fv = mesh.faces[fi].verts;
        for (size_t i = 0; i < fv.size(); ++i) {
            selEdgeCount[EdgeKey(fv[i], fv[(i + 1) % fv.size()])]++;
        }
    }

    std::vector<DirEdge> boundary;
    std::unordered_set<uint32_t> oldVerts;
    for (uint32_t fi : selFaces) {
        const auto& f = mesh.faces[fi];
        for (size_t i = 0; i < f.verts.size(); ++i) {
            uint32_t u = f.verts[i];
            uint32_t v = f.verts[(i + 1) % f.verts.size()];
            oldVerts.insert(u);
            if (selEdgeCount[EdgeKey(u, v)] == 1) {
                boundary.push_back({u, v, f.materialIndex});
            }
        }
    }

    // Duplicate vertices used by selected faces.
    std::unordered_map<uint32_t, uint32_t> dupMap;
    for (uint32_t vi : oldVerts) {
        uint32_t nv = mesh.addVertex(mesh.vertices[vi].pos + delta, false);
        dupMap[vi] = nv;
    }

    // Move selected face indices to duplicated vertices.
    for (uint32_t fi : selFaces) {
        for (uint32_t& vi : mesh.faces[fi].verts) {
            vi = dupMap[vi];
        }
    }

    // Build side wall quads along the boundary loop (CCW outward).
    for (const auto& be : boundary) {
        uint32_t nu = dupMap[be.u];
        uint32_t nv = dupMap[be.v];
        mesh.addFace({be.u, be.v, nv, nu}, be.mat, false);
    }

    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(selFaces.size()), "Extruded faces"};
}

OpResult extrudeEdges(Mesh& mesh, const Vec3& delta) {
    if (mesh.selectedEdges.empty()) return {false, 0, "Select edges first"};

    std::vector<EdgeKey> edges(mesh.selectedEdges.begin(), mesh.selectedEdges.end());
    std::unordered_map<uint32_t, uint32_t> dupMap;
    for (const auto& ek : edges) {
        if (!dupMap.count(ek.a)) dupMap[ek.a] = mesh.addVertex(mesh.vertices[ek.a].pos + delta, false);
        if (!dupMap.count(ek.b)) dupMap[ek.b] = mesh.addVertex(mesh.vertices[ek.b].pos + delta, false);
    }
    mesh.selectedEdges.clear();
    for (const auto& ek : edges) {
        uint32_t na = dupMap[ek.a];
        uint32_t nb = dupMap[ek.b];
        mesh.addFace({ek.a, ek.b, nb, na}, 0, false);
        mesh.selectedEdges.insert(EdgeKey(na, nb));
    }
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(edges.size()), "Extruded edges"};
}

OpResult insetFaces(Mesh& mesh, float thickness) {
    std::vector<uint32_t> selFaces;
    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.faces.size()); ++i) {
        if (mesh.faces[i].selected) selFaces.push_back(i);
    }
    if (selFaces.empty()) return {false, 0, "Select faces first"};

    float t = std::clamp(thickness, 0.02f, 0.92f);

    for (uint32_t fi : selFaces) {
        Face fCopy = mesh.faces[fi];
        Vec3 center = mesh.computeFaceCenter(fi);
        size_t n = fCopy.verts.size();
        if (n < 3) continue;

        std::vector<uint32_t> inner(n);
        for (size_t i = 0; i < n; ++i) {
            Vec3 p = mesh.vertices[fCopy.verts[i]].pos;
            inner[i] = mesh.addVertex(lerp(p, center, t), false);
        }

        // Replace original face with inner face.
        mesh.faces[fi].verts = inner;
        mesh.faces[fi].selected = true;

        // Add surrounding quad ring.
        for (size_t i = 0; i < n; ++i) {
            size_t ni = (i + 1) % n;
            mesh.addFace({fCopy.verts[i], fCopy.verts[ni], inner[ni], inner[i]}, fCopy.materialIndex, false);
        }
    }

    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, static_cast<uint32_t>(selFaces.size()), "Inset faces"};
}

OpResult bevelEdges(Mesh& mesh, float width, int segments) {
    mesh.ensureTopology();
    float w = std::clamp(width, 0.005f, 0.45f);
    int segs = std::clamp(segments, 1, 6);

    if (mesh.selectedEdges.empty()) return {false, 0, "Select edges first"};

    // Collect selected edge keys before mutating.
    std::unordered_set<EdgeKey, EdgeKeyHash> bevelSet = mesh.selectedEdges;
    std::unordered_set<uint32_t> touchedVerts;
    for (const auto& ek : bevelSet) {
        touchedVerts.insert(ek.a);
        touchedVerts.insert(ek.b);
    }

    // Build per-face inset/corner-pulled vertices at beveled edges.
    std::vector<Face> oldFaces = mesh.faces;
    std::vector<Vec3> oldPos(mesh.vertices.size());
    for (size_t i = 0; i < mesh.vertices.size(); ++i) oldPos[i] = mesh.vertices[i].pos;

    mesh.faces.clear();
    mesh.selectedEdges.clear();

    // Map (faceIdx, vertIdx) -> pulled vertex index
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> cornerVert;
    // Map (edgeKey) -> list of (faceIdx, v0_new, v1_new)
    std::unordered_map<EdgeKey, std::vector<std::tuple<uint32_t, uint32_t, uint32_t>>, EdgeKeyHash> edgeSideCorners;

    for (uint32_t fi = 0; fi < static_cast<uint32_t>(oldFaces.size()); ++fi) {
        const auto& f = oldFaces[fi];
        size_t n = f.verts.size();
        std::vector<uint32_t> newFaceVerts;
        newFaceVerts.reserve(n);

        Vec3 fCenter{};
        for (uint32_t vi : f.verts) fCenter += oldPos[vi];
        fCenter = fCenter / static_cast<float>(n);

        for (size_t i = 0; i < n; ++i) {
            uint32_t v = f.verts[i];
            uint32_t vPrev = f.verts[(i + n - 1) % n];
            uint32_t vNext = f.verts[(i + 1) % n];

            bool prevBevel = bevelSet.count(EdgeKey(vPrev, v)) > 0;
            bool nextBevel = bevelSet.count(EdgeKey(v, vNext)) > 0;

            if (!prevBevel && !nextBevel) {
                newFaceVerts.push_back(v);
                cornerVert[{fi, v}] = v;
            } else {
                // Slide corner inward along the face plane toward non-beveled neighbor or center.
                Vec3 p = oldPos[v];
                Vec3 dir{};
                if (prevBevel && !nextBevel) dir = (oldPos[vNext] - p).normalized();
                else if (nextBevel && !prevBevel) dir = (oldPos[vPrev] - p).normalized();
                else dir = (fCenter - p).normalized();

                float edgeLen = std::min((oldPos[vPrev] - p).length(), (oldPos[vNext] - p).length());
                float dist = std::min(w, edgeLen * 0.42f);
                uint32_t nv = mesh.addVertex(p + dir * dist, false);
                newFaceVerts.push_back(nv);
                cornerVert[{fi, v}] = nv;
            }
        }
        mesh.addFace(newFaceVerts, f.materialIndex, f.selected);

        for (size_t i = 0; i < n; ++i) {
            uint32_t a = f.verts[i];
            uint32_t b = f.verts[(i + 1) % n];
            EdgeKey ek(a, b);
            if (bevelSet.count(ek) > 0) {
                uint32_t na = cornerVert[{fi, a}];
                uint32_t nb = cornerVert[{fi, b}];
                if (a == ek.a) edgeSideCorners[ek].push_back({fi, na, nb});
                else edgeSideCorners[ek].push_back({fi, nb, na});
            }
        }
    }

    // Bridge bevel quads between opposite sides of each beveled edge (with multi-segment rounding).
    for (const auto& [ek, sides] : edgeSideCorners) {
        if (sides.size() != 2) continue;
        uint32_t a0 = std::get<1>(sides[0]), b0 = std::get<2>(sides[0]);
        uint32_t a1 = std::get<1>(sides[1]), b1 = std::get<2>(sides[1]);
        uint32_t mat = oldFaces[std::get<0>(sides[0])].materialIndex;

        Vec3 origA = oldPos[ek.a];
        Vec3 origB = oldPos[ek.b];

        // Create intermediate rounded profile rows if segs > 1
        std::vector<std::pair<uint32_t, uint32_t>> rows;
        rows.push_back({a0, b0});
        for (int s = 1; s < segs; ++s) {
            float t = static_cast<float>(s) / static_cast<float>(segs);
            // Quadratic Bezier toward original edge gives crisp rounded chamfer.
            float u = 1.0f - t;
            Vec3 pA = mesh.vertices[a0].pos * (u * u) + origA * (2.0f * u * t) + mesh.vertices[a1].pos * (t * t);
            Vec3 pB = mesh.vertices[b0].pos * (u * u) + origB * (2.0f * u * t) + mesh.vertices[b1].pos * (t * t);
            uint32_t ra = mesh.addVertex(pA, false);
            uint32_t rb = mesh.addVertex(pB, false);
            rows.push_back({ra, rb});
        }
        rows.push_back({a1, b1});

        for (size_t r = 0; r + 1 < rows.size(); ++r) {
            // Winding checked against original outward orientation of side 0
            uint32_t v0 = rows[r].first, v1 = rows[r + 1].first;
            uint32_t v2 = rows[r + 1].second, v3 = rows[r].second;
            Vec3 e1 = mesh.vertices[v1].pos - mesh.vertices[v0].pos;
            Vec3 e2 = mesh.vertices[v2].pos - mesh.vertices[v0].pos;
            Vec3 n = e1.cross(e2);
            Vec3 mid = (mesh.vertices[v0].pos + mesh.vertices[v2].pos) * 0.5f;
            Vec3 outHint = mid - ((origA + origB) * 0.5f - (oldFaces[std::get<0>(sides[0])].normal + oldFaces[std::get<0>(sides[1])].normal) * 0.1f);
            if (n.dot(outHint) < 0.0f) {
                mesh.addFace({v0, v3, v2, v1}, mat, true);
            } else {
                mesh.addFace({v0, v1, v2, v3}, mat, true);
            }
            if (r == rows.size() / 2) {
                mesh.selectedEdges.insert(EdgeKey(v0, v3));
            }
        }
    }

    // Fill corner polygons at vertices incident to >= 3 beveled edges (e.g. cube corners).
    for (uint32_t v : touchedVerts) {
        std::vector<uint32_t> ring;
        for (const auto& [fv, nv] : cornerVert) {
            if (fv.second == v && nv != v) {
                if (std::find(ring.begin(), ring.end(), nv) == ring.end()) ring.push_back(nv);
            }
        }
        if (ring.size() >= 3) {
            Vec3 center{};
            for (uint32_t ri : ring) center += mesh.vertices[ri].pos;
            center = center / static_cast<float>(ring.size());
            Vec3 outNormal = (center - oldPos[v]);
            if (outNormal.lengthSq() < 1e-8f) outNormal = center.normalized();
            else outNormal = (-outNormal).normalized();

            // Sort ring angles around outNormal.
            Vec3 ref = (std::fabs(outNormal.y) < 0.9f) ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
            Vec3 bx = ref.cross(outNormal).normalized();
            Vec3 by = outNormal.cross(bx).normalized();
            std::sort(ring.begin(), ring.end(), [&](uint32_t a, uint32_t b) {
                Vec3 da = mesh.vertices[a].pos - center;
                Vec3 db = mesh.vertices[b].pos - center;
                return std::atan2(da.dot(by), da.dot(bx)) < std::atan2(db.dot(by), db.dot(bx));
            });
            mesh.addFace(ring, 0, false);
        }
    }

    mesh.compact();
    return {true, static_cast<uint32_t>(bevelSet.size()), "Beveled edges"};
}

OpResult bevelFaces(Mesh& mesh, float width, int segments) {
    // Select perimeter edges of selected faces and delegate to bevelEdges.
    std::unordered_map<EdgeKey, int, EdgeKeyHash> counts;
    for (const auto& f : mesh.faces) {
        if (!f.selected) continue;
        for (size_t i = 0; i < f.verts.size(); ++i) {
            counts[EdgeKey(f.verts[i], f.verts[(i + 1) % f.verts.size()])]++;
        }
    }
    if (counts.empty()) return {false, 0, "Select faces first"};
    mesh.selectedEdges.clear();
    for (const auto& [ek, cnt] : counts) {
        if (cnt == 1) mesh.selectedEdges.insert(ek);
    }
    return bevelEdges(mesh, width, segments);
}

OpResult loopCut(Mesh& mesh, uint32_t edgeIndex, float slide) {
    mesh.ensureTopology();
    const auto& edges = mesh.edges();
    if (edgeIndex >= edges.size()) return {false, 0, "Pick an edge on a quad loop"};

    float t = std::clamp(slide, 0.05f, 0.95f);

    // Collect the quad edge ring starting at edgeIndex.
    std::unordered_set<EdgeKey, EdgeKeyHash> ringEdges;
    std::vector<std::pair<EdgeKey, float>> orderedSplit; // stores slide orientation
    std::queue<uint32_t> q;
    std::unordered_set<uint32_t> visitedFaces;

    EdgeKey startKey(edges[edgeIndex].v0, edges[edgeIndex].v1);
    ringEdges.insert(startKey);
    q.push(edgeIndex);

    while (!q.empty()) {
        uint32_t ei = q.front(); q.pop();
        const auto& e = edges[ei];
        for (uint32_t fi : e.faces) {
            if (visitedFaces.count(fi)) continue;
            const auto& f = mesh.faces[fi];
            if (f.verts.size() != 4) continue;
            uint32_t c = 0, d = 0;
            if (!findOppositeQuadEdge(f, e.v0, e.v1, c, d)) continue;
            visitedFaces.insert(fi);
            EdgeKey oppKey(c, d);
            if (!ringEdges.count(oppKey)) {
                ringEdges.insert(oppKey);
                int nextIdx = mesh.findEdgeIndex(c, d);
                if (nextIdx >= 0) q.push(static_cast<uint32_t>(nextIdx));
            }
        }
    }

    if (visitedFaces.empty()) return {false, 0, "Edge is not part of a quad ring"};

    // Create split vertex for each ring edge.
    std::unordered_map<EdgeKey, uint32_t, EdgeKeyHash> midVert;
    for (const auto& ek : ringEdges) {
        Vec3 p = lerp(mesh.vertices[ek.a].pos, mesh.vertices[ek.b].pos, t);
        midVert[ek] = mesh.addVertex(p, false);
    }

    // Split each visited quad into two quads.
    mesh.selectedEdges.clear();
    uint32_t newEdgeCount = 0;
    for (uint32_t fi : visitedFaces) {
        Face f = mesh.faces[fi];
        // Find which pair of opposite edges is in ringEdges.
        int cutIdx = -1;
        for (int i = 0; i < 2; ++i) {
            EdgeKey e0(f.verts[i], f.verts[i + 1]);
            EdgeKey e2(f.verts[(i + 2) % 4], f.verts[(i + 3) % 4]);
            if (ringEdges.count(e0) && ringEdges.count(e2)) {
                cutIdx = i;
                break;
            }
        }
        if (cutIdx < 0) continue;

        uint32_t v0 = f.verts[cutIdx];
        uint32_t v1 = f.verts[(cutIdx + 1) % 4];
        uint32_t v2 = f.verts[(cutIdx + 2) % 4];
        uint32_t v3 = f.verts[(cutIdx + 3) % 4];
        uint32_t m01 = midVert[EdgeKey(v0, v1)];
        uint32_t m23 = midVert[EdgeKey(v2, v3)];

        mesh.faces[fi].verts = {v0, m01, m23, v3};
        mesh.faces[fi].selected = false;
        mesh.addFace({m01, v1, v2, m23}, f.materialIndex, false);
        mesh.selectedEdges.insert(EdgeKey(m01, m23));
        ++newEdgeCount;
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

        // 1. Face points
        std::vector<Vec3> facePoints(numF);
        for (size_t fi = 0; fi < numF; ++fi) {
            facePoints[fi] = mesh.computeFaceCenter(static_cast<uint32_t>(fi));
        }

        // Build vertex->faces and vertex->edges adjacency
        std::vector<std::vector<uint32_t>> vFaces(numV);
        std::vector<std::vector<uint32_t>> vEdges(numV);
        for (uint32_t fi = 0; fi < static_cast<uint32_t>(numF); ++fi) {
            for (uint32_t vi : mesh.faces[fi].verts) vFaces[vi].push_back(fi);
        }
        for (uint32_t ei = 0; ei < static_cast<uint32_t>(numE); ++ei) {
            vEdges[edges[ei].v0].push_back(ei);
            vEdges[edges[ei].v1].push_back(ei);
        }

        // 2. Edge points
        std::vector<Vec3> edgePoints(numE);
        std::vector<Vec3> edgeMidpoints(numE);
        std::unordered_map<EdgeKey, uint32_t, EdgeKeyHash> edgeIdxMap;
        edgeIdxMap.reserve(numE);
        for (uint32_t ei = 0; ei < static_cast<uint32_t>(numE); ++ei) {
            const auto& e = edges[ei];
            edgeIdxMap[EdgeKey(e.v0, e.v1)] = ei;
            Vec3 mid = (mesh.vertices[e.v0].pos + mesh.vertices[e.v1].pos) * 0.5f;
            edgeMidpoints[ei] = mid;
            if (e.faces.size() == 2) {
                edgePoints[ei] = (mesh.vertices[e.v0].pos + mesh.vertices[e.v1].pos +
                                  facePoints[e.faces[0]] + facePoints[e.faces[1]]) * 0.25f;
            } else {
                // Boundary / crease rule
                edgePoints[ei] = mid;
            }
        }

        // 3. Updated original vertices
        Mesh next;
        next.vertices.reserve(numV + numF + numE);
        for (size_t vi = 0; vi < numV; ++vi) {
            const Vec3& P = mesh.vertices[vi].pos;
            std::vector<uint32_t> boundaryEdges;
            for (uint32_t ei : vEdges[vi]) {
                if (edges[ei].faces.size() < 2) boundaryEdges.push_back(ei);
            }
            if (!boundaryEdges.empty()) {
                Vec3 sum = P * 6.0f;
                float w = 6.0f;
                for (uint32_t ei : boundaryEdges) {
                    uint32_t other = (edges[ei].v0 == vi) ? edges[ei].v1 : edges[ei].v0;
                    sum += mesh.vertices[other].pos;
                    w += 1.0f;
                }
                next.addVertex(sum / w, mesh.vertices[vi].selected);
            } else if (!vFaces[vi].empty() && !vEdges[vi].empty()) {
                Vec3 F{};
                for (uint32_t fi : vFaces[vi]) F += facePoints[fi];
                F = F / static_cast<float>(vFaces[vi].size());

                Vec3 R{};
                for (uint32_t ei : vEdges[vi]) R += edgeMidpoints[ei];
                R = R / static_cast<float>(vEdges[vi].size());

                float n = static_cast<float>(vEdges[vi].size());
                Vec3 np = (F + 2.0f * R + (n - 3.0f) * P) / n;
                next.addVertex(np, mesh.vertices[vi].selected);
            } else {
                next.addVertex(P, mesh.vertices[vi].selected);
            }
        }

        uint32_t faceVertBase = static_cast<uint32_t>(next.vertices.size());
        for (size_t fi = 0; fi < numF; ++fi) next.addVertex(facePoints[fi], false);

        uint32_t edgeVertBase = static_cast<uint32_t>(next.vertices.size());
        for (size_t ei = 0; ei < numE; ++ei) next.addVertex(edgePoints[ei], false);

        // 4. Connect each n-gon into n quads
        for (size_t fi = 0; fi < numF; ++fi) {
            const auto& f = mesh.faces[fi];
            size_t n = f.verts.size();
            uint32_t fvi = faceVertBase + static_cast<uint32_t>(fi);
            for (size_t i = 0; i < n; ++i) {
                uint32_t vPrev = f.verts[(i + n - 1) % n];
                uint32_t vCurr = f.verts[i];
                uint32_t vNext = f.verts[(i + 1) % n];
                uint32_t ePrev = edgeVertBase + edgeIdxMap[EdgeKey(vPrev, vCurr)];
                uint32_t eNext = edgeVertBase + edgeIdxMap[EdgeKey(vCurr, vNext)];
                next.addFace({vCurr, eNext, fvi, ePrev}, f.materialIndex, f.selected);
            }
        }

        next.recomputeNormals();
        mesh = std::move(next);
    }

    return {true, static_cast<uint32_t>(mesh.faces.size()), "Catmull-Clark subdivided"};
}

OpResult subdivideSimple(Mesh& mesh, int levels) {
    int lv = std::clamp(levels, 1, 3);
    for (int step = 0; step < lv; ++step) {
        mesh.ensureTopology();
        const auto& edges = mesh.edges();
        std::unordered_map<EdgeKey, uint32_t, EdgeKeyHash> eMid;
        for (const auto& e : edges) {
            eMid[EdgeKey(e.v0, e.v1)] = mesh.addVertex((mesh.vertices[e.v0].pos + mesh.vertices[e.v1].pos) * 0.5f);
        }
        std::vector<Face> oldFaces = mesh.faces;
        mesh.faces.clear();
        for (const auto& f : oldFaces) {
            uint32_t cIdx = mesh.addVertex(Vec3{});
            Vec3 c{};
            for (uint32_t vi : f.verts) c += mesh.vertices[vi].pos;
            mesh.vertices[cIdx].pos = c / static_cast<float>(f.verts.size());

            size_t n = f.verts.size();
            for (size_t i = 0; i < n; ++i) {
                uint32_t vp = f.verts[(i + n - 1) % n];
                uint32_t vc = f.verts[i];
                uint32_t vn = f.verts[(i + 1) % n];
                mesh.addFace({vc, eMid[EdgeKey(vc, vn)], cIdx, eMid[EdgeKey(vp, vc)]}, f.materialIndex, f.selected);
            }
        }
        mesh.markTopologyDirty();
        mesh.recomputeNormals();
    }
    return {true, static_cast<uint32_t>(mesh.faces.size()), "Subdivided mesh"};
}

OpResult bridgeSelectedEdges(Mesh& mesh) {
    if (mesh.selectedEdges.size() != 2) {
        return {false, 0, "Select exactly 2 edges to bridge"};
    }
    auto it = mesh.selectedEdges.begin();
    EdgeKey e0 = *it++;
    EdgeKey e1 = *it;

    // Pick orientation that avoids bowtie crossing.
    Vec3 a0 = mesh.vertices[e0.a].pos, b0 = mesh.vertices[e0.b].pos;
    Vec3 a1 = mesh.vertices[e1.a].pos, b1 = mesh.vertices[e1.b].pos;
    float dStraight = (a0 - a1).lengthSq() + (b0 - b1).lengthSq();
    float dCross = (a0 - b1).lengthSq() + (b0 - a1).lengthSq();

    if (dStraight <= dCross) {
        mesh.addFace({e0.a, e0.b, e1.b, e1.a}, 0, true);
    } else {
        mesh.addFace({e0.a, e0.b, e1.a, e1.b}, 0, true);
    }
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {true, 1, "Bridged edge pair"};
}

OpResult mergeSelectedVertices(Mesh& mesh, float weldDistance) {
    std::vector<uint32_t> sel;
    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
        if (mesh.vertices[i].selected) sel.push_back(i);
    }
    if (sel.size() < 2) return {false, 0, "Select 2+ vertices to merge"};

    std::unordered_map<uint32_t, uint32_t> remap;
    uint32_t mergedCount = 0;

    if (weldDistance < 0.0f) {
        // Merge all selected to their centroid.
        Vec3 center{};
        for (uint32_t vi : sel) center += mesh.vertices[vi].pos;
        center = center / static_cast<float>(sel.size());
        uint32_t target = sel[0];
        mesh.vertices[target].pos = center;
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
        std::vector<uint32_t> cleaned;
        cleaned.reserve(f.verts.size());
        for (uint32_t vi : f.verts) {
            uint32_t nv = remap.count(vi) ? remap[vi] : vi;
            if (cleaned.empty() || cleaned.back() != nv) cleaned.push_back(nv);
        }
        if (cleaned.size() >= 2 && cleaned.front() == cleaned.back()) cleaned.pop_back();
        f.verts = std::move(cleaned);
    }

    mesh.compact();
    return {true, mergedCount, "Merged vertices"};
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
                dupMap[vi] = mesh.addVertex(mesh.vertices[vi].pos + offset, false);
            }
            nv.push_back(dupMap[vi]);
        }
        mesh.addFace(nv, f.materialIndex, true);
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
            std::reverse(f.verts.begin(), f.verts.end());
            ++count;
        }
    }
    mesh.markTopologyDirty();
    mesh.recomputeNormals();
    return {count > 0, count, "Flipped normals"};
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
    return {count > 0, count, "Assigned material"};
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
            if (!findOppositeQuadEdge(mesh.faces[fi], e.v0, e.v1, c, d)) continue;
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
    return {true, static_cast<uint32_t>(visited.size()), "Selected linked faces"};
}

} // namespace tmeshesh::ops
