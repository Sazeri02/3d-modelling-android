#include "thumbmesh/scene.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace tmesh {

Mat4 SceneObject::localMatrix() const {
    return Mat4::trs(position, Quat::fromEulerDegrees(rotationDeg), scale);
}

void SceneObject::markDirty() {
    evalDirty = true;
    ++evalVersion;
}

Scene::Scene() {
    resetWithDefaultCube();
}

void Scene::clear() {
    session = InteractiveSession{};
    objects.clear();
    materials.clear();
    activeObjectId = 0;
    cursor3D = {0, 0, 0};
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
            case PrimitiveType::IcoSphere: label = "IcoSphere"; break;
            case PrimitiveType::Capsule: label = "Capsule"; break;
            case PrimitiveType::Pyramid: label = "Pyramid"; break;
            case PrimitiveType::Tube: label = "Tube"; break;
        }
        obj.name = std::string(label) + " " + std::to_string(obj.id);
    }
    obj.position = position;
    obj.defaultMaterialIndex = 0;
    obj.baseMesh = makePrimitive(type);
    for (auto& f : obj.baseMesh.faces) f.materialIndex = 0;
    obj.markDirty();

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
    copy.markDirty();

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
                o.markDirty();
            }
        }
    }

    if (activeObjectId == id) {
        activeObjectId = objects.empty() ? 0 : objects.back().id;
    }
    if (session.active && session.targetObjectId == id) {
        session = InteractiveSession{};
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
    a->markDirty();

    deleteObject(secondaryId);
    activeObjectId = primaryId;
    return primaryId;
}

uint32_t Scene::separateSelectedFaces(uint32_t objectId) {
    SceneObject* src = findObject(objectId);
    if (!src || src->locked) return 0;

    size_t selCount = src->baseMesh.selectedFaceCount();
    if (selCount == 0 || selCount == src->baseMesh.faces.size()) return 0;

    Mesh separated;
    separated.smoothShading = src->baseMesh.smoothShading;
    separated.autoSmoothAngleDeg = src->baseMesh.autoSmoothAngleDeg;

    std::unordered_map<uint32_t, uint32_t> vMap;
    for (const auto& f : src->baseMesh.faces) {
        if (!f.selected) continue;
        std::vector<uint32_t> nv;
        nv.reserve(f.verts.size());
        for (uint32_t vi : f.verts) {
            auto it = vMap.find(vi);
            if (it == vMap.end()) {
                uint32_t idx = separated.addVertex(src->baseMesh.vertices[vi].pos, false, src->baseMesh.vertices[vi].uv);
                vMap.emplace(vi, idx);
                nv.push_back(idx);
            } else {
                nv.push_back(it->second);
            }
        }
        uint32_t nfi = separated.addFace(nv, f.materialIndex, false);
        separated.faces[nfi].smooth = f.smooth;
    }
    separated.recomputeNormals();

    // Remove separated faces from source
    src->baseMesh.faces.erase(
        std::remove_if(src->baseMesh.faces.begin(), src->baseMesh.faces.end(), [](const Face& f) { return f.selected; }),
        src->baseMesh.faces.end()
    );
    src->baseMesh.compact();
    markObjectAndDependentsDirty(objectId);

    SceneObject child;
    child.id = nextObjectId_++;
    child.name = src->name + " Part";
    child.parentId = src->parentId;
    child.position = src->position;
    child.rotationDeg = src->rotationDeg;
    child.scale = src->scale;
    child.defaultMaterialIndex = src->defaultMaterialIndex;
    child.baseMesh = std::move(separated);
    child.markDirty();

    objects.push_back(std::move(child));
    activeObjectId = objects.back().id;
    return activeObjectId;
}

bool Scene::isAncestorOf(uint32_t potentialAncestorId, uint32_t nodeId) const {
    if (potentialAncestorId == 0 || nodeId == 0) return false;
    uint32_t cur = nodeId;
    int guard = 64;
    while (cur != 0 && guard-- > 0) {
        if (cur == potentialAncestorId) return true;
        const SceneObject* o = findObject(cur);
        if (!o) break;
        cur = o->parentId;
    }
    return false;
}

