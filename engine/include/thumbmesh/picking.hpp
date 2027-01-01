#pragma once

#include "thumbmesh/scene.hpp"

namespace tmesh {

enum class SelectAction : uint8_t {
    Replace = 0,
    Add = 1,
    Subtract = 2,
    Toggle = 3
};

enum class GizmoHandle : uint8_t {
    None = 0,
    AxisX = 1,
    AxisY = 2,
    AxisZ = 3,
    PlaneXY = 4,
    PlaneXZ = 5,
    PlaneYZ = 6,
    FreeCenter = 7
};

struct PickResult {
    bool hit = false;
    uint32_t objectId = 0;
    SelectMode elementType = SelectMode::Object;
    uint32_t elementIndex = 0; // faceIndex, edgeIndex, or vertexIndex
    float distance = 0.0f;
    float screenDistancePx = 0.0f;
    Vec3 worldHit{};
};

enum class MoveSnap : uint8_t {
    Increment = 0, WorldGrid = 1, Vertex = 2, Midpoint = 3, Edge = 4
};

struct SnapConfig {
    MoveSnap moveSnap = MoveSnap::Increment;
    bool snapEdge = false;
    bool enabled = true;
    bool snapGrid = true;
    bool snapVertex = true;
    bool snapMidpoint = true;
    float gridStep = 0.25f;
    float angleStepDeg = 15.0f;
    float vertexSnapRadius = 0.15f;
};

// Smart magnetic picking with AABB acceleration & front-surface occlusion check.
PickResult pickScene(
    const Scene& scene,
    const Vec2& screenPx,
    float viewWidth,
    float viewHeight,
    const Mat4& viewProj,
    SelectMode mode,
    float thumbRadiusPx = 36.0f,
    bool allowOccluded = false
);

// Box / Marquee selection for Vertex, Edge, Face, or Object mode.
uint32_t pickBoxSelection(
    Scene& scene,
    const Vec2& cornerA,
    const Vec2& cornerB,
    float viewWidth,
    float viewHeight,
    const Mat4& viewProj,
    SelectMode mode,
    SelectAction action = SelectAction::Replace,
    bool allowOccluded = true
);

// 3D Transform Gizmo handle screen-space hit-testing (arrows, planes, rings, center).
GizmoHandle pickGizmoHandle(
    const Vec3& pivotWorld,
    const Vec3& basisX,
    const Vec3& basisY,
    const Vec3& basisZ,
    float gizmoWorldScale,
    int toolMode, // 1=Move, 2=Rotate, 3=Scale
    const Vec2& screenPx,
    float viewWidth,
    float viewHeight,
    const Mat4& viewProj,
    float hitRadiusPx = 28.0f
);

// Smart magnet snapping for interactive transforms.
Vec3 snapPosition(
    const Scene& scene,
    const Vec3& candidate,
    const SnapConfig& cfg,
    uint32_t ignoreObjectId = 0,
    bool* outSnapped = nullptr
);

} // namespace tmesh
