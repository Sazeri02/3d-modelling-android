#include "thumbmesh/picking.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace tmesh {

namespace {

float distPointToSegment2D(const Vec2& p, const Vec2& a, const Vec2& b) {
    Vec2 ab = b - a;
    float lenSq = ab.lengthSq();
    if (lenSq < 1e-6f) return (p - a).length();
    float t = std::clamp((p - a).dot(ab) / lenSq, 0.0f, 1.0f);
    Vec2 proj = a + ab * t;
    return (p - proj).length();
}

bool pointInRect(const Vec2& p, const Vec2& rMin, const Vec2& rMax) {
    return p.x >= rMin.x && p.x <= rMax.x && p.y >= rMin.y && p.y <= rMax.y;
}

} // namespace

// Local-space BVH. Own triangle coordinates so that a copied Scene has no
// dangling mesh reference. Object motion changes the ray, not the index.
class PickIndex {
    struct Triangle { Vec3 a,b,c; AABB box; };
    struct Node { AABB box; size_t first,end,left=0,right=0; };
    std::vector<Triangle> triangles;
    std::vector<Node> nodes;

    size_t build(size_t first, size_t end) {
        const auto id = nodes.size();
        Node n{{},first,end};
        nodes.push_back(n);
        for (auto i=first; i<end; ++i) n.box.expand(triangles[i].box);
        if (end-first > 8) {
            Vec3 len = n.box.size();
            int axis = len.x >= len.y && len.x >= len.z ? 0 : len.y >= len.z ? 1 : 2;
            size_t mid = first + (end-first)/2;
            std::nth_element(triangles.begin()+first, triangles.begin()+mid, triangles.begin()+end,
                [axis](const Triangle& a, const Triangle& b) { return a.box.center()[axis] < b.box.center()[axis]; });
            n.left = build(first,mid);
            n.right = build(mid,end);
        }
        nodes[id] = n;
        return id;
    }

    bool blocks(size_t id, const Ray& r, float distance) const {
        const auto& n = nodes[id];
        float lo,hi;
        if (!n.box.intersectsRay(r,lo,hi) || lo >= distance) return false;
        if (n.left) return blocks(n.left,r,distance) || blocks(n.right,r,distance);
        for (auto i=n.first; i<n.end; ++i) {
            const auto& tri = triangles[i];
            float t;
            Vec3 hit;
            if (rayTriangleIntersect(r,tri.a,tri.b,tri.c,t,hit) && t < distance) return true;
        }
        return false;
    }

public:
    explicit PickIndex(const Mesh& mesh) {
        auto faces = mesh.triangulate();
        triangles.reserve(faces.size());
        for (const auto& t : faces) {
            Triangle tri{mesh.vertices[t.v0].pos,mesh.vertices[t.v1].pos,mesh.vertices[t.v2].pos,{}};
            tri.box.expand(tri.a);
            tri.box.expand(tri.b);
            tri.box.expand(tri.c);
            triangles.push_back(tri);
        }
        build(0,triangles.size());
    }

    bool blocks(const Vec3& from, const Vec3& point) const {
        Vec3 d = point-from;
        float tolerance = 2e-6f * std::max(1.f,d.length());
        return blocks(0,{from,d.normalized()},d.length()-tolerance);
    }
};

namespace {
struct Visibility {
    struct Instance { Mat4 inverse; std::shared_ptr<const PickIndex> index; };
    std::vector<Instance> instances;
    Visibility(const Scene& scene, bool through) {
        if (through) return;
        for (const auto& obj : scene.objects) {
            if (!obj.visible) continue;
            const auto& mesh = scene.ensureEvaluated(obj.id);
            if (!obj.pickIndex || obj.pickVersion != obj.evalVersion) {
                obj.pickIndex = std::make_shared<PickIndex>(mesh);
                obj.pickVersion = obj.evalVersion;
            }
            instances.push_back({scene.worldMatrix(obj.id).inverse(), obj.pickIndex});
        }
    }
    bool visible(const Ray& ray, const Vec3& point) const {
        for (const auto& entry : instances)
            if (entry.index->blocks(entry.inverse.transformPoint(ray.origin),
                                    entry.inverse.transformPoint(point))) return false;
        return true;
    }
};
} // namespace

