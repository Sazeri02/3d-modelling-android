#pragma once

#include "thumbmesh/mesh.hpp"
#include "thumbmesh/modifiers.hpp"
#include "thumbmesh/primitives.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace tmesh {

struct Material {
    uint32_t id = 0;
    std::string name = "Default";
    Vec4 baseColor{0.78f, 0.80f, 0.85f, 1.0f};
    float metallic = 0.08f;
    float roughness = 0.45f;
};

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

    mutable Mesh evaluatedMesh;
    mutable bool evalDirty = true;

    Mat4 localMatrix() const;
    void markDirty();
};

class Scene {
public:
    std::string name = "Untitled Project";
    std::vector<Material> materials;
    std::vector<SceneObject> objects;
    uint32_t activeObjectId = 0;
    SelectMode selectMode = SelectMode::Face;

    Scene();

    void resetWithDefaultCube();
    void clear();

    SceneObject* findObject(uint32_t id);
    const SceneObject* findObject(uint32_t id) const;
    SceneObject* activeObject();
    const SceneObject* activeObject() const;

    uint32_t addPrimitive(PrimitiveType type, const std::string& customName = "", const Vec3& position = {});
    uint32_t duplicateObject(uint32_t id);
    bool deleteObject(uint32_t id);
    uint32_t mergeObjects(uint32_t primaryId, uint32_t secondaryId);

    uint32_t addMaterial(const std::string& name, const Vec4& color, float metallic = 0.0f, float roughness = 0.5f);

    uint32_t addModifier(uint32_t objectId, ModifierType type);
    bool removeModifier(uint32_t objectId, uint32_t modId);
    bool applyModifier(uint32_t objectId, uint32_t modId);
    Modifier* findModifier(uint32_t objectId, uint32_t modId);

    Mat4 worldMatrix(uint32_t objectId) const;
    const Mesh& ensureEvaluated(uint32_t objectId) const;
    void markObjectAndDependentsDirty(uint32_t objectId) const;

    size_t totalTriangles() const;
    size_t totalVertices() const;

    // Assign fresh monotonic IDs after deserialization.
    void syncNextIds();

    uint32_t nextObjectId() const { return nextObjectId_; }
    uint32_t nextModifierId() const { return nextModifierId_; }
    uint32_t nextMaterialId() const { return nextMaterialId_; }

private:
    uint32_t nextObjectId_ = 1;
    uint32_t nextModifierId_ = 1;
    uint32_t nextMaterialId_ = 1;
};

} // namespace tmesh
