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

// Compute nearest ray-hit depth on active base mesh for backface/occlusion filtering.
float rayDepthOnMesh(const Ray& worldRay, const Mesh& mesh, const Mat4& world) {
    AABB wb = mesh.bounds().transformed(world);
    float tMin = 0.0f, tMax = 0.0f;
    if (!wb.intersectsRay(worldRay, tMin, tMax)) return std::numeric_limits<float>::max();

    Mat4 invW = world.inverse();
    Ray localRay{invW.transformPoint(worldRay.origin), invW.transformVector(worldRay.dir).normalized()};
    auto tris = mesh.triangulate();
    float best = std::numeric_limits<float>::max();
    for (const auto& tri : tris) {
        float t = 0.0f; Vec3 hitL;
        if (rayTriangleIntersect(localRay, mesh.vertices[tri.v0].pos, mesh.vertices[tri.v1].pos, mesh.vertices[tri.v2].pos, t, hitL)) {
            float wd = (world.transformPoint(hitL) - worldRay.origin).length();
            if (wd < best) best = wd;
        }
    }
    return best;
}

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

                float surfaceDist = allowOccluded ? std::numeric_limits<float>::max()
                                                  : rayDepthOnMesh(ray, mesh, world);
                // Check if candidate point is occluded behind front surface along its own ray
                auto isVisiblePoint = [&](const Vec3& worldPt, const Vec2& sp) -> bool {
                    if (allowOccluded) return true;
                    Ray ptRay = unprojectRay(sp, viewWidth, viewHeight, vpInv);
                    float ptDist = (worldPt - ptRay.origin).length();
                    float hitDist = rayDepthOnMesh(ptRay, mesh, world);
                    // Allow small tolerance so vertices right on silhouette/corners always pass
                    return ptDist <= hitDist + 0.08f;
                };
                (void)surfaceDist;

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

    // 2. Ray-triangle picking with per-object AABB early-out.
    float bestT = std::numeric_limits<float>::max();

    auto testObject = [&](const SceneObject& obj, const Mesh& mesh, SelectMode reportType) {
        if (!obj.visible || obj.locked || mesh.faces.empty()) return;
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
                    best.hit = true;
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

    if (mode == SelectMode::Face) {
        if (const SceneObject* active = scene.activeObject()) {
            testObject(*active, active->baseMesh, SelectMode::Face);
        }
        if (best.hit) return best;
    }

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
    bool /*allowOccluded*/
) {
    Vec2 rMin{std::min(cornerA.x, cornerB.x), std::min(cornerA.y, cornerB.y)};
    Vec2 rMax{std::max(cornerA.x, cornerB.x), std::max(cornerA.y, cornerB.y)};

    if (mode == SelectMode::Object) {
        uint32_t count = 0;
        for (const auto& obj : scene.objects) {
            if (!obj.visible || obj.locked) continue;
            Vec3 c = scene.worldMatrix(obj.id).transformPoint(scene.ensureEvaluated(obj.id).bounds().center());
            Vec2 sp; float depth = 0.0f;
            if (projectToScreen(c, viewProj, viewWidth, viewHeight, sp, depth) && pointInRect(sp, rMin, rMax)) {
                scene.activeObjectId = obj.id;
                ++count;
            }
        }
        return count;
    }

    SceneObject* active = scene.activeObject();
    if (!active || !active->visible || active->locked) return 0;
    Mesh& mesh = active->baseMesh;
    Mat4 mvp = viewProj * scene.worldMatrix(active->id);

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
            if (projectToScreen(v.pos, mvp, viewWidth, viewHeight, sp, d) && pointInRect(sp, rMin, rMax)) {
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
                bool cur = mesh.isEdgeSelected(e.v0, e.v1);
                mesh.setEdgeSelected(e.v0, e.v1, applyBool(cur, true));
                ++affected;
            }
        }
    } else if (mode == SelectMode::Face) {
        for (uint32_t fi = 0; fi < static_cast<uint32_t>(mesh.faces.size()); ++fi) {
            Vec3 fc = mesh.computeFaceCenter(fi);
            Vec2 sp; float d = 0.0f;
            if (projectToScreen(fc, mvp, viewWidth, viewHeight, sp, d) && pointInRect(sp, rMin, rMax)) {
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

    if (cfg.snapVertex || cfg.snapMidpoint) {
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
            if (cfg.snapMidpoint) {
                for (const auto& e : mesh.edges()) {
                    Vec3 mid = world.transformPoint((mesh.vertices[e.v0].pos + mesh.vertices[e.v1].pos) * 0.5f);
                    float dSq = (mid - candidate).lengthSq();
                    if (dSq < bestDistSq) {
                        bestDistSq = dSq;
                        result = mid;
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
