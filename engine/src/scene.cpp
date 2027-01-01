#include "thumbmesh/scene.hpp"

#include <algorithm>
#include <unordered_set>

namespace tmesh {

Mat4 SceneObject::localMatrix() const {
    return Mat4::trs(position, Quat::fromEulerDegrees(rotationDeg), scale);
}

void SceneObject::markDirty() {
    evalDirty = true;
}

Scene::Scene() {
    resetWithDefaultCube();
}

void Scene::clear() {
    objects.clear();
    materials.clear();
    activeObjectId = 0;
    nextObjectId_ = 1;
    nextModifierId_ = 1;
    nextMaterialId_ = 1;
}

void Scene::resetWithDefaultCube() {
    clear();
    addMaterial("Studio Clay", {0.78f, 0.81f, 0.86f, 1.0f}, 0.08f, 0.45f);
    addMaterial("Graphite", {0.22f, 0.24f, 0.28f, 1.0f}, 0.65f, 0.35f);
    addMaterial("Accent Cyan", {0.20f, 0.72f, 0.90f, 1.0f}, 0.20f, 0.30f);
    addMaterial("Warm Brass", {0.86f, 0.65f, 0.28f, 1.0f}, 0.90f, 0.25f);
    addMaterial("Coral", {0.88f, 0.36f, 0.32f, 1.0f}, 0.05f, 0.50f);

    uint32_t cubeId = addPrimitive(PrimitiveType::Cube, "Hero Cube", {0.0f, 0.5f, 0.0f});
    activeObjectId = cubeId;
    if (auto* obj = activeObject()) {
        // Select top face by default so users can immediately try Extrude/Inset/Bevel!
        if (obj->baseMesh.faces.size() >= 5) {
            obj->baseMesh.faces[4].selected = true;
        }
    }
}

SceneObject* Scene::findObject(uint32_t id) {
    for (auto& o : objects) if (o.id == id) return &o;
    return nullptr;
}

const SceneObject* Scene::findObject(uint32_t id) const {
    for (const auto& o : objects) if (o.id == id) return &o;
    return nullptr;
}

SceneObject* Scene::activeObject() {
    return findObject(activeObjectId);
}

const SceneObject* Scene::activeObject() const {
    return findObject(activeObjectId);
}

uint32_t Scene::addPrimitive(PrimitiveType type, const std::string& customName, const Vec3& position) {
    SceneObject obj;
    obj.id = nextObjectId_++;
    if (!customName.empty()) {
        obj.name = customName;
    } else {
        const char* label = "Mesh";
        switch (type) {
            case PrimitiveType::Cube: label = "Cube"; break;
            case PrimitiveType::Plane: label = "Plane"; break;
            case PrimitiveType::Sphere: label = "Sphere"; break;
            case PrimitiveType::Cylinder: label = "Cylinder"; break;
            case PrimitiveType::Cone: label = "Cone"; break;
            case PrimitiveType::Torus: label = "Torus"; break;
            case PrimitiveType::Prism: label = "Prism"; break;
        }
        obj.name = std::string(label) + " " + std::to_string(obj.id);
    }
    obj.position = position;
    obj.defaultMaterialIndex = 0;
    obj.baseMesh = makePrimitive(type);
    for (auto& f : obj.baseMesh.faces) f.materialIndex = 0;
    obj.evalDirty = true;

    objects.push_back(std::move(obj));
    activeObjectId = objects.back().id;
    return activeObjectId;
}

uint32_t Scene::duplicateObject(uint32_t id) {
    const SceneObject* src = findObject(id);
    if (!src) return 0;

    SceneObject copy = *src;
    copy.id = nextObjectId_++;
    copy.name = src->name + " Copy";
    copy.position += Vec3{0.6f, 0.0f, 0.0f};
    for (auto& m : copy.modifiers) m.id = nextModifierId_++;
    copy.evalDirty = true;

    objects.push_back(std::move(copy));
    activeObjectId = objects.back().id;
    return activeObjectId;
}

bool Scene::deleteObject(uint32_t id) {
    auto it = std::find_if(objects.begin(), objects.end(), [&](const SceneObject& o) { return o.id == id; });
    if (it == objects.end()) return false;

    uint32_t deletedParent = it->parentId;
    objects.erase(it);

    for (auto& o : objects) {
        if (o.parentId == id) o.parentId = deletedParent;
        for (auto& m : o.modifiers) {
            if (m.booleanTargetObjectId == id) {
                m.booleanTargetObjectId = 0;
                o.evalDirty = true;
            }
        }
    }

    if (activeObjectId == id) {
        activeObjectId = objects.empty() ? 0 : objects.back().id;
    }
    return true;
}

uint32_t Scene::mergeObjects(uint32_t primaryId, uint32_t secondaryId) {
    if (primaryId == secondaryId) return 0;
    SceneObject* a = findObject(primaryId);
    const SceneObject* b = findObject(secondaryId);
    if (!a || !b) return 0;

    Mesh evalA = ensureEvaluated(primaryId);
    Mesh evalB = ensureEvaluated(secondaryId);

    Mat4 invA = worldMatrix(primaryId).inverse();
    Mat4 relB = invA * worldMatrix(secondaryId);

    evalA.append(evalB, relB, 0);
    a->baseMesh = std::move(evalA);
    a->modifiers.clear();
    a->evalDirty = true;

    deleteObject(secondaryId);
    activeObjectId = primaryId;
    return primaryId;
}

uint32_t Scene::addMaterial(const std::string& matName, const Vec4& color, float metallic, float roughness) {
    Material m;
    m.id = nextMaterialId_++;
    m.name = matName;
    m.baseColor = color;
    m.metallic = std::clamp(metallic, 0.0f, 1.0f);
    m.roughness = std::clamp(roughness, 0.04f, 1.0f);
    materials.push_back(std::move(m));
    return static_cast<uint32_t>(materials.size() - 1);
}

uint32_t Scene::addModifier(uint32_t objectId, ModifierType type) {
    SceneObject* obj = findObject(objectId);
    if (!obj) return 0;

    Modifier mod;
    mod.id = nextModifierId_++;
    mod.type = type;
    mod.enabled = true;
    if (type == ModifierType::Boolean) {
        // Default target to another object if available.
        for (const auto& o : objects) {
            if (o.id != objectId) {
                mod.booleanTargetObjectId = o.id;
                break;
            }
        }
    }
    obj->modifiers.push_back(mod);
    markObjectAndDependentsDirty(objectId);
    return mod.id;
}

bool Scene::removeModifier(uint32_t objectId, uint32_t modId) {
    SceneObject* obj = findObject(objectId);
    if (!obj) return false;
    auto old = obj->modifiers.size();
    obj->modifiers.erase(
        std::remove_if(obj->modifiers.begin(), obj->modifiers.end(), [&](const Modifier& m) { return m.id == modId; }),
        obj->modifiers.end()
    );
    if (obj->modifiers.size() != old) {
        markObjectAndDependentsDirty(objectId);
        return true;
    }
    return false;
}

bool Scene::applyModifier(uint32_t objectId, uint32_t modId) {
    SceneObject* obj = findObject(objectId);
    if (!obj) return false;

    auto it = std::find_if(obj->modifiers.begin(), obj->modifiers.end(), [&](const Modifier& m) { return m.id == modId; });
    if (it == obj->modifiers.end()) return false;

    Modifier mod = *it;
    Mesh targetLocal;
    const Mesh* targetPtr = nullptr;
    if (mod.type == ModifierType::Boolean && mod.booleanTargetObjectId != 0 && mod.booleanTargetObjectId != objectId) {
        if (findObject(mod.booleanTargetObjectId)) {
            targetLocal = ensureEvaluated(mod.booleanTargetObjectId);
            Mat4 toLocal = worldMatrix(objectId).inverse() * worldMatrix(mod.booleanTargetObjectId);
            for (auto& v : targetLocal.vertices) v.pos = toLocal.transformPoint(v.pos);
            targetLocal.recomputeNormals();
            targetPtr = &targetLocal;
        }
    }

    obj->baseMesh = evaluateModifier(obj->baseMesh, mod, targetPtr);
    obj->modifiers.erase(it);
    markObjectAndDependentsDirty(objectId);
    return true;
}

Modifier* Scene::findModifier(uint32_t objectId, uint32_t modId) {
    SceneObject* obj = findObject(objectId);
    if (!obj) return nullptr;
    for (auto& m : obj->modifiers) if (m.id == modId) return &m;
    return nullptr;
}

Mat4 Scene::worldMatrix(uint32_t objectId) const {
    Mat4 result = Mat4::identity();
    uint32_t cur = objectId;
    int guard = 32;
    while (cur != 0 && guard-- > 0) {
        const SceneObject* obj = findObject(cur);
        if (!obj) break;
        result = obj->localMatrix() * result;
        cur = obj->parentId;
    }
    return result;
}

const Mesh& Scene::ensureEvaluated(uint32_t objectId) const {
    static Mesh empty;
    const SceneObject* obj = findObject(objectId);
    if (!obj) return empty;
    if (!obj->evalDirty) return obj->evaluatedMesh;

    Mesh current = obj->baseMesh;
    for (const auto& mod : obj->modifiers) {
        if (!mod.enabled) continue;
        Mesh targetLocal;
        const Mesh* targetPtr = nullptr;
        if (mod.type == ModifierType::Boolean && mod.booleanTargetObjectId != 0 && mod.booleanTargetObjectId != objectId) {
            if (findObject(mod.booleanTargetObjectId)) {
                Mesh rawTarget = ensureEvaluated(mod.booleanTargetObjectId);
                Mat4 toLocal = worldMatrix(objectId).inverse() * worldMatrix(mod.booleanTargetObjectId);
                for (auto& v : rawTarget.vertices) v.pos = toLocal.transformPoint(v.pos);
                rawTarget.recomputeNormals();
                targetLocal = std::move(rawTarget);
                targetPtr = &targetLocal;
            }
        }
        current = evaluateModifier(current, mod, targetPtr);
    }
    current.recomputeNormals();
    obj->evaluatedMesh = std::move(current);
    obj->evalDirty = false;
    return obj->evaluatedMesh;
}

void Scene::markObjectAndDependentsDirty(uint32_t objectId) const {
    if (const SceneObject* obj = findObject(objectId)) {
        obj->evalDirty = true;
    }
    for (const auto& o : objects) {
        for (const auto& m : o.modifiers) {
            if (m.type == ModifierType::Boolean && m.booleanTargetObjectId == objectId) {
                o.evalDirty = true;
            }
        }
    }
}

size_t Scene::totalTriangles() const {
    size_t total = 0;
    for (const auto& o : objects) {
        if (!o.visible) continue;
        total += ensureEvaluated(o.id).triangleCount();
    }
    return total;
}

size_t Scene::totalVertices() const {
    size_t total = 0;
    for (const auto& o : objects) {
        if (!o.visible) continue;
        total += ensureEvaluated(o.id).vertices.size();
    }
    return total;
}

void Scene::syncNextIds() {
    uint32_t maxObj = 0, maxMod = 0, maxMat = 0;
    for (const auto& m : materials) maxMat = std::max(maxMat, m.id);
    for (const auto& o : objects) {
        maxObj = std::max(maxObj, o.id);
        for (const auto& mod : o.modifiers) maxMod = std::max(maxMod, mod.id);
    }
    nextObjectId_ = maxObj + 1;
    nextModifierId_ = maxMod + 1;
    nextMaterialId_ = maxMat + 1;
}

} // namespace tmesh
