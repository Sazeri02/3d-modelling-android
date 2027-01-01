#include "thumbmesh/scene.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace tmesh {

Mat4 SceneObject::localMatrix() const {
    return Mat4::trs(position, Quat::fromEulerDegrees(rotationDeg), scale);
}

void SceneObject::markDirty() {
    evalDirty = true;
    countedTopology = 0;
    ++evalVersion;
}

Scene::Scene() {
    resetWithDefaultCube();
}

void Scene::clear() {
    session = InteractiveSession{};
    selectMode = SelectMode::Face;
    pivotMode = PivotMode::MedianPoint;
    transformOrientation = TransformOrientation::World;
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

    // Only clone authored data. Duplicating the expanded mesh and its
    // adjacency cache can exhaust memory before the next budget check.
    SceneObject copy;
    copy.parentId = src->parentId;
    copy.position = src->position;
    copy.rotationDeg = src->rotationDeg;
    copy.scale = src->scale;
    copy.visible = src->visible;
    copy.locked = src->locked;
    copy.defaultMaterialIndex = src->defaultMaterialIndex;
    copy.baseMesh = src->baseMesh;
    copy.modifiers = src->modifiers;
    copy.id = nextObjectId_++;
    copy.name = src->name + " Copy";
    copy.position += Vec3{0.6f, 0.0f, 0.0f};
    for (auto& m : copy.modifiers) m.id = nextModifierId_++;
    copy.markDirty();

    objects.push_back(std::move(copy));
    activeObjectId = objects.back().id;
    return activeObjectId;
}

namespace {
struct Placement {
    Vec3 position, rotation, scale;

