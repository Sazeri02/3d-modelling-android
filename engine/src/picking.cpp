#include "thumbmesh/picking.hpp"

#include <algorithm>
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

} // namespace

PickResult pickScene(
    const Scene& scene,
    const Vec2& screenPx,
    float viewWidth,
    float viewHeight,
    const Mat4& viewProj,
    SelectMode mode,
    float thumbRadiusPx
) {
    PickResult best;
    Mat4 vpInv = viewProj.inverse();
    Ray ray = unprojectRay(screenPx, viewWidth, viewHeight, vpInv);

    // 1. In Vertex or Edge edit mode on the active object, prefer magnetic screen-space picking.
    if (mode == SelectMode::Vertex || mode == SelectMode::Edge) {
        if (const SceneObject* active = scene.activeObject()) {
            if (active->visible && !active->locked) {
                Mat4 world = scene.worldMatrix(active->id);
                Mat4 mvp = viewProj * world;
                const Mesh& mesh = active->baseMesh;

                if (mode == SelectMode::Vertex) {
                    float bestScreenDist = thumbRadiusPx;
                    float bestDepth = std::numeric_limits<float>::max();
                    for (uint32_t i = 0; i < static_cast<uint32_t>(mesh.vertices.size()); ++i) {
                        Vec2 sp; float depth = 0.0f;
                        if (!projectToScreen(mesh.vertices[i].pos, mvp, viewWidth, viewHeight, sp, depth)) continue;
                        float d = (sp - screenPx).length();
                        if (d <= thumbRadiusPx && (d < bestScreenDist - 2.0f || (std::fabs(d - bestScreenDist) <= 2.0f && depth < bestDepth))) {
                            bestScreenDist = d;
                            bestDepth = depth;
                            best.hit = true;
                            best.objectId = active->id;
                            best.elementType = SelectMode::Vertex;
                            best.elementIndex = i;
                            best.screenDistancePx = d;
                            best.distance = depth;
                            best.worldHit = world.transformPoint(mesh.vertices[i].pos);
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
                        float midDepth = (d0 + d1) * 0.5f;
                        if (sd <= thumbRadiusPx && (sd < bestScreenDist - 2.0f || (std::fabs(sd - bestScreenDist) <= 2.0f && midDepth < bestDepth))) {
                            bestScreenDist = sd;
                            bestDepth = midDepth;
                            best.hit = true;
                            best.objectId = active->id;
                            best.elementType = SelectMode::Edge;
                            best.elementIndex = i;
                            best.screenDistancePx = sd;
                            best.distance = midDepth;
                            Vec3 mid = (mesh.vertices[edges[i].v0].pos + mesh.vertices[edges[i].v1].pos) * 0.5f;
                            best.worldHit = world.transformPoint(mid);
                        }
                    }
                    if (best.hit) return best;
                }
            }
        }
    }

    // 2. Ray-triangle picking across faces (in Face mode restrict to active object first, then others).
    float bestT = std::numeric_limits<float>::max();

    auto testObject = [&](const SceneObject& obj, const Mesh& mesh, SelectMode reportType) {
        if (!obj.visible || obj.locked) return;
        Mat4 world = scene.worldMatrix(obj.id);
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
                    best.elementIndex = tri.faceIndex;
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