PickResult pickScene(
    const Scene& scene,
    const Vec2& screenPx,
    float viewWidth,
    float viewHeight,
    const Mat4& viewProj,
    SelectMode mode,
    float thumbRadiusPx,
    bool allowOccluded
) {
    PickResult best;
    Mat4 vpInv = viewProj.inverse();
    Ray ray = unprojectRay(screenPx, viewWidth, viewHeight, vpInv);

    // 1. In Vertex or Edge edit mode on the active object, use magnetic screen-space picking
    // with optional occlusion filtering so back-side vertices don't steal front-side taps!
    if (mode == SelectMode::Vertex || mode == SelectMode::Edge) {
        if (const SceneObject* active = scene.activeObject()) {
            if (active->visible && !active->locked) {
                Mat4 world = scene.worldMatrix(active->id);
                Mat4 mvp = viewProj * world;
                const Mesh& mesh = active->baseMesh;

                Visibility visibility(scene, allowOccluded);
                auto isVisiblePoint = [&](const Vec3& worldPt, const Vec2& sp) {
                    return allowOccluded || visibility.visible(unprojectRay(sp,viewWidth,viewHeight,vpInv),worldPt);
                };

                if (mode == SelectMode::Vertex) {
                    float bestScreenDist = thumbRadiusPx;
                    float bestDepth = std::numeric_limits<float>::max();
                    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
                        Vec2 sp; float depth = 0.0f;
                        if (!projectToScreen(mesh.vertices[i].pos, mvp, viewWidth, viewHeight, sp, depth)) continue;
                        float d = (sp - screenPx).length();
                        if (d > thumbRadiusPx) continue;
                        Vec3 wp = world.transformPoint(mesh.vertices[i].pos);
                        if (!isVisiblePoint(wp, sp)) continue;
                        if (d < bestScreenDist - 2.0f || (std::fabs(d - bestScreenDist) <= 2.0f && depth < bestDepth)) {
                            bestScreenDist = d;
                            bestDepth = depth;
                            best.hit = true;
                            best.objectId = active->id;
                            best.elementType = SelectMode::Vertex;
                            best.elementIndex = i;
                            best.screenDistancePx = d;
                            best.distance = depth;
                            best.worldHit = wp;
                        }
                    }
                    if (best.hit) return best;
                } else {
                    mesh.ensureTopology();
                    const auto& edges = mesh.edges();
                    float bestScreenDist = thumbRadiusPx;
                    float bestDepth = std::numeric_limits<float>::max();
                    for (uint32_t i = 0; i < static_cast<uint32_t>(edges.size()); ++i) {
                        Vec2 s0, s1; float d0 = 0.0f, d1 = 0.0f;
                        if (!projectToScreen(mesh.vertices[edges[i].v0].pos, mvp, viewWidth, viewHeight, s0, d0)) continue;
                        if (!projectToScreen(mesh.vertices[edges[i].v1].pos, mvp, viewWidth, viewHeight, s1, d1)) continue;
                        float sd = distPointToSegment2D(screenPx, s0, s1);
                        if (sd > thumbRadiusPx) continue;
                        Vec3 midLocal = (mesh.vertices[edges[i].v0].pos + mesh.vertices[edges[i].v1].pos) * 0.5f;
                        Vec3 midWorld = world.transformPoint(midLocal);
                        Vec2 midSp = (s0 + s1) * 0.5f;
                        if (!isVisiblePoint(midWorld, midSp)) continue;
                        float midDepth = (d0 + d1) * 0.5f;
                        if (sd < bestScreenDist - 2.0f || (std::fabs(sd - bestScreenDist) <= 2.0f && midDepth < bestDepth)) {
                            bestScreenDist = sd;
                            bestDepth = midDepth;
                            best.hit = true;
                            best.objectId = active->id;
                            best.elementType = SelectMode::Edge;
                            best.elementIndex = i;
                            best.screenDistancePx = sd;
                            best.distance = midDepth;
                            best.worldHit = midWorld;
                        }
                    }
                    if (best.hit) return best;
                }
            }
        }
    }

    if (mode == SelectMode::Vertex || mode == SelectMode::Edge) return best;

    // 2. Ray-triangle picking with per-object AABB early-out.
    float bestT = std::numeric_limits<float>::max();

    auto testObject = [&](const SceneObject& obj, const Mesh& mesh, SelectMode reportType) {
        if (!obj.visible || mesh.faces.empty()) return;
        Mat4 world = scene.worldMatrix(obj.id);
        AABB worldBox = mesh.bounds().transformed(world);
        float tMin = 0.0f, tMax = 0.0f;
        if (!worldBox.intersectsRay(ray, tMin, tMax)) return;
        if (tMin > bestT) return;

        Mat4 invW = world.inverse();
        Ray localRay{invW.transformPoint(ray.origin), invW.transformVector(ray.dir).normalized()};
        auto tris = mesh.triangulate();
        for (const auto& tri : tris) {
            float t = 0.0f; Vec3 hitLocal;
            if (rayTriangleIntersect(localRay, mesh.vertices[tri.v0].pos, mesh.vertices[tri.v1].pos, mesh.vertices[tri.v2].pos, t, hitLocal)) {
                Vec3 hitWorld = world.transformPoint(hitLocal);
                float worldDist = (hitWorld - ray.origin).length();
                if (worldDist < bestT) {
                    bestT = worldDist;
                    best.hit = !obj.locked;
                    best.objectId = obj.id;
                    best.elementType = reportType;
                    // Map evaluated modifier face back to base-mesh sourceFaceId when in Face mode!
                    uint32_t reportIdx = tri.faceIndex;
                    if (reportType == SelectMode::Face && tri.faceIndex < mesh.faces.size() &&
                        mesh.faces[tri.faceIndex].sourceFaceId < obj.baseMesh.faces.size()) {
                        reportIdx = mesh.faces[tri.faceIndex].sourceFaceId;
                    }
                    best.elementIndex = reportIdx;
                    best.distance = worldDist;
                    best.worldHit = hitWorld;
                }
            }
        }
    };

    for (const auto& obj : scene.objects) {
        testObject(obj, scene.ensureEvaluated(obj.id), mode == SelectMode::Object ? SelectMode::Object : SelectMode::Face);
    }

    return best;
}