    bool read(const Mat4& matrix) {
        Quat q;
        matrix.decomposeTRS(position, q, scale);
        rotation = q.toEulerDegrees();
        if (!position.isFinite() || !rotation.isFinite() || !scale.isFinite()) return false;
        const Mat4 rebuilt = localMatrix();
        // A small local basis can be magnified by an ancestor. Check each
        // column relative to its own length, including reflected scales.
        for (int col = 0; col < 3; ++col) {
            if (scale[col] == 0) return false;
            for (int row = 0; row < 3; ++row) {
                const float error = std::abs(matrix(row,col) - rebuilt(row,col));
                if (!(error <= 1e-5f * std::abs(scale[col]))) return false;
            }
        }
        return true;
    }
    Mat4 localMatrix() const {
        return Mat4::trs(position, Quat::fromEulerDegrees(rotation), scale);
    }
    void apply(SceneObject& node) const {
        node.position = position;
        node.rotationDeg = rotation;
        node.scale = scale;
    }
};

// Recompose in worldMatrix's leaf-to-root order. Rounding at an ancestor
// can move a distant descendant even when the child's own corners match.
using ChildPlan = std::unordered_map<uint32_t, Placement>;

bool preservesSubtree(const Scene& scene, uint32_t root, uint32_t parent, const Mat4& replacement,
                      const ChildPlan* plan = nullptr, const Mat4* geometryChange = nullptr) {
    std::unordered_map<uint32_t, const SceneObject*> nodes;
    std::unordered_map<uint32_t, std::vector<uint32_t>> children;
    for (const auto& obj : scene.objects) {
        nodes[obj.id] = &obj;
        if (obj.parentId) children[obj.parentId].push_back(obj.id);
    }
    auto accumulate = [&](uint32_t id, Mat4& result) {
        for (size_t i = 0; id && i < nodes.size(); ++i) {
            const auto it = nodes.find(id);
            if (it == nodes.end()) return false;
            result = it->second->localMatrix() * result;
            id = it->second->parentId;
        }
        return id == 0;
    };
    std::vector<uint32_t> queue{root};
    for (size_t i = 0; i < queue.size(); ++i) {
        const auto* obj = nodes.at(queue[i]);
        Mat4 before = Mat4::identity(), after = Mat4::identity();
        for (auto* node = obj; node->id != root; node = nodes.at(node->parentId)) {
            const auto local = node->localMatrix();
            before = local * before;
            if (plan && node->parentId == root) after = plan->at(node->id).localMatrix() * after;
            else after = before;
        }
        before = nodes.at(root)->localMatrix() * before;
        after = replacement * after;
        if (!accumulate(nodes.at(root)->parentId, before) || !accumulate(parent, after)) return false;

        if (geometryChange && obj->id == root) {
            // Freeze and origin edits also change local vertices. Check the
            // exact point computation before committing any child placement.
            for (const auto& v : obj->baseMesh.vertices) {
                const auto moved = geometryChange->transformPoint(v.pos);
                const auto drift = before.transformPoint(v.pos) - after.transformPoint(moved);
                if (!(drift.length() <= 1e-5f)) return false;
                // A large translation can round both world coordinates to
                // the same float even if the new local vertex lost detail.
                double squared = 0;
                for (int row = 0; row < 3; ++row) {
                    double delta = double(before(row,3)) - after(row,3);
                    for (int col = 0; col < 3; ++col)
                        delta += double(before(row,col))*v.pos[col] - double(after(row,col))*moved[col];
                    squared += delta * delta;
                }
                if (!(squared <= 1e-10)) return false;
            }
        } else {
            auto bounds = obj->baseMesh.bounds();
            if (!obj->modifiers.empty()) {
                const auto evaluated = scene.ensureEvaluated(obj->id).bounds();
                if (evaluated.valid()) bounds.expand(evaluated);
            }
            if (!bounds.valid()) bounds.expand(Vec3{});
            for (int mask = 0; mask < 8; ++mask) {
                const Vec3 corner{mask & 1 ? bounds.max.x : bounds.min.x,
                                  mask & 2 ? bounds.max.y : bounds.min.y,
                                  mask & 4 ? bounds.max.z : bounds.min.z};
                const auto drift = before.transformPoint(corner) - after.transformPoint(corner);
                if (!(drift.length() <= 1e-5f)) return false; // 0.01 mm
            }
        }
        const auto it = children.find(obj->id);
        if (it != children.end())
            for (auto id : it->second) queue.push_back(id);
    }
    return true;
}

bool compensateChildren(Scene& scene, uint32_t id, const Mat4& change, const Mat4* replacement = nullptr) {
    ChildPlan plan;
    for (auto& child : scene.objects) if (child.parentId == id) {
        Placement local;
        if (child.locked || !local.read(change * child.localMatrix())) return false;
        plan.emplace(child.id, local);
    }
    if (replacement && !preservesSubtree(scene, id, scene.findObject(id)->parentId, *replacement,
                                         &plan, &change)) return false;
    for (auto& child : scene.objects)
        if (child.parentId == id) plan.at(child.id).apply(child);
    return true;
}
} // namespace