bool Scene::setParent(uint32_t childId, uint32_t newParentId, bool keepWorldTransform) {
    SceneObject* child = findObject(childId);
    if (!child) return false;
    if (newParentId == childId) return false;
    if (newParentId != 0) {
        if (!findObject(newParentId)) return false;
        // Prevent cycles: child cannot become parent of its own ancestor!
        if (isAncestorOf(childId, newParentId)) return false;
    }

    Mat4 oldWorld = worldMatrix(childId);
    child->parentId = newParentId;
    if (keepWorldTransform) {
        Mat4 parentWorld = (newParentId != 0) ? worldMatrix(newParentId) : Mat4::identity();
        Mat4 newLocal = parentWorld.inverse() * oldWorld;
        Vec3 t, s;
        Quat r;
        newLocal.decomposeTRS(t, r, s);
        child->position = t;
        child->rotationDeg = r.toEulerDegrees();
        child->scale = s;
    }
    markObjectAndDependentsDirty(childId);
    return true;
}

bool Scene::renameObject(uint32_t id, const std::string& newName) {
    SceneObject* o = findObject(id);
    if (!o || newName.empty()) return false;
    o->name = newName;
    return true;
}

bool Scene::setObjectTransform(uint32_t id, const Vec3& pos, const Vec3& rotDeg, const Vec3& scale) {
    SceneObject* o = findObject(id);
    if (!o || o->locked) return false;
    if (!pos.isFinite() || !rotDeg.isFinite() || !scale.isFinite()) return false;
    o->position = pos;
    o->rotationDeg = rotDeg;
    o->scale = {
        std::fabs(scale.x) < 1e-3f ? 0.01f : scale.x,
        std::fabs(scale.y) < 1e-3f ? 0.01f : scale.y,
        std::fabs(scale.z) < 1e-3f ? 0.01f : scale.z
    };
    markObjectAndDependentsDirty(id);
    return true;
}

bool Scene::setOrigin(uint32_t objectId, OriginMode mode) {
    SceneObject* o = findObject(objectId);
    if (!o || o->locked || o->baseMesh.vertices.empty()) return false;

    AABB box = o->baseMesh.bounds();
    Vec3 localOffset{};
    switch (mode) {
        case OriginMode::BoundsCenter:
            localOffset = box.center();
            break;
        case OriginMode::BottomCenter:
            localOffset = {box.center().x, box.min.y, box.center().z};
            break;
        case OriginMode::WorldOrigin: {
            Mat4 invW = worldMatrix(objectId).inverse();
            localOffset = invW.transformPoint({0.0f, 0.0f, 0.0f});
            break;
        }
        case OriginMode::SelectionCenter:
            localOffset = o->baseMesh.selectionCentroid(selectMode);
            break;
    }

    for (auto& v : o->baseMesh.vertices) v.pos -= localOffset;
    o->baseMesh.recomputeNormals();

    // Compensate object position in parent space so world vertices stay completely stationary!
    Mat4 rotScale = Mat4::fromQuat(Quat::fromEulerDegrees(o->rotationDeg)) * Mat4::scale(o->scale);
    o->position += rotScale.transformVector(localOffset);
    markObjectAndDependentsDirty(objectId);
    return true;
}

bool Scene::applyTransforms(uint32_t objectId) {
    SceneObject* o = findObject(objectId);
    if (!o || o->locked) return false;

    Mat4 bake = Mat4::fromQuat(Quat::fromEulerDegrees(o->rotationDeg)) * Mat4::scale(o->scale);
    bool flipWinding = (bake.determinant3x3() < 0.0f);
    for (auto& v : o->baseMesh.vertices) {
        v.pos = bake.transformPoint(v.pos);
    }
    if (flipWinding) {
        for (auto& f : o->baseMesh.faces) {
            std::reverse(f.verts.begin(), f.verts.end());
        }
        o->baseMesh.markTopologyDirty();
    }
    o->baseMesh.recomputeNormals();
    o->rotationDeg = {0.0f, 0.0f, 0.0f};
    o->scale = {1.0f, 1.0f, 1.0f};
    markObjectAndDependentsDirty(objectId);
    return true;
}