uint32_t pickBoxSelection(
    Scene& scene,
    const Vec2& cornerA,
    const Vec2& cornerB,
    float viewWidth,
    float viewHeight,
    const Mat4& viewProj,
    SelectMode mode,
    SelectAction action,
    bool allowOccluded
) {
    Vec2 rMin{std::min(cornerA.x, cornerB.x), std::min(cornerA.y, cornerB.y)};
    Vec2 rMax{std::max(cornerA.x, cornerB.x), std::max(cornerA.y, cornerB.y)};

    if (mode == SelectMode::Object) {
        // Object mode has one active object. Resolve overlaps by depth, and
        // never report that several objects were selected when only one was.
        uint32_t hit = 0;
        float nearest = std::numeric_limits<float>::infinity();
        for (const auto& obj : scene.objects) {
            if (!obj.visible || obj.locked) continue;
            auto box = scene.ensureEvaluated(obj.id).bounds();
            if (!box.valid()) continue;
            Vec3 c = scene.worldMatrix(obj.id).transformPoint(box.center());
            Vec2 sp;
            float depth;
            if (!projectToScreen(c,viewProj,viewWidth,viewHeight,sp,depth) || !pointInRect(sp,rMin,rMax)) continue;
            if (!allowOccluded && pickScene(scene,sp,viewWidth,viewHeight,viewProj,mode,0,false).objectId!=obj.id) continue;
            if (action==SelectAction::Subtract && scene.activeObjectId!=obj.id) continue;
            if (depth < nearest) { hit = obj.id; nearest = depth; }
        }
        if (action==SelectAction::Add && scene.activeObjectId) return 0;
        if (!hit && action!=SelectAction::Replace) return 0;
        if (action==SelectAction::Subtract || (action==SelectAction::Toggle && scene.activeObjectId==hit))
            scene.activeObjectId = 0;
        else scene.activeObjectId = hit;
        return hit ? 1 : 0;
    }

    SceneObject* active = scene.activeObject();
    if (!active || !active->visible || active->locked) return 0;
    Mesh& mesh = active->baseMesh;
    Mat4 world = scene.worldMatrix(active->id);
    Mat4 mvp = viewProj * world;
    const Mat4 inverse = viewProj.inverse();
    Visibility visibility(scene, allowOccluded);
    auto visible = [&](const Vec3& point, const Vec2& pixel) {
        return allowOccluded || visibility.visible(unprojectRay(pixel,viewWidth,viewHeight,inverse),world.transformPoint(point));
    };

    if (action == SelectAction::Replace) mesh.clearSelection();

    auto applyBool = [&](bool cur, bool inBox) -> bool {
        if (!inBox) return cur;
        switch (action) {
            case SelectAction::Replace: return true;
            case SelectAction::Add: return true;
            case SelectAction::Subtract: return false;
            case SelectAction::Toggle: return !cur;
        }
        return cur;
    };

    uint32_t affected = 0;
    if (mode == SelectMode::Vertex) {
        for (auto& v : mesh.vertices) {
            Vec2 sp; float d = 0.0f;
            if (projectToScreen(v.pos, mvp, viewWidth, viewHeight, sp, d) && pointInRect(sp, rMin, rMax) && visible(v.pos,sp)) {
                v.selected = applyBool(v.selected, true);
                ++affected;
            }
        }
    } else if (mode == SelectMode::Edge) {
        mesh.ensureTopology();
        const auto edges = mesh.edges();
        for (const auto& e : edges) {
            Vec2 s0, s1; float d0 = 0.0f, d1 = 0.0f;
            bool ok0 = projectToScreen(mesh.vertices[e.v0].pos, mvp, viewWidth, viewHeight, s0, d0);
            bool ok1 = projectToScreen(mesh.vertices[e.v1].pos, mvp, viewWidth, viewHeight, s1, d1);
            if (!ok0 || !ok1) continue;
            Vec2 mid = (s0 + s1) * 0.5f;
            if (pointInRect(s0, rMin, rMax) || pointInRect(s1, rMin, rMax) || pointInRect(mid, rMin, rMax)) {
                const Vec3 midpoint = (mesh.vertices[e.v0].pos + mesh.vertices[e.v1].pos) * .5f;
                if (!visible(midpoint,mid)) continue;
                bool cur = mesh.isEdgeSelected(e.v0, e.v1);
                mesh.setEdgeSelected(e.v0, e.v1, applyBool(cur, true));
                ++affected;
            }
        }
    } else if (mode == SelectMode::Face) {
        for (uint32_t fi = 0; fi < static_cast<uint32_t>(mesh.faces.size()); ++fi) {
            Vec3 fc = mesh.computeFaceCenter(fi);
            Vec2 sp; float d = 0.0f;
            if (projectToScreen(fc, mvp, viewWidth, viewHeight, sp, d) && pointInRect(sp, rMin, rMax) && visible(fc,sp)) {
                mesh.faces[fi].selected = applyBool(mesh.faces[fi].selected, true);
                ++affected;
            }
        }
    }

    if (affected > 0) mesh.markGeometryDirty();
    return affected;
}