bool Scene::deleteObject(uint32_t id) {
    auto it = std::find_if(objects.begin(), objects.end(), [&](const SceneObject& o) { return o.id == id; });
    if (it == objects.end() || it->locked) return false;
    for (const auto& obj : objects) {
        if (!obj.locked) continue;
        for (const auto& mod : obj.modifiers)
            if (mod.booleanTargetObjectId == id) return false;
    }
    if (!compensateChildren(*this, id, it->localMatrix())) return false;
    markObjectAndDependentsDirty(id);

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
    if (!a || !b || a->locked || b->locked) return 0;

    Mesh evalA = ensureEvaluated(primaryId);
    Mesh evalB = ensureEvaluated(secondaryId);

    Mat4 invA = worldMatrix(primaryId).inverse();
    Mat4 relB = invA * worldMatrix(secondaryId);

    if (evalA.evaluationFailed || evalB.evaluationFailed) return 0;
    evalA.append(evalB, relB, 0);
    // Deletion can fail when a locked child would move or inherit shear.
    // Only commit the merged mesh after deletion succeeds and reacquire
    // the primary because vector erasure can invalidate its address.
    if (!deleteObject(secondaryId)) return 0;
    a = findObject(primaryId);
    a->baseMesh = std::move(evalA);
    a->modifiers.clear();
    markObjectAndDependentsDirty(primaryId);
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
        separated.faces[nfi].corners = f.corners;
        for (size_t i = 0; i < nv.size(); ++i) {
            auto j = (i + 1) % nv.size();
            EdgeKey source(f.verts[i], f.verts[j]), dest(nv[i], nv[j]);
            if (src->baseMesh.sharpEdges.count(source)) separated.sharpEdges.insert(dest);
            auto crease = src->baseMesh.edgeCreases.find(source);
            if (crease != src->baseMesh.edgeCreases.end()) separated.edgeCreases[dest] = crease->second;
        }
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
    size_t guard = objects.size();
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
    if (!child || child->locked) return false;
    if (newParentId == childId) return false;
    if (newParentId != 0) {
        if (!findObject(newParentId)) return false;
        // Prevent cycles: child cannot become parent of its own ancestor!
        if (isAncestorOf(childId, newParentId)) return false;
    }

    if (keepWorldTransform) {
        const Mat4 parent = worldMatrix(newParentId);
        Mat4 inverse;
        if (!parent.tryInverse(inverse)) return false;
        const Mat4 world = worldMatrix(childId);
        // Subtract origins before scaling to avoid cancellation of two large
        // translated quantities in inverse * world.
        Mat4 relative = inverse * world;
        const Vec3 offset = inverse.transformVector(world.transformPoint({}) - parent.transformPoint({}));
        for (int i = 0; i < 3; ++i) relative(i,3) = offset[i];
        Placement local;
        if (!local.read(relative) ||
            !preservesSubtree(*this, childId, newParentId, local.localMatrix())) return false;
        local.apply(*child);
    }
    child->parentId = newParentId;
    markObjectAndDependentsDirty(childId, true);
    return true;
}

bool Scene::renameObject(uint32_t id, const std::string& newName) {
    SceneObject* o = findObject(id);
    if (!o || o->locked || newName.empty()) return false;
    o->name = newName;
    return true;
}

bool Scene::setObjectTransform(uint32_t id, const Vec3& pos, const Vec3& rotDeg, const Vec3& scale) {
    SceneObject* o = findObject(id);
    if (!o || o->locked) return false;
    if (!pos.isFinite() || !rotDeg.isFinite() || !scale.isFinite()) return false;
    if (std::min({std::fabs(scale.x), std::fabs(scale.y), std::fabs(scale.z)}) < 1e-3f) return false;
    o->position = pos;
    o->rotationDeg = rotDeg;
    o->scale = scale;
    markObjectAndDependentsDirty(id, true);
    return true;
}

bool Scene::setOrigin(uint32_t objectId, OriginMode mode) {
    SceneObject* o = findObject(objectId);
    if (!o || o->locked || !o->modifiers.empty() || o->baseMesh.vertices.empty()) return false;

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
            Mat4 invW;
            if (!worldMatrix(objectId).tryInverse(invW)) return false;
            localOffset = invW.transformPoint({0.0f, 0.0f, 0.0f});
            break;
        }
        case OriginMode::SelectionCenter:
            localOffset = o->baseMesh.selectionCentroid(selectMode);
            break;
    }

    const Vec3 position = o->position + o->localMatrix().transformVector(localOffset);
    const Mat4 replacement = Mat4::trs(position, Quat::fromEulerDegrees(o->rotationDeg), o->scale);
    if (!compensateChildren(*this, objectId, Mat4::translate(localOffset * -1.f), &replacement)) return false;
    for (auto& v : o->baseMesh.vertices) v.pos -= localOffset;
    o->baseMesh.recomputeNormals();
    o->position = position;
    markObjectAndDependentsDirty(objectId);
    return true;
}

