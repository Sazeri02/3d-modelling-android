#pragma once

#include "thumbmesh/mesh.hpp"

#include <cstdint>
#include <vector>

namespace tmesh {

bool trimClosedMesh(Mesh& mesh, Vec3 normal, float offset);

enum class ModifierType : uint8_t {
    Mirror = 0,
    Array = 1,
    Bevel = 2,
    Boolean = 3,
    Subdivision = 4,
    Solidify = 5,
    Deform = 6,
    Wireframe = 7,
    Displace = 8
};

enum class BooleanOp : uint8_t {
    Union = 0,
    Subtract = 1,
    Intersect = 2
};

enum class DeformMode : uint8_t {
    Twist = 0,
    Bend = 1,
    Taper = 2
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
    bool mirrorBisect = true;
    float mirrorMergeThreshold = 0.01f;

    // Array params
    int arrayCount = 3;
    Vec3 arrayOffset{1.4f, 0.0f, 0.0f};
    Vec3 arrayRotationDeg{0.0f, 0.0f, 0.0f};
    Vec3 arrayScale{1.0f, 1.0f, 1.0f};

    // Bevel params
    float bevelWidth = 0.08f;
    int bevelSegments = 2;
    float bevelAngleDeg = 35.0f;
    float bevelProfile = 0.5f;

    // Boolean params
    BooleanOp booleanOp = BooleanOp::Subtract;
    uint32_t booleanTargetObjectId = 0;

    // Subdivision params
    int subdivLevels = 1;

    // Solidify params
    float solidifyThickness = 0.08f;
    float solidifyOffset = -1.0f; // -1 = inward, 0 = centered, +1 = outward
    bool solidifyRim = true;

    // Simple Deform params (Twist / Bend / Taper)
    DeformMode deformMode = DeformMode::Twist;
    int deformAxis = 1; // 0=X, 1=Y, 2=Z
    float deformAngleDeg = 60.0f;
    float deformFactor = 0.5f;

    // Wireframe params
    float wireThickness = 0.04f;
    bool wireReplaceOriginal = true;

    // Procedural Displace params
    float displaceStrength = 0.12f;
    float displaceScale = 2.4f;
    int displaceSeed = 1;
};

// Apply a single modifier to a mesh copy (optional target mesh in local space for Boolean).
Mesh evaluateModifier(const Mesh& input, const Modifier& mod, const Mesh* booleanTargetLocal = nullptr);

// Balanced CSG BSP boolean on closed/manifold meshes with AABB early-out.
Mesh computeBooleanCSG(const Mesh& a, const Mesh& b, BooleanOp op);

// Individual modifier evaluators
Mesh applyMirrorModifier(const Mesh& input, bool mx, bool my, bool mz, bool clip, float mergeThreshold, bool bisect = true);
Mesh applyArrayModifier(const Mesh& input, int count, const Vec3& offset, const Vec3& rotDeg, const Vec3& stepScale = {1, 1, 1});
Mesh applySolidifyModifier(const Mesh& input, float thickness, float offset = -1.0f, bool fillRim = true);
Mesh applyDeformModifier(const Mesh& input, DeformMode mode, int axis, float angleDeg, float factor);
Mesh applyWireframeModifier(const Mesh& input, float thickness);
Mesh applyDisplaceModifier(const Mesh& input, float strength, float scale, int seed);

} // namespace tmesh