GizmoHandle pickGizmoHandle(
    const Vec3& pivotWorld,
    const Vec3& basisX,
    const Vec3& basisY,
    const Vec3& basisZ,
    float gizmoWorldScale,
    int toolMode,
    const Vec2& screenPx,
    float viewWidth,
    float viewHeight,
    const Mat4& viewProj,
    float hitRadiusPx
) {
    if (toolMode < 1 || toolMode > 3) return GizmoHandle::None;
    Vec2 spOrigin; float dOrig = 0.0f;
    if (!projectToScreen(pivotWorld, viewProj, viewWidth, viewHeight, spOrigin, dOrig)) {
        return GizmoHandle::None;
    }

    float bestDist = hitRadiusPx;
    GizmoHandle best = GizmoHandle::None;

    if (toolMode == 2) {
        // Rotate rings: sample 24 segments around each axis ring in screen space
        const Vec3 axes[3][2] = {
            {basisY, basisZ}, // X ring lies in YZ plane
            {basisX, basisZ}, // Y ring lies in XZ plane
            {basisX, basisY}  // Z ring lies in XY plane
        };
        const GizmoHandle handles[3] = {GizmoHandle::AxisX, GizmoHandle::AxisY, GizmoHandle::AxisZ};
        const int segs = 24;
        for (int a = 0; a < 3; ++a) {
            for (int i = 0; i < segs; ++i) {
                float a0 = kTwoPi * static_cast<float>(i) / segs;
                float a1 = kTwoPi * static_cast<float>(i + 1) / segs;
                Vec3 p0 = pivotWorld + (axes[a][0] * std::cos(a0) + axes[a][1] * std::sin(a0)) * gizmoWorldScale;
                Vec3 p1 = pivotWorld + (axes[a][0] * std::cos(a1) + axes[a][1] * std::sin(a1)) * gizmoWorldScale;
                Vec2 s0, s1; float dd0 = 0, dd1 = 0;
                if (!projectToScreen(p0, viewProj, viewWidth, viewHeight, s0, dd0)) continue;
                if (!projectToScreen(p1, viewProj, viewWidth, viewHeight, s1, dd1)) continue;
                float sd = distPointToSegment2D(screenPx, s0, s1);
                if (sd < bestDist) {
                    bestDist = sd;
                    best = handles[a];
                }
            }
        }
        return best;
    }

    // Move & Scale: check planar squares first (for Move), then 3 axis stems, then center handle
    if (toolMode == 1) {
        const std::pair<Vec3, GizmoHandle> planes[3] = {
            {pivotWorld + (basisX + basisY) * (gizmoWorldScale * 0.32f), GizmoHandle::PlaneXY},
            {pivotWorld + (basisX + basisZ) * (gizmoWorldScale * 0.32f), GizmoHandle::PlaneXZ},
            {pivotWorld + (basisY + basisZ) * (gizmoWorldScale * 0.32f), GizmoHandle::PlaneYZ}
        };
        for (const auto& [pt, h] : planes) {
            Vec2 sp; float d = 0;
            if (projectToScreen(pt, viewProj, viewWidth, viewHeight, sp, d)) {
                float dist = (sp - screenPx).length();
                if (dist < hitRadiusPx * 0.65f && dist < bestDist) {
                    bestDist = dist;
                    best = h;
                }
            }
        }
    }

    // Center free handle
    float centerDist = (spOrigin - screenPx).length();
    if (centerDist < hitRadiusPx * 0.65f && centerDist < bestDist) {
        bestDist = centerDist;
        best = GizmoHandle::FreeCenter;
    }

    // 3 Axis arrows/stems
    const std::pair<Vec3, GizmoHandle> axisEnds[3] = {
        {pivotWorld + basisX * gizmoWorldScale, GizmoHandle::AxisX},
        {pivotWorld + basisY * gizmoWorldScale, GizmoHandle::AxisY},
        {pivotWorld + basisZ * gizmoWorldScale, GizmoHandle::AxisZ}
    };
    for (const auto& [endPt, h] : axisEnds) {
        Vec2 spEnd; float dEnd = 0;
        if (!projectToScreen(endPt, viewProj, viewWidth, viewHeight, spEnd, dEnd)) continue;
        float sd = distPointToSegment2D(screenPx, spOrigin, spEnd);
        if (sd < bestDist) {
            bestDist = sd;
            best = h;
        }
    }

    return best;
}

