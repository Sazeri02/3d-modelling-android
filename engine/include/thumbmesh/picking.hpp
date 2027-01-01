#pragma once

#include "thumbmesh/scene.hpp"

namespace tmesh {

struct PickResult {
    bool hit = false;
    uint32_t objectId = 0;
    SelectMode elementType = SelectMode::Object;
    uint32_t elementIndex = 0; // faceIndex, edgeIndex, or vertexIndex
    float distance = 0.0f;
    float screenDistancePx = 0.0f;
    Vec3 worldHit{};
};

struct SnapConfig {
    bool enabled = true;
    bool snapGrid = true;
    bool snapVertex = true;
    bool snapMidpoint = true;
    float gridStep = 0.25f;
    float angleStepDeg = 15.0f;
    float vertexSnapRadius = 0.15f;
};

// Smart magnetic picking: checks screen-space enlarged thumb hit radii first
// (vertex > edge > face depending on mode), with ray-cast verification for faces.
PickResult pickScene(
    const Scene& scene,
    const Vec2& screenPx,
    float viewWidth,
    float viewHeight,
    const Mat4& viewProj,
    SelectMode mode,
    float thumbRadiusPx = 36.0f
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