uint32_t Scene::addMaterial(const std::string& matName, const Vec4& color, float metallic, float roughness) {
    Material m;
    m.id = nextMaterialId_++;
    m.name = matName.empty() ? ("Material " + std::to_string(m.id)) : matName;
    m.baseColor = color;
    m.metallic = std::clamp(metallic, 0.0f, 1.0f);
    m.roughness = std::clamp(roughness, 0.04f, 1.0f);
    materials.push_back(std::move(m));
    return static_cast<uint32_t>(materials.size() - 1);
}

bool Scene::deleteMaterial(uint32_t matIdx) {
    if (materials.size() <= 1 || matIdx >= materials.size()) return false;
    materials.erase(materials.begin() + static_cast<ptrdiff_t>(matIdx));
    for (auto& o : objects) {
        for (auto& f : o.baseMesh.faces) {
            if (f.materialIndex == matIdx) f.materialIndex = 0;
            else if (f.materialIndex > matIdx) --f.materialIndex;
        }
        if (o.defaultMaterialIndex == matIdx) o.defaultMaterialIndex = 0;
        else if (o.defaultMaterialIndex > matIdx) --o.defaultMaterialIndex;
        o.markDirty();
    }
    return true;
}

bool Scene::renameMaterial(uint32_t matIdx, const std::string& newName) {
    if (matIdx >= materials.size() || newName.empty()) return false;
    materials[matIdx].name = newName;
    return true;
}