Vec3 snapPosition(
    const Scene& scene,
    const Vec3& candidate,
    const SnapConfig& cfg,
    uint32_t ignoreObjectId,
    bool* outSnapped
) {
    if (outSnapped) *outSnapped = false;
    if (!cfg.enabled) return candidate;

    Vec3 result = candidate;
    float bestDistSq = cfg.vertexSnapRadius * cfg.vertexSnapRadius;
    bool snappedToFeature = false;

    if (cfg.snapVertex || cfg.snapMidpoint || cfg.snapEdge) {
        for (const auto& obj : scene.objects) {
            if (!obj.visible || obj.id == ignoreObjectId) continue;
            Mat4 world = scene.worldMatrix(obj.id);
            const Mesh& mesh = scene.ensureEvaluated(obj.id);
            AABB wb = mesh.bounds().transformed(world);
            if (!wb.valid()) continue;
            // Fast AABB proximity skip
            if (candidate.x < wb.min.x - cfg.vertexSnapRadius || candidate.x > wb.max.x + cfg.vertexSnapRadius ||
                candidate.y < wb.min.y - cfg.vertexSnapRadius || candidate.y > wb.max.y + cfg.vertexSnapRadius ||
                candidate.z < wb.min.z - cfg.vertexSnapRadius || candidate.z > wb.max.z + cfg.vertexSnapRadius) {
                continue;
            }
            if (cfg.snapVertex) {
                for (const auto& v : mesh.vertices) {
                    Vec3 wp = world.transformPoint(v.pos);
                    float dSq = (wp - candidate).lengthSq();
                    if (dSq < bestDistSq) {
                        bestDistSq = dSq;
                        result = wp;
                        snappedToFeature = true;
                    }
                }
            }
            if (cfg.snapMidpoint || cfg.snapEdge) {
                for (const auto& e : mesh.edges()) {
                    const Vec3 a = world.transformPoint(mesh.vertices[e.v0].pos);
                    const Vec3 ab = world.transformPoint(mesh.vertices[e.v1].pos) - a;
                    float t = .5f;
                    if (cfg.snapEdge && ab.lengthSq() > 0)
                        t = std::clamp((candidate - a).dot(ab) / ab.lengthSq(), 0.f, 1.f);
                    const Vec3 feature = a + ab * t;
                    const float dSq = (feature - candidate).lengthSq();
                    if (dSq < bestDistSq) {
                        bestDistSq = dSq;
                        result = feature;
                        snappedToFeature = true;
                    }
                }
            }
        }
    }

    if (snappedToFeature) {
        if (outSnapped) *outSnapped = true;
        return result;
    }

    if (cfg.snapGrid && cfg.gridStep > 1e-5f) {
        Vec3 g = snapVec3(candidate, cfg.gridStep);
        if (outSnapped) *outSnapped = (g - candidate).lengthSq() > 1e-8f;
        return g;
    }
    return candidate;
}

} // namespace tmesh
