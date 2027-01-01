#pragma once

#include "thumbmesh/mesh.hpp"

#include <cstdint>
#include <vector>

namespace tmesh {

enum class ModifierType : uint8_t {
    Mirror = 0,
    Array = 1,
    Bevel = 2,
    Boolean = 3,
    Subdivision = 4
};

enum class BooleanOp : uint8_t {
    Union = 0,
    Subtract = 1,
    Intersect = 2
};

struct Modifier {
    uint32_t id = 0;
    ModifierType type = ModifierType::Mirror;
    bool enabled = true;

    // Mirror params
    bool mirrorX = true;
    bool mirrorY = false;
    bool mirrorZ = false;
    bool mirrorClip = true;
    float mirrorMergeThreshold = 0.01f;

    // Array params
    int arrayCount = 3;
    Vec3 arrayOffset{1.4f, 0.0f, 0.0f};
    Vec3 arrayRotationDeg{0.0f, 0.0f, 0.0f};

    // Bevel params
    float bevelWidth = 0.08f;
    int bevelSegments = 2;
    float bevelAngleDeg = 35.0f;

    // Boolean params
    BooleanOp booleanOp = BooleanOp::Subtract;
    uint32_t booleanTargetObjectId = 0;

    // Subdivision params
    int subdivLevels = 1;
};

// Apply a single modifier to a mesh copy (optional target mesh in local space for Boolean).
Mesh evaluateModifier(const Mesh& input, const Modifier& mod, const Mesh* booleanTargetLocal = nullptr);

// Real CSG BSP boolean on closed/manifold triangle meshes.
Mesh computeBooleanCSG(const Mesh& a, const Mesh& b, BooleanOp op);

// Apply Mirror directly.
Mesh applyMirrorModifier(const Mesh& input, bool mx, bool my, bool mz, bool clip, float mergeThreshold);

// Apply Array directly.
Mesh applyArrayModifier(const Mesh& input, int count, const Vec3& offset, const Vec3& rotDeg);

} // namespace tmesh