uint32_t Scene::addModifier(uint32_t objectId, ModifierType type) {
    SceneObject* obj = findObject(objectId);
    if (!obj) return 0;

    Modifier mod;
    mod.id = nextModifierId_++;
    mod.type = type;
    mod.enabled = true;
    if (type == ModifierType::Boolean) {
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

bool Scene::reorderModifier(uint32_t objectId, uint32_t modId, int deltaIndex) {
    SceneObject* obj = findObject(objectId);
    if (!obj || deltaIndex == 0) return false;
    auto it = std::find_if(obj->modifiers.begin(), obj->modifiers.end(), [&](const Modifier& m) { return m.id == modId; });
    if (it == obj->modifiers.end()) return false;

    int cur = static_cast<int>(std::distance(obj->modifiers.begin(), it));
    int target = std::clamp(cur + deltaIndex, 0, static_cast<int>(obj->modifiers.size()) - 1);
    if (cur == target) return false;

    Modifier moved = *it;
    obj->modifiers.erase(it);
    obj->modifiers.insert(obj->modifiers.begin() + target, moved);
    markObjectAndDependentsDirty(objectId);
    return true;
}

bool Scene::applyModifier(uint32_t objectId, uint32_t modId) {
    SceneObject* obj = findObject(objectId);
    if (!obj) return false;

    auto it = std::find_if(obj->modifiers.begin(), obj->modifiers.end(), [&](const Modifier& m) { return m.id == modId; });
    if (it == obj->modifiers.end()) return false;

    size_t applyIdx = static_cast<size_t>(std::distance(obj->modifiers.begin(), it));

    // Evaluate all enabled modifiers in exact stack order up through applyIdx so the baked mesh matches the viewport!
    Mesh current = obj->baseMesh;
    std::unordered_set<uint32_t> evalStack{objectId};
    for (size_t i = 0; i <= applyIdx; ++i) {
        const auto& mod = obj->modifiers[i];
        if (!mod.enabled) continue;
        Mesh targetLocal;
        const Mesh* targetPtr = nullptr;
        if (mod.type == ModifierType::Boolean && mod.booleanTargetObjectId != 0 && mod.booleanTargetObjectId != objectId) {
            if (findObject(mod.booleanTargetObjectId) && !evalStack.count(mod.booleanTargetObjectId)) {
                targetLocal = ensureEvaluatedImpl(mod.booleanTargetObjectId, evalStack);
                Mat4 toLocal = worldMatrix(objectId).inverse() * worldMatrix(mod.booleanTargetObjectId);
                bool flipW = (toLocal.determinant3x3() < 0.0f);
                for (auto& v : targetLocal.vertices) v.pos = toLocal.transformPoint(v.pos);
                if (flipW) {
                    for (auto& f : targetLocal.faces) std::reverse(f.verts.begin(), f.verts.end());
                    targetLocal.markTopologyDirty();
                }
                targetLocal.recomputeNormals();
                targetPtr = &targetLocal;
            }
        }
        current = evaluateModifier(current, mod, targetPtr);
    }

    obj->baseMesh = std::move(current);
    obj->baseMesh.recomputeNormals();
    obj->modifiers.erase(obj->modifiers.begin(), obj->modifiers.begin() + static_cast<ptrdiff_t>(applyIdx + 1));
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
    int guard = 64;
    std::unordered_set<uint32_t> seen;
    while (cur != 0 && guard-- > 0 && !seen.count(cur)) {
        seen.insert(cur);
        const SceneObject* obj = findObject(cur);
        if (!obj) break;
        result = obj->localMatrix() * result;
        cur = obj->parentId;
    }
    return result;
}

const Mesh& Scene::ensureEvaluated(uint32_t objectId) const {
    std::unordered_set<uint32_t> evalStack;
    return ensureEvaluatedImpl(objectId, evalStack);
}

const Mesh& Scene::ensureEvaluatedImpl(uint32_t objectId, std::unordered_set<uint32_t>& evalStack) const {
    static Mesh empty;
    const SceneObject* obj = findObject(objectId);
    if (!obj) return empty;
    if (!obj->evalDirty) return obj->evaluatedMesh;
    if (evalStack.count(objectId)) {
        // Circular Boolean dependency guard: return base mesh cleanly instead of crashing!
        return obj->baseMesh;
    }
    evalStack.insert(objectId);

    Mesh current = obj->baseMesh;
    current.tagSourceFaces();

    for (const auto& mod : obj->modifiers) {
        if (!mod.enabled) continue;
        Mesh targetLocal;
        const Mesh* targetPtr = nullptr;
        if (mod.type == ModifierType::Boolean && mod.booleanTargetObjectId != 0 && mod.booleanTargetObjectId != objectId) {
            if (findObject(mod.booleanTargetObjectId) && !evalStack.count(mod.booleanTargetObjectId)) {
                Mesh rawTarget = ensureEvaluatedImpl(mod.booleanTargetObjectId, evalStack);
                Mat4 toLocal = worldMatrix(objectId).inverse() * worldMatrix(mod.booleanTargetObjectId);
                bool flipW = (toLocal.determinant3x3() < 0.0f);
                for (auto& v : rawTarget.vertices) v.pos = toLocal.transformPoint(v.pos);
                if (flipW) {
                    for (auto& f : rawTarget.faces) std::reverse(f.verts.begin(), f.verts.end());
                    rawTarget.markTopologyDirty();
                }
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
    ++obj->evalVersion;
    evalStack.erase(objectId);
    return obj->evaluatedMesh;
}

void Scene::markObjectAndDependentsDirty(uint32_t objectId) const {
    if (const SceneObject* obj = findObject(objectId)) {
        obj->evalDirty = true;
        ++obj->evalVersion;
    }
    // Propagate to Boolean targets AND child objects in scene hierarchy
    for (const auto& o : objects) {
        bool dirty = false;
        if (o.parentId == objectId) dirty = true;
        for (const auto& m : o.modifiers) {
            if (m.type == ModifierType::Boolean && m.booleanTargetObjectId == objectId) {
                dirty = true;
                break;
            }
        }
        if (dirty) {
            o.evalDirty = true;
            ++o.evalVersion;
        }
    }
}

Vec3 Scene::computeActivePivotWorld() const {
    const SceneObject* active = activeObject();
    if (!active) return cursor3D;
    if (pivotMode == PivotMode::WorldOrigin) return {0.0f, 0.0f, 0.0f};
    if (pivotMode == PivotMode::Cursor3D) return cursor3D;

    Mat4 w = worldMatrix(active->id);
    if (pivotMode == PivotMode::ObjectOrigin || selectMode == SelectMode::Object) {
        return w.transformPoint({0.0f, 0.0f, 0.0f});
    }
    return w.transformPoint(active->baseMesh.selectionCentroid(selectMode));
}

AABB Scene::sceneBounds() const {
    AABB total;
    for (const auto& o : objects) {
        if (!o.visible) continue;
        AABB b = ensureEvaluated(o.id).bounds();
        if (b.valid()) total.expand(b.transformed(worldMatrix(o.id)));
    }
    return total;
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

// --- Zero-Drift Interactive Modal Transform & Modeling Sessions ---

bool Scene::beginSession(ModalOpType opType, AxisLock axisLock) {
    if (session.active) cancelSession();
    SceneObject* obj = activeObject();
    if (!obj || obj->locked || opType == ModalOpType::None) return false;

    session = InteractiveSession{};
    session.active = true;
    session.opType = opType;
    session.targetObjectId = obj->id;
    session.selectMode = selectMode;
    session.axisLock = axisLock;
    session.orientation = transformOrientation;
    session.pivotMode = pivotMode;
    session.baseSnapshot = obj->baseMesh;
    session.origObjPos = obj->position;
    session.origObjRotDeg = obj->rotationDeg;
    session.origObjScale = obj->scale;
    session.pivotWorld = computeActivePivotWorld();
    session.pivotLocal = worldMatrix(obj->id).inverse().transformPoint(session.pivotWorld);

    // Compute orientation basis in world space
    Mat4 w = worldMatrix(obj->id);
    if (transformOrientation == TransformOrientation::Local) {
        session.basisX = w.transformVector({1, 0, 0}).normalized({1, 0, 0});
        session.basisY = w.transformVector({0, 1, 0}).normalized({0, 1, 0});
        session.basisZ = w.transformVector({0, 0, 1}).normalized({0, 0, 1});
    } else if (transformOrientation == TransformOrientation::Normal && selectMode == SelectMode::Face) {
        Vec3 avgN{};
        for (const auto& f : obj->baseMesh.faces) {
            if (f.selected) avgN += f.normal;
        }
        Vec3 wn = w.transformVector(avgN).normalized({0, 1, 0});
        Vec3 ref = (std::fabs(wn.y) < 0.9f) ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        session.basisY = wn;
        session.basisX = ref.cross(wn).normalized({1, 0, 0});
        session.basisZ = session.basisX.cross(wn).normalized({0, 0, 1});
    } else {
        session.basisX = {1, 0, 0};
        session.basisY = {0, 1, 0};
        session.basisZ = {0, 0, 1};
    }

    if (opType == ModalOpType::LoopCut) {
        obj->baseMesh.ensureTopology();
        session.loopCutEdgeIdx = 0;
        if (!obj->baseMesh.selectedEdges.empty()) {
            auto ek = *obj->baseMesh.selectedEdges.begin();
            int idx = obj->baseMesh.findEdgeIndex(ek.a, ek.b);
            if (idx >= 0) session.loopCutEdgeIdx = static_cast<uint32_t>(idx);
        }
    }

    switch (opType) {
        case ModalOpType::Move: session.label = "Move"; break;
        case ModalOpType::Rotate: session.label = "Rotate"; break;
        case ModalOpType::Scale: session.label = "Scale"; break;
        case ModalOpType::Extrude: session.label = "Extrude"; break;
        case ModalOpType::Inset: session.label = "Inset"; break;
        case ModalOpType::Bevel: session.label = "Bevel"; break;
        case ModalOpType::LoopCut: session.label = "Loop Cut"; break;
        case ModalOpType::Poke: session.label = "Poke"; break;
        default: session.label = "Edit"; break;
    }
    return true;
}

bool Scene::updateTransformSession(
    const Vec3& totalWorldDelta,
    float totalAngleDeg,
    float totalScaleFactor,
    bool snapEnabled,
    float gridStep,
    float angleStepDeg
) {
    if (!session.active) return false;
    SceneObject* obj = findObject(session.targetObjectId);
    if (!obj || obj->locked) return false;

    // Project delta onto active orientation basis and axis lock
    auto constrainVec = [&](const Vec3& worldD) -> Vec3 {
        float lx = worldD.dot(session.basisX);
        float ly = worldD.dot(session.basisY);
        float lz = worldD.dot(session.basisZ);
        if (snapEnabled && gridStep > 1e-5f) {
            lx = snapScalar(lx, gridStep);
            ly = snapScalar(ly, gridStep);
            lz = snapScalar(lz, gridStep);
        }
        Vec3 masked = ops::applyAxisLock({lx, ly, lz}, session.axisLock);
        return session.basisX * masked.x + session.basisY * masked.y + session.basisZ * masked.z;
    };

    if (session.selectMode == SelectMode::Object) {
        obj->position = session.origObjPos;
        obj->rotationDeg = session.origObjRotDeg;
        obj->scale = session.origObjScale;

        Mat4 parentInv = (obj->parentId != 0) ? worldMatrix(obj->parentId).inverse() : Mat4::identity();
        if (session.opType == ModalOpType::Move) {
            Vec3 constrainedWorld = constrainVec(totalWorldDelta);
            obj->position = session.origObjPos + parentInv.transformVector(constrainedWorld);
            session.primaryValue = constrainedWorld.length();
        } else if (session.opType == ModalOpType::Rotate) {
            float deg = snapEnabled ? snapAngleDeg(totalAngleDeg, angleStepDeg) : totalAngleDeg;
            session.primaryValue = deg;
            Vec3 axis = (session.axisLock == AxisLock::X) ? session.basisX
                      : (session.axisLock == AxisLock::Z) ? session.basisZ
                      : session.basisY;
            Quat origQ = Quat::fromEulerDegrees(session.origObjRotDeg);
            Quat deltaQ = Quat::fromAxisAngle(parentInv.transformVector(axis).normalized({0, 1, 0}), deg * kDegToRad);
            obj->rotationDeg = (deltaQ * origQ).toEulerDegrees();
        } else if (session.opType == ModalOpType::Scale) {
            float sf = std::max(0.05f, snapEnabled ? snapScalar(totalScaleFactor, 0.05f) : totalScaleFactor);
            session.primaryValue = sf;
            Vec3 sVec{sf, sf, sf};
            if (session.axisLock == AxisLock::X) sVec = {sf, 1, 1};
            else if (session.axisLock == AxisLock::Y) sVec = {1, sf, 1};
            else if (session.axisLock == AxisLock::Z) sVec = {1, 1, sf};
            else if (session.axisLock == AxisLock::XY) sVec = {sf, sf, 1};
            else if (session.axisLock == AxisLock::XZ) sVec = {sf, 1, sf};
            else if (session.axisLock == AxisLock::YZ) sVec = {1, sf, sf};
            obj->scale = session.origObjScale * sVec;
        }
        markObjectAndDependentsDirty(obj->id);
        return true;
    }

    // Edit-mode zero-drift rebuild from exact snapshot!
    obj->baseMesh = session.baseSnapshot;
    Mat4 invW = worldMatrix(obj->id).inverse();

    if (session.opType == ModalOpType::Move) {
        Vec3 constrainedWorld = constrainVec(totalWorldDelta);
        Vec3 localDelta = invW.transformVector(constrainedWorld);
        ops::translateSelection(obj->baseMesh, session.selectMode, localDelta, AxisLock::Free);
        session.primaryValue = constrainedWorld.length();
    } else if (session.opType == ModalOpType::Rotate) {
        float deg = snapEnabled ? snapAngleDeg(totalAngleDeg, angleStepDeg) : totalAngleDeg;
        session.primaryValue = deg;
        Vec3 worldAxis = (session.axisLock == AxisLock::X) ? session.basisX
                       : (session.axisLock == AxisLock::Z) ? session.basisZ
                       : session.basisY;
        Vec3 localAxis = invW.transformVector(worldAxis).normalized({0, 1, 0});
        ops::rotateSelection(obj->baseMesh, session.selectMode, session.pivotLocal, localAxis, deg * kDegToRad);
    } else if (session.opType == ModalOpType::Scale) {
        float sf = std::max(0.05f, snapEnabled ? snapScalar(totalScaleFactor, 0.05f) : totalScaleFactor);
        session.primaryValue = sf;
        ops::scaleSelection(obj->baseMesh, session.selectMode, session.pivotLocal, {sf, sf, sf}, session.axisLock);
    }

    markObjectAndDependentsDirty(obj->id);
    return true;
}

bool Scene::updateModalOpSession(float primaryValue, float secondaryValue, int intParam, bool flagParam, AxisLock axisLock) {
    if (!session.active) return false;
    SceneObject* obj = findObject(session.targetObjectId);
    if (!obj || obj->locked) return false;

    session.primaryValue = primaryValue;
    session.secondaryValue = secondaryValue;
    session.intParam = intParam;
    session.flagParam = flagParam;
    session.axisLock = axisLock;

    // Restore clean pre-op base mesh and re-evaluate live!
    obj->baseMesh = session.baseSnapshot;
    ops::OpResult res;

    switch (session.opType) {
        case ModalOpType::Extrude:
            if (session.selectMode == SelectMode::Edge) {
                Vec3 dir = (axisLock == AxisLock::X) ? Vec3{primaryValue, 0, 0}
                         : (axisLock == AxisLock::Z) ? Vec3{0, 0, primaryValue}
                         : Vec3{0, primaryValue, 0};
                res = ops::extrudeEdges(obj->baseMesh, dir);
            } else if (session.selectMode == SelectMode::Vertex) {
                Vec3 dir = (axisLock == AxisLock::X) ? Vec3{primaryValue, 0, 0}
                         : (axisLock == AxisLock::Z) ? Vec3{0, 0, primaryValue}
                         : Vec3{0, primaryValue, 0};
                res = ops::extrudeVertices(obj->baseMesh, dir);
            } else {
                auto mode = static_cast<ops::ExtrudeMode>(std::clamp(intParam, 0, 2));
                res = ops::extrudeFaces(obj->baseMesh, primaryValue, axisLock, mode);
            }
            break;

        case ModalOpType::Inset:
            res = ops::insetFaces(obj->baseMesh, primaryValue, secondaryValue, flagParam);
            break;

        case ModalOpType::Bevel:
            if (session.selectMode == SelectMode::Edge) {
                res = ops::bevelEdges(obj->baseMesh, primaryValue, std::clamp(intParam, 1, 6), std::clamp(secondaryValue, 0.05f, 1.0f));
            } else if (session.selectMode == SelectMode::Vertex) {
                res = ops::bevelVertices(obj->baseMesh, primaryValue);
            } else {
                res = ops::bevelFaces(obj->baseMesh, primaryValue, std::clamp(intParam, 1, 6), std::clamp(secondaryValue, 0.05f, 1.0f));
            }
            break;

        case ModalOpType::LoopCut:
            res = ops::loopCut(obj->baseMesh, session.loopCutEdgeIdx, primaryValue, std::clamp(intParam, 1, 8));
            break;

        case ModalOpType::Poke:
            res = ops::pokeFaces(obj->baseMesh, primaryValue);
            break;

        default:
            break;
    }

    markObjectAndDependentsDirty(obj->id);
    return res.ok;
}

std::string Scene::commitSession() {
    if (!session.active) return "";
    std::string lbl = session.label;
    session = InteractiveSession{};
    return lbl;
}

bool Scene::cancelSession() {
    if (!session.active) return false;
    if (SceneObject* obj = findObject(session.targetObjectId)) {
        obj->baseMesh = std::move(session.baseSnapshot);
        obj->position = session.origObjPos;
        obj->rotationDeg = session.origObjRotDeg;
        obj->scale = session.origObjScale;
        markObjectAndDependentsDirty(obj->id);
    }
    session = InteractiveSession{};
    return true;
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