bool Scene::applyTransforms(uint32_t objectId) {
    SceneObject* o = findObject(objectId);
    if (!o || o->locked) return false;

    Mat4 bake = Mat4::fromQuat(Quat::fromEulerDegrees(o->rotationDeg)) * Mat4::scale(o->scale);
    const Mat4 replacement = Mat4::translate(o->position);
    Mat4 inverse;
    if (!o->modifiers.empty() || !bake.tryInverse(inverse) ||
        !compensateChildren(*this, objectId, bake, &replacement)) return false;
    bool flipWinding = (bake.determinant3x3() < 0.0f);
    for (auto& v : o->baseMesh.vertices) {
        v.pos = bake.transformPoint(v.pos);
    }
    const Mat4 normals = inverse.transpose();
    for (auto& f : o->baseMesh.faces) f.transformCorners(bake, normals, flipWinding);
    if (flipWinding) o->baseMesh.markTopologyDirty();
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
    if (!obj || obj->locked) return 0;

    Modifier mod;
    mod.id = nextModifierId_++;
    mod.type = type;
    mod.enabled = true;
    if (type == ModifierType::Boolean) {
        for (const auto& o : objects) {
            if (validBooleanTarget(objectId, o.id)) {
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
    if (!obj || obj->locked) return false;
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
    if (!obj || obj->locked || deltaIndex == 0) return false;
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

namespace {
// Conservative charge for topology, working copies, split vertices and uploads.
// This limits modifier growth, not the size of pre-existing authored meshes.
constexpr size_t bytesPerTriangle = 768;
size_t geometryUnits(const Mesh& mesh) {
    return std::max(mesh.triangleCount(), (mesh.vertices.size() + 1) / 2);
}
} // namespace

size_t Scene::stackAllowance(const SceneObject& owner) const {
    // Reserve every base mesh first, including hidden Boolean operands. Share
    // remaining capacity equally between live stacks. Do not use cache occupancy
    // here: evaluating in a different order must not change the result.
    size_t remaining = evaluationBudgetBytes / bytesPerTriangle;
    size_t stacks = 0;
    for (const auto& object : objects) {
        if (object.countedTopology != object.baseMesh.topologyVersion()) {
            object.baseTriangles = geometryUnits(object.baseMesh);
            object.countedTopology = object.baseMesh.topologyVersion();
        }
        if (object.baseTriangles > remaining) return 0;
        remaining -= object.baseTriangles;
        if (std::any_of(object.modifiers.begin(), object.modifiers.end(),
                        [](const Modifier& m) { return m.enabled; })) ++stacks;
    }
    return (owner.baseTriangles + remaining / std::max<size_t>(1, stacks)) * bytesPerTriangle;
}

// Estimate the next stage using the actual previous output. The multiplier
// includes CPU topology, derived adjacency, split vertices and upload buffers.
static bool fitsBudget(const Mesh& mesh, const Modifier& mod, size_t budget) {
    size_t factor = 1;
    switch (mod.type) {
        case ModifierType::Mirror: factor = 1u << (mod.mirrorX + mod.mirrorY + mod.mirrorZ); break;
        case ModifierType::Array: factor = std::clamp(mod.arrayCount,1,64); break;
        case ModifierType::Subdivision: factor = 1u << (2*std::clamp(mod.subdivLevels,1,3)); break;
        case ModifierType::Bevel: factor = 3 + 3*std::clamp(mod.bevelSegments,1,6); break;
        case ModifierType::Solidify: factor = 8; break;
        case ModifierType::Wireframe: factor = 12; break;
        case ModifierType::Boolean: factor = 4; break;
        default: break;
    }
    return geometryUnits(mesh) <= budget / bytesPerTriangle / factor;
}

bool Scene::applyModifier(uint32_t objectId, uint32_t modId) {
    SceneObject* obj = findObject(objectId);
    if (!obj || obj->locked) return false;

    auto it = std::find_if(obj->modifiers.begin(), obj->modifiers.end(), [&](const Modifier& m) { return m.id == modId; });
    if (it == obj->modifiers.end()) return false;

    size_t applyIdx = static_cast<size_t>(std::distance(obj->modifiers.begin(), it));

    // Evaluate all enabled modifiers in exact stack order up through applyIdx so the baked mesh matches the viewport!
    Mesh current = obj->baseMesh;
    const size_t allowance = stackAllowance(*obj);
    std::unordered_set<uint32_t> evalStack{objectId};
    for (size_t i = 0; i <= applyIdx; ++i) {
        const auto& mod = obj->modifiers[i];
        if (!mod.enabled || !fitsBudget(current, mod, allowance)) return false;
        Mesh targetLocal;
        const Mesh* targetPtr = nullptr;
        if (mod.type == ModifierType::Boolean && mod.booleanTargetObjectId != 0 && mod.booleanTargetObjectId != objectId) {
            if (findObject(mod.booleanTargetObjectId) && !evalStack.count(mod.booleanTargetObjectId)) {
                const auto& target = ensureEvaluatedImpl(mod.booleanTargetObjectId, evalStack);
                if (target.evaluationFailed || !fitsBudget(target, mod, allowance)) return false;
                targetLocal = target;
                Mat4 toLocal = worldMatrix(objectId).inverse() * worldMatrix(mod.booleanTargetObjectId);
                bool flipW = (toLocal.determinant3x3() < 0.0f);
                for (auto& v : targetLocal.vertices) v.pos = toLocal.transformPoint(v.pos);
                const Mat4 normals = toLocal.inverse().transpose();
                for (auto& f : targetLocal.faces) f.transformCorners(toLocal, normals, flipW);
                if (flipW) targetLocal.markTopologyDirty();
                targetLocal.recomputeNormals();
                targetPtr = &targetLocal;
            }
        }
        if (mod.type == ModifierType::Boolean && (!targetPtr || !validBooleanTarget(objectId, mod.booleanTargetObjectId))) return false;
        current = evaluateModifier(current, mod, targetPtr);
        if (current.evaluationFailed || geometryUnits(current) > allowance / bytesPerTriangle) return false;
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
    size_t guard = objects.size();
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
    const size_t allowance = obj->modifiers.empty() ? 0 : stackAllowance(*obj);
    if (!obj->evalDirty && obj->lastAllowance == allowance) return obj->evaluatedMesh;
    if (evalStack.count(objectId)) {
        // Circular Boolean dependency guard: return base mesh cleanly instead of crashing!
        return obj->baseMesh;
    }
    evalStack.insert(objectId);
    obj->budgetLimited = false;
    obj->failedModifierId = 0;
    obj->circularDependency = false;
    obj->lastAllowance = allowance;
    obj->pickIndex.reset();
    obj->evaluatedMesh = {};

    Mesh current = obj->baseMesh;
    current.tagSourceFaces();

    for (const auto& mod : obj->modifiers) {
        if (!mod.enabled) continue;
        obj->failedModifierId = mod.id;
        if (!fitsBudget(current, mod, allowance)) {
            obj->budgetLimited = true;
            current.evaluationFailed = true;
            break;
        }
        if (mod.type == ModifierType::Boolean && !validBooleanTarget(objectId, mod.booleanTargetObjectId)) {
            obj->circularDependency = findObject(mod.booleanTargetObjectId) != nullptr;
            current.evaluationFailed = true;
            break;
        }
        Mesh targetLocal;
        const Mesh* targetPtr = nullptr;
        if (mod.type == ModifierType::Boolean && mod.booleanTargetObjectId != 0 && mod.booleanTargetObjectId != objectId) {
            if (findObject(mod.booleanTargetObjectId) && !evalStack.count(mod.booleanTargetObjectId)) {
                const auto& target = ensureEvaluatedImpl(mod.booleanTargetObjectId, evalStack);
                if (target.evaluationFailed || !fitsBudget(target, mod, allowance)) {
                    obj->budgetLimited = target.evaluationFailed
                        ? findObject(mod.booleanTargetObjectId)->budgetLimited : true;
                    current.evaluationFailed = true;
                    break;
                }
                Mesh rawTarget = target;
                Mat4 toLocal = worldMatrix(objectId).inverse() * worldMatrix(mod.booleanTargetObjectId);
                bool flipW = (toLocal.determinant3x3() < 0.0f);
                for (auto& v : rawTarget.vertices) v.pos = toLocal.transformPoint(v.pos);
                const Mat4 normals = toLocal.inverse().transpose();
                for (auto& f : rawTarget.faces) f.transformCorners(toLocal, normals, flipW);
                if (flipW) rawTarget.markTopologyDirty();
                rawTarget.recomputeNormals();
                targetLocal = std::move(rawTarget);
                targetPtr = &targetLocal;
            }
        }
        auto next = evaluateModifier(current, mod, targetPtr);
        // Boolean intersections and n-gon subdivision can exceed an estimate.
        // Never publish an oversized result or feed it into another stage.
        if (geometryUnits(next) > allowance / bytesPerTriangle) {
            current.evaluationFailed = true;
            obj->budgetLimited = true;
            break;
        }
        current = std::move(next);
        if (current.evaluationFailed) break;
        obj->failedModifierId = 0;
    }
    current.recomputeNormals();
    obj->evaluatedMesh = std::move(current);
    obj->evalDirty = false;
    ++obj->evalVersion;
    evalStack.erase(objectId);
    return obj->evaluatedMesh;
}

bool Scene::validBooleanTarget(uint32_t owner, uint32_t target) const {
    const auto* start = findObject(target);
    if (!start || target == owner) return false;
    // A shared cutter can be visited through several completed paths. Only
    // a link to an open path or to the candidate owner closes a cycle.
    struct Frame { const SceneObject* object; size_t next; };
    std::vector<Frame> stack{{start, 0}};
    std::unordered_set<uint32_t> open{target}, done;
    while (!stack.empty()) {
        auto& frame = stack.back();
        const auto& mods = frame.object->modifiers;
        if (frame.next == mods.size()) {
            const auto id = frame.object->id;
            open.erase(id);
            done.insert(id);
            stack.pop_back();
            continue;
        }
        const auto& m = mods[frame.next++];
        if (m.type != ModifierType::Boolean || !m.enabled || !m.booleanTargetObjectId) continue;
        const auto id = m.booleanTargetObjectId;
        if (id == owner || open.count(id)) return false;
        if (done.count(id)) continue;
        if (const auto* child = findObject(id)) {
            open.insert(id);
            stack.push_back({child, 0});
        }
    }
    return true;
}

void Scene::markObjectAndDependentsDirty(uint32_t objectId, bool transformOnly) const {
    auto needsGeometry = [&](const SceneObject& obj) {
        return !transformOnly || std::any_of(obj.modifiers.begin(), obj.modifiers.end(),
            [](const Modifier& m) { return m.enabled && m.type == ModifierType::Boolean; });
    };
    std::unordered_map<uint32_t, std::vector<const SceneObject*>> dependents;
    for (const auto& o : objects) {
        if (o.parentId) dependents[o.parentId].push_back(&o);
        for (const auto& m : o.modifiers)
            if (m.type == ModifierType::Boolean && m.booleanTargetObjectId)
                dependents[m.booleanTargetObjectId].push_back(&o);
    }
    std::vector<uint32_t> queue{objectId};
    std::unordered_set<uint32_t> seen{objectId};
    if (const auto* obj = findObject(objectId); obj && needsGeometry(*obj)) {
        obj->evalDirty = true;
        obj->countedTopology = 0;
        ++obj->evalVersion;
    }
    for (size_t i = 0; i < queue.size(); ++i) {
        auto it = dependents.find(queue[i]);
        if (it == dependents.end()) continue;
        for (auto* next : it->second) {
            if (!seen.insert(next->id).second) continue;
            if (needsGeometry(*next)) {
                next->evalDirty = true;
                ++next->evalVersion;
            }
            queue.push_back(next->id);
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
    const bool transform = opType == ModalOpType::Move || opType == ModalOpType::Scale || opType == ModalOpType::Rotate;
    if ((selectMode == SelectMode::Object && !transform) ||
        (opType == ModalOpType::Extrude && selectMode == SelectMode::Vertex) ||
        ((opType == ModalOpType::Inset || opType == ModalOpType::Poke) && selectMode != SelectMode::Face) ||
        (opType == ModalOpType::LoopCut && (selectMode != SelectMode::Edge || obj->baseMesh.selectedEdges.empty()))) {
        session = {};
        return false;
    }
    if (selectMode != SelectMode::Object) {
        const auto& mesh = obj->baseMesh;
        std::unordered_set<uint32_t> vertices;
        if (selectMode == SelectMode::Vertex) {
            for (uint32_t i=0; i<mesh.vertices.size(); ++i) if (mesh.vertices[i].selected) vertices.insert(i);
        } else if (selectMode == SelectMode::Edge) {
            for (auto e : mesh.selectedEdges) { vertices.insert(e.a); vertices.insert(e.b); }
        } else {
            for (const auto& f : mesh.faces) if (f.selected) vertices.insert(f.verts.begin(), f.verts.end());
        }
        if (vertices.empty()) { session = {}; return false; }
        session.affectedVertices.assign(vertices.begin(), vertices.end());
        session.baseSnapshot = mesh;
    }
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
        Vec3 wn = w.inverse().transpose().transformVector(avgN).normalized({0, 1, 0});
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
            if (idx < 0) { session = {}; return false; }
            session.loopCutEdgeIdx = static_cast<uint32_t>(idx);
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

    if (!totalWorldDelta.isFinite() || !std::isfinite(totalAngleDeg) || !std::isfinite(totalScaleFactor)) return false;
    session.previewValid = false;
    Mat4 delta;
    if (session.opType == ModalOpType::Move) {
        Vec3 d = constrainVec(totalWorldDelta);
        session.primaryValue = session.axisLock == AxisLock::X ? d.dot(session.basisX) :
                               session.axisLock == AxisLock::Y ? d.dot(session.basisY) :
                               session.axisLock == AxisLock::Z ? d.dot(session.basisZ) : d.length();
        delta = Mat4::translate(d);
    } else if (session.opType == ModalOpType::Rotate) {
        float deg = snapEnabled ? snapAngleDeg(totalAngleDeg, angleStepDeg) : totalAngleDeg;
        session.primaryValue = deg;
        Vec3 axis = session.axisLock == AxisLock::X || session.axisLock == AxisLock::YZ ? session.basisX :
                    session.axisLock == AxisLock::Z || session.axisLock == AxisLock::XY ? session.basisZ : session.basisY;
        delta = Mat4::fromQuat(Quat::fromAxisAngle(axis, deg*kDegToRad));
    } else if (session.opType == ModalOpType::Scale) {
        float factor = std::max(0.05f, snapEnabled ? snapScalar(totalScaleFactor, 0.05f) : totalScaleFactor);
        session.primaryValue = factor;
        Vec3 mask = ops::applyAxisLock({1,1,1}, session.axisLock);
        Mat4 basis = Mat4::identity();
        for (int row=0; row<3; ++row) {
            basis(row,0) = session.basisX[row];
            basis(row,1) = session.basisY[row];
            basis(row,2) = session.basisZ[row];
        }
        delta = basis * Mat4::scale(Vec3{1,1,1} + mask*(factor-1)) * basis.inverse();
    } else return false;
    delta = Mat4::translate(session.pivotWorld) * delta * Mat4::translate(session.pivotWorld * -1.f);
    const bool object = session.selectMode == SelectMode::Object;
    if (object) {
        Mat4 parent = obj->parentId ? worldMatrix(obj->parentId) : Mat4::identity();
        Mat4 initial = Mat4::trs(session.origObjPos, Quat::fromEulerDegrees(session.origObjRotDeg), session.origObjScale);
        Placement local;
        if (!local.read(parent.inverse()*delta*parent*initial)) return false;
        local.apply(*obj);
    } else {
        Mat4 w = worldMatrix(obj->id);
        Mat4 local = w.inverse()*delta*w;
        for (auto i : session.affectedVertices)
            obj->baseMesh.vertices[i].pos = local.transformPoint(session.baseSnapshot.vertices[i].pos);
        obj->baseMesh.recomputeNormals();
    }
    markObjectAndDependentsDirty(obj->id, object);
    session.previewValid = true;
    return true;
}

bool Scene::updateModalOpSession(float primaryValue, float secondaryValue, int intParam, bool flagParam, AxisLock axisLock) {
    if (!session.active) return false;
    SceneObject* obj = findObject(session.targetObjectId);
    if (!obj || obj->locked) return false;

    auto invalidExtrusion = [&]() {
        obj->baseMesh = session.baseSnapshot;
        session.extrusion.clear();
        session.previewValid = false;
        markObjectAndDependentsDirty(obj->id);
        return false;
    };
    if (session.opType == ModalOpType::Extrude && (!std::isfinite(primaryValue) || primaryValue == 0))
        return invalidExtrusion();

    // A distance change never changes the cap or wall connectivity. Reuse
    // the compacted indices, but always calculate from the original positions.
    if (session.previewValid && !session.extrusion.empty() &&
        session.axisLock == axisLock && session.intParam == intParam &&
        obj->baseMesh.geometryVersion() == session.extrusionVersion &&
        worldMatrix(obj->id).m == session.extrusionWorld.m) {
        const auto toLocal = session.extrusionWorld.inverse();
        for (const auto& point : session.extrusion) {
            auto next = point.origin + point.direction * primaryValue;
            auto local = toLocal.transformPoint(next);
            if (!local.isFinite() || (next-point.origin).lengthSq() == 0) return invalidExtrusion();
            obj->baseMesh.vertices[point.index].pos = local;
        }
        obj->baseMesh.recomputeNormals();
        session.extrusionVersion = obj->baseMesh.geometryVersion();
        session.primaryValue = primaryValue;
        session.secondaryValue = secondaryValue;
        session.flagParam = flagParam;
        markObjectAndDependentsDirty(obj->id);
        return true;
    }
    session.extrusion.clear();
    session.primaryValue = primaryValue;
    session.secondaryValue = secondaryValue;
    session.intParam = intParam;
    session.flagParam = flagParam;
    session.axisLock = axisLock;

    // Restore clean pre-op base mesh and re-evaluate live!
    obj->baseMesh = session.baseSnapshot;
    ops::OpResult res;
    const bool physical = session.opType == ModalOpType::Extrude || session.opType == ModalOpType::Bevel ||
                          session.opType == ModalOpType::Poke;
    auto convert = [&](const Mat4& m) {
        for (auto& v : obj->baseMesh.vertices) v.pos = m.transformPoint(v.pos);
        const Mat4 normals = m.inverse().transpose();
        for (auto& f : obj->baseMesh.faces) f.transformCorners(m, normals, m.determinant3x3() < 0);
        if (m.determinant3x3() < 0) obj->baseMesh.markTopologyDirty();
        obj->baseMesh.recomputeNormals();
    };
    if (physical) convert(worldMatrix(obj->id));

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
                session.extrusionWorld = worldMatrix(obj->id);
                res = ops::extrudeFaces(obj->baseMesh, primaryValue, axisLock, mode, &session.extrusion);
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

    session.previewValid = res.ok;
    if (!res.ok) obj->baseMesh = session.baseSnapshot;
    else if (physical) convert(worldMatrix(obj->id).inverse());
    session.extrusionVersion = obj->baseMesh.geometryVersion();
    markObjectAndDependentsDirty(obj->id);
    return res.ok;
}

std::string Scene::commitSession() {
    if (!session.active) return "";
    if (!session.previewValid) { cancelSession(); return ""; }
    std::string lbl = session.label;
    session = InteractiveSession{};
    return lbl;
}

bool Scene::cancelSession() {
    if (!session.active) return false;
    if (SceneObject* obj = findObject(session.targetObjectId)) {
        if (session.selectMode != SelectMode::Object) obj->baseMesh = std::move(session.baseSnapshot);
        obj->position = session.origObjPos;
        obj->rotationDeg = session.origObjRotDeg;
        obj->scale = session.origObjScale;
        markObjectAndDependentsDirty(obj->id, session.selectMode == SelectMode::Object);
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
