#pragma once
#include <memory>

#include "thumbmesh/mesh.hpp"
#include "thumbmesh/modifiers.hpp"
#include "thumbmesh/ops.hpp"
#include "thumbmesh/primitives.hpp"

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace tmesh {

enum class OriginMode : uint8_t {
    BoundsCenter = 0,
    BottomCenter = 1,
    WorldOrigin = 2,
    SelectionCenter = 3
};

enum class PivotMode : uint8_t {
    MedianPoint = 0,
    ObjectOrigin = 1,
    WorldOrigin = 2,
    Cursor3D = 3
};

enum class TransformOrientation : uint8_t {
    World = 0,
    Local = 1,
    Normal = 2
};

enum class ModalOpType : uint8_t {
    None = 0,
    Move = 1,
    Rotate = 2,
    Scale = 3,
    Extrude = 4,
    Inset = 5,
    Bevel = 6,
    LoopCut = 7,
    Poke = 8
};

struct ImageData {
    std::string mime;
    std::vector<uint8_t> bytes;
};

struct Material {
    uint32_t id = 0;
    std::string name = "Default";
    Vec4 baseColor{0.78f, 0.80f, 0.85f, 1.0f};
    float metallic = 0.08f;
    float roughness = 0.45f;
    std::shared_ptr<const ImageData> baseColorImage;
    Vec3 emissive{0.0f, 0.0f, 0.0f};
};

class PickIndex;

struct SceneObject {
    uint32_t id = 0;
    std::string name = "Object";
    uint32_t parentId = 0; // 0 = root
    Vec3 position{};
    Vec3 rotationDeg{};
    Vec3 scale{1.0f, 1.0f, 1.0f};
    bool visible = true;
    bool locked = false;
    uint32_t defaultMaterialIndex = 0;

    Mesh baseMesh;
    std::vector<Modifier> modifiers;

    mutable std::shared_ptr<const PickIndex> pickIndex;
    mutable uint64_t pickVersion = 0;
    mutable Mesh evaluatedMesh;
    mutable bool evalDirty = true;
    mutable uint64_t evalVersion = 1;
    // Transient resource accounting, never serialized with the model.
    mutable size_t baseTriangles = 0;
    mutable uint64_t countedTopology = 0;
    mutable size_t lastAllowance = 0;
    mutable bool budgetLimited = false;
    mutable uint32_t failedModifierId = 0;
    mutable bool circularDependency = false;

    Mat4 localMatrix() const;
    void markDirty();
};

// Interactive non-drifting modal operation / transform session snapshot.
struct InteractiveSession {
    bool active = false;
    ModalOpType opType = ModalOpType::None;
    uint32_t targetObjectId = 0;
    SelectMode selectMode = SelectMode::Face;
    AxisLock axisLock = AxisLock::Free;
    TransformOrientation orientation = TransformOrientation::World;
    PivotMode pivotMode = PivotMode::MedianPoint;

    // Pre-operation snapshot for instant zero-drift preview & clean cancel
    bool previewValid = false;
    std::vector<uint32_t> affectedVertices;
    Mesh baseSnapshot;
    // Absolute world-space motion of cap vertices after the first extrusion.
    std::vector<ops::ExtrusionPoint> extrusion;
    Mat4 extrusionWorld{};
    uint64_t extrusionVersion = 0;
    Vec3 origObjPos{};
    Vec3 origObjRotDeg{};
    Vec3 origObjScale{1, 1, 1};
    Vec3 pivotLocal{};
    Vec3 pivotWorld{};
    Vec3 basisX{1, 0, 0};
    Vec3 basisY{0, 1, 0};
    Vec3 basisZ{0, 0, 1};
    uint32_t loopCutEdgeIdx = 0;

    // Live parameters for HUD display & scrubbing
    float primaryValue = 0.0f;
    float secondaryValue = 0.0f;
    int intParam = 1;
    bool flagParam = false;
    std::string label;
};

class Scene {
public:
    std::string name = "Untitled Project";
    std::vector<Material> materials;
    std::vector<SceneObject> objects;
    uint32_t activeObjectId = 0;
    SelectMode selectMode = SelectMode::Face;
    PivotMode pivotMode = PivotMode::MedianPoint;
    TransformOrientation transformOrientation = TransformOrientation::World;
    Vec3 cursor3D{0.0f, 0.0f, 0.0f};

    InteractiveSession session;

    Scene();

    void resetWithDefaultCube();
    // Shared scene allowance for modifier evaluation, temporary and GPU buffers.
    size_t evaluationBudgetBytes = 128u*1024*1024;
    void clear();

    SceneObject* findObject(uint32_t id);
    const SceneObject* findObject(uint32_t id) const;
    SceneObject* activeObject();
    const SceneObject* activeObject() const;

    uint32_t addPrimitive(PrimitiveType type, const std::string& customName = "", const Vec3& position = {});
    uint32_t duplicateObject(uint32_t id);
    bool deleteObject(uint32_t id);
    uint32_t mergeObjects(uint32_t primaryId, uint32_t secondaryId);
    uint32_t separateSelectedFaces(uint32_t objectId);

    // Hierarchy, naming, transforms, origin
    bool setParent(uint32_t childId, uint32_t newParentId, bool keepWorldTransform = true);
    bool isAncestorOf(uint32_t potentialAncestorId, uint32_t nodeId) const;
    bool renameObject(uint32_t id, const std::string& newName);
    bool setObjectTransform(uint32_t id, const Vec3& pos, const Vec3& rotDeg, const Vec3& scale);
    bool setOrigin(uint32_t objectId, OriginMode mode);
    bool applyTransforms(uint32_t objectId);

    // Materials
    uint32_t addMaterial(const std::string& name, const Vec4& color, float metallic = 0.0f, float roughness = 0.5f);
    bool deleteMaterial(uint32_t matIdx);
    bool renameMaterial(uint32_t matIdx, const std::string& newName);

    // Modifiers
    uint32_t addModifier(uint32_t objectId, ModifierType type);
    bool removeModifier(uint32_t objectId, uint32_t modId);
    bool reorderModifier(uint32_t objectId, uint32_t modId, int deltaIndex);
    bool applyModifier(uint32_t objectId, uint32_t modId);
    Modifier* findModifier(uint32_t objectId, uint32_t modId);

    // Evaluation & queries
    Mat4 worldMatrix(uint32_t objectId) const;
    const Mesh& ensureEvaluated(uint32_t objectId) const;
    bool validBooleanTarget(uint32_t owner, uint32_t target) const;
    void markObjectAndDependentsDirty(uint32_t objectId, bool transformOnly = false) const;

    Vec3 computeActivePivotWorld() const;
    AABB sceneBounds() const;
    size_t totalTriangles() const;
    size_t totalVertices() const;

    // Interactive zero-drift modal transform & modeling sessions
    bool beginSession(ModalOpType opType, AxisLock axisLock);
    bool updateTransformSession(const Vec3& totalWorldDelta, float totalAngleDeg, float totalScaleFactor, bool snapEnabled, float gridStep, float angleStepDeg);
    bool updateModalOpSession(float primaryValue, float secondaryValue, int intParam, bool flagParam, AxisLock axisLock);
    std::string commitSession();
    bool cancelSession();

    // Assign fresh monotonic IDs after deserialization.
    void syncNextIds();

    uint32_t nextObjectId() const { return nextObjectId_; }
    uint32_t nextModifierId() const { return nextModifierId_; }
    uint32_t nextMaterialId() const { return nextMaterialId_; }

private:
    size_t stackAllowance(const SceneObject& owner) const;
    const Mesh& ensureEvaluatedImpl(uint32_t objectId, std::unordered_set<uint32_t>& evalStack) const;

    uint32_t nextObjectId_ = 1;
    uint32_t nextModifierId_ = 1;
    uint32_t nextMaterialId_ = 1;
};

} // namespace tmesh
