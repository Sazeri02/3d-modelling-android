#include "thumbmesh/io.hpp"
#include "thumbmesh/history.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <cmath>

using namespace tmesh;
#define REQUIRE(condition)                                                                                 \
    do {                                                                                                   \
        if (!(condition))                                                                                  \
            throw std::runtime_error(std::string(__FILE__) + ":" + std::to_string(__LINE__) +              \
                                     " " #condition);                                                      \
    } while (0)

static void durableProjects() {
    Scene s, restored;
    s.name = "模型 🐧";
    Mesh polygon;
    std::vector<uint32_t> face;
    for (unsigned i = 0; i < 1025; i++) {
        float a = 2 * kPi * i / 1025;
        face.push_back(polygon.addVertex({std::cos(a), std::sin(a), 0}));
    }
    polygon.addFace(face);
    s.activeObject()->baseMesh = polygon;
    for (int i = 0; i < 129; i++) {
        auto id = s.addModifier(1, ModifierType::Mirror);
        s.findModifier(1, id)->enabled = false;
    }
    REQUIRE(io::saveProject(s, "large.tmesh"));
    REQUIRE(io::loadProject("large.tmesh", restored));
    REQUIRE(restored.name == s.name);
    REQUIRE(restored.activeObject()->baseMesh.faces[0].verts.size() == 1025);
    REQUIRE(restored.activeObject()->modifiers.size() == 129);

    s.resetWithDefaultCube();
    History history;
    history.push(s, "Start");
    s.addPrimitive(PrimitiveType::Cube, "Two");
    history.push(s, "Two");
    auto retained = history;
    auto original = io::serializeScene(s);
    auto originalName = s.name;
    s.name = "Changed while saving";
    history.synchronize(io::serializeScene(s));
    std::vector<uint8_t> retainedBytes;
    REQUIRE(retained.readCurrent(retainedBytes) && retainedBytes == original);
    REQUIRE(!history.matches(original));
    history = retained;
    s.name = originalName;
    REQUIRE(history.saveToFile("project.tmesh.hist"));
    // Successful pairing is permanent for this load. Re-serializing after
    // migration or renaming can produce different bytes on the first undo.
    REQUIRE(history.matches(io::serializeScene(s)));
    REQUIRE(io::saveProject(s, "project.tmesh"));
    History paired;
    bool rejected = false;
    REQUIRE(io::loadProject("project.tmesh", restored, &paired, &rejected));
    REQUIRE(!rejected && paired.canUndo());
    restored.name = "Renamed";
    REQUIRE(paired.undo(restored) && restored.objects.size() == 1);
    REQUIRE(paired.redo(restored) && restored.objects.size() == 2);

    s.addPrimitive(PrimitiveType::Cube, "Three");
    History separate;
    REQUIRE(separate.loadFromFile("project.tmesh.hist"));
    REQUIRE(!separate.attachToSnapshot(io::serializeScene(s)));
    REQUIRE(!separate.undo(s) && s.objects.size() == 3);
    REQUIRE(io::saveProject(s, "project.tmesh"));
    bool discarded = false;
    History loaded;
    REQUIRE(io::loadProject("project.tmesh", restored, &loaded, &discarded));
    REQUIRE(discarded && !loaded.undo(restored) && restored.objects.size() == 3);
    history.push(s, "Three");
    REQUIRE(io::saveDocument(io::serializeScene(s), history, "project.tmesh"));
    REQUIRE(io::loadProject("project.tmesh", restored, &loaded, &discarded));
    REQUIRE(!discarded && loaded.undo(restored) && restored.objects.size() == 2);
    REQUIRE(loaded.redo(restored) && restored.objects.size() == 3);
    REQUIRE(loaded.undo(restored));
    REQUIRE(io::saveDocument(io::serializeScene(restored), loaded, "project.tmesh"));
    REQUIRE(io::loadProject("project.tmesh", restored, &loaded, &discarded));
    REQUIRE(loaded.redo(restored) && restored.objects.size() == 3);

    // Failed preflight must leave the last complete file readable.
    restored.activeObject()->baseMesh.faces[0].verts[0] = UINT32_MAX;
    REQUIRE(!io::saveProject(restored, "project.tmesh"));
    REQUIRE(io::loadProject("project.tmesh", restored));
    REQUIRE(restored.objects.size() == 2);
    std::ofstream("broken.tmesh", std::ios::binary) << "TMSH";
    REQUIRE(!io::loadProject("broken.tmesh", restored));
    REQUIRE(restored.objects.size() == 2);
    History tiny(128, 32);
    tiny.push(restored, "oversize");
    REQUIRE(tiny.memoryUsageBytes() <= 32);
}

static void transformAndCancel() {
    for (float scale : {.01f, .1f, 2.f}) {
        Scene s, copy;
        s.setObjectTransform(1, {}, {}, {scale, scale, scale});
        auto old = s.activeObject()->baseMesh.bounds().size().y;
        REQUIRE(s.beginSession(ModalOpType::Extrude, AxisLock::Free));
        REQUIRE(s.updateModalOpSession(.4f, 0, 0, false, AxisLock::Free));
        REQUIRE(std::abs((s.activeObject()->baseMesh.bounds().size().y - old) * scale - .4f) < 1e-5f);
        auto bytes = io::serializeScene(s);
        REQUIRE(io::deserializeScene(bytes.data(), bytes.size(), copy));
        REQUIRE(copy.activeObject()->baseMesh.faces.size() == 6 && !copy.session.active);
        REQUIRE(s.session.active && s.cancelSession());
        REQUIRE(s.activeObject()->baseMesh.faces.size() == 6);
    }
    for (int op = 0; op < 3; op++) {
        Scene s;
        auto child = s.addPrimitive(PrimitiveType::Cube, "Child", {4, 1, 0});
        REQUIRE(s.setObjectTransform(1, {2, 1, 0}, {}, {2, 2, 2}));
        REQUIRE(s.setParent(child, 1, true));
        auto before = s.worldMatrix(child);
        REQUIRE(op == 0   ? s.deleteObject(1)
                : op == 1 ? s.applyTransforms(1)
                          : s.setOrigin(1, OriginMode::BottomCenter));
        for (auto &v : s.findObject(child)->baseMesh.vertices)
            REQUIRE((before.transformPoint(v.pos) - s.worldMatrix(child).transformPoint(v.pos)).length() <
                    1e-5f);
    }
    Scene s;
    s.setObjectTransform(1, {2, 0, 0}, {}, {1, 1, 1});
    s.selectMode = SelectMode::Object;
    s.pivotMode = PivotMode::WorldOrigin;
    s.ensureEvaluated(1);
    auto generation = s.activeObject()->evalVersion;
    REQUIRE(s.beginSession(ModalOpType::Rotate, AxisLock::Y));
    REQUIRE(s.updateTransformSession({}, 90, 1, false, 0, 0));
    REQUIRE((s.worldMatrix(1).transformPoint({}) - Vec3{0, 0, -2}).length() < 1e-5f);
    REQUIRE(s.cancelSession());
    s.ensureEvaluated(1);
    REQUIRE(s.activeObject()->evalVersion == generation);
    REQUIRE(!s.beginSession(ModalOpType::Extrude, AxisLock::Free));
    s.selectMode = SelectMode::Edge;
    REQUIRE(!s.beginSession(ModalOpType::LoopCut, AxisLock::Free));
    s.setObjectTransform(1, {2, 1, 0}, {0, 45, 0}, {2, 1, 1});
    auto child = s.addPrimitive(PrimitiveType::Cube, "Child");
    REQUIRE(!s.setParent(child, 1, true));
    REQUIRE(!s.findObject(child)->parentId);
}

static void nestedKeepWorld() {
    for (float scale : {.001f, .01f, .1f, 1.f, 10.f}) {
        for (float sign : {1.f, -1.f}) {
            Scene scene, reopened;
            REQUIRE(scene.setObjectTransform(1, {3,2,1}, {}, {sign*scale,scale,scale}));
            auto parent = scene.addPrimitive(PrimitiveType::Cube, "Nested");
            REQUIRE(scene.setObjectTransform(parent, {1,2,3}, {}, {scale,scale,scale}));
            REQUIRE(scene.setParent(parent, 1, false));
            auto child = scene.addPrimitive(PrimitiveType::Cube, "Child");
            REQUIRE(scene.setObjectTransform(child, {4,3,2}, {30,45,60}, {1,1,1}));
            auto leaf = scene.addPrimitive(PrimitiveType::Cube, "Leaf", {.25f,.5f,.75f});
            REQUIRE(scene.setParent(leaf, child, false));
            // A retained modifier must keep the evaluated shape in place too.
            REQUIRE(scene.addModifier(leaf, ModifierType::Array));
            auto initial = scene;
            auto check = [&](const Scene& current) {
                for (auto id : {child, leaf}) {
                    auto before = initial.worldMatrix(id), after = current.worldMatrix(id);
                    const auto& mesh = initial.ensureEvaluated(id);
                    REQUIRE(mesh.vertices.size() == current.ensureEvaluated(id).vertices.size());
                    for (const auto& vertex : mesh.vertices)
                        REQUIRE((before.transformPoint(vertex.pos) -
                                 after.transformPoint(vertex.pos)).length() <= 1e-5f);
                }
            };
            REQUIRE(scene.setParent(child, parent, true));
            check(scene);
            auto bytes = io::serializeScene(scene);
            REQUIRE(io::deserializeScene(bytes.data(), bytes.size(), reopened));
            REQUIRE(reopened.findObject(child)->parentId == parent);
            check(reopened);
            REQUIRE(reopened.setParent(child, 0, true));
            check(reopened);
        }
    }
    // The root at zero could be preserved under a very distant parent, but a
    // descendant offset by one metre would be rounded back to zero.
    {
        Scene s;
        REQUIRE(s.setObjectTransform(1, {1e9f,0,0}, {}, {1,1,1}));
        auto child = s.addPrimitive(PrimitiveType::Cube, "Child");
        auto leaf = s.addPrimitive(PrimitiveType::Cube, "Leaf", {1,0,0});
        REQUIRE(s.setParent(leaf, child, false));
        auto bytes = io::serializeScene(s);
        REQUIRE(!s.setParent(child, 1, true));
        REQUIRE(io::serializeScene(s) == bytes);
        REQUIRE(s.setParent(leaf, 0, true));
        REQUIRE(s.setParent(child, 1, true));
    }
    // A singular imported parent, amplified shear and a parent too distant
    // for float positions must leave the document byte-for-byte unchanged.
    for (int mode = 0; mode < 3; ++mode) {
        Scene s;
        auto child = s.addPrimitive(PrimitiveType::Cube, "Child", {4,3,2});
        if (mode == 0) s.findObject(1)->scale.x = 0;
        if (mode == 1) REQUIRE(s.setObjectTransform(1, {}, {0,45,0}, {2e6f,1e6f,1e6f}));
        if (mode == 2) REQUIRE(s.setObjectTransform(1, {1e9f,0,0}, {}, {1,1,1}));
        auto bytes = io::serializeScene(s);
        REQUIRE(!s.setParent(child, 1, true));
        REQUIRE(io::serializeScene(s) == bytes);
    }
}

static void stackTransforms() {
    int cases = 0;
    float peak = 0;
    for (int type = 0; type < 9; ++type) {
        for (float scale : {-2.f, 2.f}) {
            for (int mode = -1; mode <= 3; ++mode) {
                Scene s;
                REQUIRE(s.setObjectTransform(1, {1,2,3}, {15,30,10}, {scale,1,1}));
                auto cutter = s.addPrimitive(PrimitiveType::Cube, "Operand", {1.25f,2,3});
                auto child = s.addPrimitive(PrimitiveType::Cube, "Child", {1,2,3});
                REQUIRE(s.setParent(child, 1, false));
                auto leaf = s.addPrimitive(PrimitiveType::Cube, "Leaf", {.25f,.4f,.6f});
                REQUIRE(s.setParent(leaf, child, false));
                s.activeObjectId = 1;
                auto step = s.addModifier(1, ModifierType(type));
                if (type == int(ModifierType::Boolean)) s.findModifier(1,step)->booleanTargetObjectId = cutter;
                const auto original = io::serializeScene(s);
                const auto before = s;
                std::optional<OriginMode> origin;
                if (mode >= 0) origin = OriginMode(mode);
                History h;
                h.push(s, "Original");
                REQUIRE(h.bakeAndTransform(s, origin));
                REQUIRE(h.count() == 2 && h.canUndo());
                REQUIRE(s.activeObject()->modifiers.empty());
                if (!origin) {
                    REQUIRE(s.activeObject()->rotationDeg.length() == 0);
                    REQUIRE((s.activeObject()->scale - Vec3{1,1,1}).length() == 0);
                }
                if (mode == 2) REQUIRE(s.worldMatrix(1).transformPoint({}).length() < 1e-5f);
                for (auto id : {1u,child,leaf}) {
                    const auto& a = before.ensureEvaluated(id);
                    const auto& b = s.ensureEvaluated(id);
                    REQUIRE(!a.evaluationFailed && !a.faces.empty());
                    REQUIRE(a.vertices.size() == b.vertices.size() && a.faces.size() == b.faces.size());
                    const auto m = before.worldMatrix(id), n = s.worldMatrix(id);
                    for (size_t i=0; i<a.vertices.size(); ++i) {
                        const auto d = (m.transformPoint(a.vertices[i].pos) - n.transformPoint(b.vertices[i].pos)).length();
                        REQUIRE(d <= 1e-5f);
                        peak = std::max(peak, d);
                    }
                    for (size_t i=0; i<a.faces.size(); ++i) {
                        auto loop = a.faces[i].verts;
                        if (id == 1 && !origin && scale < 0) std::reverse(loop.begin(),loop.end());
                        REQUIRE(loop == b.faces[i].verts && a.faces[i].materialIndex == b.faces[i].materialIndex);
                    }
                }
                auto result = io::serializeScene(s);
                History restored;
                REQUIRE(restored.decode(h.encode()));
                REQUIRE(restored.undo(s) && io::serializeScene(s) == original);
                REQUIRE(restored.redo(s) && io::serializeScene(s) == result);
                ++cases;
            }
        }
    }
    std::cout << "Combined stack transforms " << cases << " max world drift mm " << peak*1000 << '\n';

    for (int reason = 0; reason < 9; ++reason) {
        Scene s;
        auto child = s.addPrimitive(PrimitiveType::Cube, "Child");
        REQUIRE(s.setParent(child,1,false));
        s.activeObjectId = 1;
        auto first = s.addModifier(1, ModifierType::Array);
        s.addModifier(1, reason == 1 ? ModifierType::Boolean : ModifierType::Subdivision);
        if (reason == 0) s.findModifier(1, first)->enabled = false;
        if (reason == 1) s.activeObject()->modifiers.back().booleanTargetObjectId = 0;
        if (reason == 2) s.findObject(child)->locked = true;
        if (reason == 3) s.findObject(1)->locked = true;
        if (reason == 4) s.evaluationBudgetBytes = 1;
        if (reason == 5) {
            REQUIRE(s.setObjectTransform(1, {}, {}, {2,1,1}));
            REQUIRE(s.setObjectTransform(child, {}, {0,45,0}, {1,1,1}));
        }
        if (reason == 6) REQUIRE(s.beginSession(ModalOpType::Move, AxisLock::Free));
        if (reason == 7) REQUIRE(s.setObjectTransform(1, {1,2,3}, {10,20,30}, {2,1,1}));
        if (reason == 8) REQUIRE(s.setObjectTransform(1, {1e9f,0,0}, {}, {1,1,1}));
        History h(reason == 7 ? 1 : 128);
        h.push(s,"Before");
        const auto original = io::serializeScene(s), history = h.encode();
        const std::optional<OriginMode> origin = reason == 8 ? std::optional(OriginMode::WorldOrigin) : std::nullopt;
        REQUIRE(!h.bakeAndTransform(s, origin));
        REQUIRE(io::serializeScene(s) == original && h.encode() == history);
    }
}

static void circularCutters() {
    Scene s;
    for (int i=2; i<=5; ++i)
        REQUIRE(s.addPrimitive(PrimitiveType::Cube, "Cutter", {.15f*i, .5f, 0}) == unsigned(i));
    auto link = [&](uint32_t owner, uint32_t target) {
        auto id = s.addModifier(owner, ModifierType::Boolean);
        s.findModifier(owner,id)->booleanTargetObjectId = target;
        return id;
    };
    // A diamond with a shared cutter at object 3 is legal.
    link(1,2);
    link(2,3);
    link(1,4);
    link(4,3);
    REQUIRE(s.validBooleanTarget(5,1));
    REQUIRE(!s.validBooleanTarget(3,1));
    auto back = link(3,1); // legacy file with a cycle
    REQUIRE(!s.validBooleanTarget(5,1));
    REQUIRE(io::saveProject(s, "circular.tmesh"));
    uint32_t order[] = {1,2,3,4};
    do {
        Scene t;
        REQUIRE(io::loadProject("circular.tmesh",t));
        for (auto id : order) {
            auto* obj = t.findObject(id);
            const auto& mesh = t.ensureEvaluated(id);
            REQUIRE(mesh.evaluationFailed && obj->circularDependency);
            REQUIRE(obj->failedModifierId == obj->modifiers.front().id);
            REQUIRE(mesh.faces.size()==6 && mesh.vertices.size()==8);
            REQUIRE(!t.applyModifier(id, obj->failedModifierId));
        }
        REQUIRE(!io::exportSTL(t, "circular.stl"));
        t.findModifier(3,back)->enabled = false;
        t.markObjectAndDependentsDirty(3);
        REQUIRE(t.validBooleanTarget(5,1));
        REQUIRE(!t.validBooleanTarget(3,1));
        for (auto id : order) {
            REQUIRE(!t.ensureEvaluated(id).evaluationFailed);
            REQUIRE(!t.findObject(id)->circularDependency && !t.findObject(id)->failedModifierId);
        }
        REQUIRE(io::exportSTL(t, "resolved.stl"));
    } while (std::next_permutation(order,order+4));
}

static void dependencies() {
    Scene scene;
    auto b = scene.addPrimitive(PrimitiveType::Cube, "B", {.25f, .5f, 0});
    auto c = scene.addPrimitive(PrimitiveType::Cube, "C", {.5f, .5f, 0});
    auto m = scene.addModifier(1, ModifierType::Boolean);
    scene.findModifier(1, m)->booleanTargetObjectId = b;
    m = scene.addModifier(b, ModifierType::Boolean);
    scene.findModifier(b, m)->booleanTargetObjectId = c;
    REQUIRE(!scene.validBooleanTarget(c, 1));
    REQUIRE(std::abs(scene.ensureEvaluated(1).signedVolume() - .75) < 1e-5);
    scene.setObjectTransform(c, {5, .5f, 0}, {}, {1, 1, 1});
    REQUIRE(std::abs(scene.ensureEvaluated(1).signedVolume() - .25) < 1e-5);
    REQUIRE(!scene.applyTransforms(1));
    scene.findObject(b)->locked = true;
    REQUIRE(!scene.deleteObject(b) && !scene.addModifier(b, ModifierType::Array));
    scene.findObject(b)->locked = false;
    scene.findModifier(b, m)->enabled = false;
    REQUIRE(!scene.applyModifier(b, m));
    Scene tree;
    for (unsigned i = 2; i <= 65; ++i) {
        tree.addPrimitive(PrimitiveType::Cube, "child", {1, 0, 0});
        REQUIRE(tree.setParent(i, i - 1, false));
    }
    REQUIRE(!tree.setParent(1, 65, false));
    Scene invalid = tree;
    invalid.findObject(1)->parentId = 65;
    REQUIRE(!io::saveProject(invalid, "cycle.tmesh"));

    Scene merge;
    auto second = merge.addPrimitive(PrimitiveType::Cube, "Second");
    auto third = merge.addPrimitive(PrimitiveType::Cube, "Third");
    REQUIRE(merge.setParent(third, 1, false));
    merge.findObject(third)->locked = true;
    REQUIRE(!merge.mergeObjects(second, 1));
    REQUIRE(merge.objects.size() == 3 && merge.findObject(second)->baseMesh.faces.size() == 6);
    merge.findObject(third)->locked = false;
    REQUIRE(merge.mergeObjects(second, 1) == second);
    REQUIRE(merge.objects.size() == 2 && merge.findObject(second)->baseMesh.faces.size() == 12);
    REQUIRE(!merge.setObjectTransform(second, {}, {}, {1,0,1}));
    REQUIRE(std::abs(tree.worldMatrix(65).transformPoint({}).x - 64) < 1e-4);
}

static void exchange() {
    Scene s, t;
    s.activeObject()->visible = false;
    REQUIRE(!io::exportOBJ(s, "empty.obj") && !io::exportGLB(s, "empty.glb") &&
            !io::exportSTL(s, "empty.stl"));
    s.activeObject()->visible = true;
    std::filesystem::create_directories("blocked.mtl");
    REQUIRE(!io::exportOBJ(s, "blocked.obj"));
    REQUIRE(!io::importModel("broken.tmesh", s, false));
    REQUIRE(s.objects.size() == 1);
    s.activeObject()->scale = {-.02f, .02f, .02f};
    REQUIRE(io::exportSTL(s, "print.stl", true));
    std::ifstream file("print.stl", std::ios::binary);
    file.seekg(96);
    float x = 0;
    file.read(reinterpret_cast<char *>(&x), 4);
    REQUIRE(std::abs(std::abs(x) - 10.f) < 1e-5);
    REQUIRE(io::importSTL("print.stl", t, false));
    REQUIRE(std::abs(t.activeObject()->baseMesh.bounds().size().x - .02f) < 1e-6);
    REQUIRE(io::exportOBJ(s, "reflection.obj"));
    REQUIRE(io::importOBJ("reflection.obj", t, false));
    REQUIRE(t.activeObject()->baseMesh.signedVolume() > 0);
    auto &mesh = s.activeObject()->baseMesh;
    mesh.projectUVs(UVProjection::Box, 1);
    auto split = mesh.buildSplitRenderMesh();
    for (size_t i = 0; i < split.indices.size(); i += 3) {
        Vec2 a = split.vertices[split.indices[i]].uv;
        REQUIRE(std::abs((split.vertices[split.indices[i + 1]].uv - a)
                             .cross(split.vertices[split.indices[i + 2]].uv - a)) > 1e-6f);
    }
    s.activeObject()->markDirty();
    REQUIRE(io::exportGLB(s, "seams.glb"));
    REQUIRE(io::importGLB("seams.glb", t, false));
    REQUIRE(t.activeObject()->baseMesh.vertices.size() == 8);
    REQUIRE(t.activeObject()->baseMesh.buildSplitRenderMesh().vertices.size() == 24);
    auto &face = mesh.faces.front();
    face.corners.front().normal = {1,0,0};
    face.corners.front().tangent = {0,1,0,1};
    Mesh merged;
    merged.append(mesh, Mat4::scale({-2,1,1}), 0);
    auto &mirrored = merged.faces.front();
    REQUIRE(mirrored.verts.back() == face.verts.front());
    REQUIRE(mirrored.corners.size() == face.verts.size());
    REQUIRE(mirrored.corners.back().normal.x == -1);
    REQUIRE(mirrored.corners.back().tangent.w == -1);
    REQUIRE(mirrored.corners.back().uv.x == face.corners.front().uv.x);
    mirrored.reverseWinding();
    REQUIRE(mirrored.corners.front().normal.x == 1);
    REQUIRE(mirrored.corners.front().tangent.w == 1);

    Scene bounded;
    bounded.evaluationBudgetBytes = 1024;
    auto id = bounded.addModifier(1, ModifierType::Array);
    REQUIRE(bounded.ensureEvaluated(1).evaluationFailed);
    REQUIRE(!bounded.applyModifier(1, id));
    REQUIRE(bounded.activeObject()->modifiers.size() == 1);
    REQUIRE(bounded.activeObject()->baseMesh.faces.size() == 6);
    auto m = makeCube();
    std::reverse(m.faces[0].verts.begin(), m.faces[0].verts.end());
    m.markTopologyDirty();
    REQUIRE(!m.diagnose().watertight);
}

static void extrusionLimits() {
    for (int mode=0; mode<=2; ++mode) {
        for (float invalid : {0.f, NAN, INFINITY, 1e-30f}) {
            Scene live;
            REQUIRE(live.beginSession(ModalOpType::Extrude, AxisLock::Free));
            auto update = [&](float value) { return live.updateModalOpSession(value,0,mode,false,AxisLock::Free); };
            REQUIRE(!update(invalid));
            REQUIRE(update(.3f));
            REQUIRE(!update(invalid));
            REQUIRE(live.activeObject()->baseMesh.faces.size()==6 && !live.session.previewValid);
            REQUIRE(update(.2f));
            REQUIRE(live.activeObject()->baseMesh.faces.size()==10);
            REQUIRE(!update(invalid));
            REQUIRE(live.commitSession().empty());
            REQUIRE(live.activeObject()->baseMesh.diagnose().watertight);
            REQUIRE(live.activeObject()->baseMesh.faces.size()==6);
        }
    }
    for (int axis=0; axis<3; ++axis) {
        auto cube = makeCube();
        cube.recomputeNormals();
        for (auto& f : cube.faces)
            f.selected = std::abs(axis==0 ? f.normal.x : axis==1 ? f.normal.y : f.normal.z)>.99f;
        REQUIRE(ops::extrudeFaces(cube,.2f,AxisLock::Free,ops::ExtrudeMode::Region).ok);
        REQUIRE(cube.faces.size()==14 && cube.diagnose().watertight);
        REQUIRE(std::abs(cube.signedVolume()-1.4)<1e-5);
    }
    auto plane = makePlane(1,1);
    plane.faces[0].selected = true;
    for (auto mode : {ops::ExtrudeMode::Region,ops::ExtrudeMode::Individual})
        REQUIRE(!ops::extrudeFaces(plane,.5f,AxisLock::X,mode).ok);
    auto e = plane.edges()[0];
    plane.setEdgeSelected(e.v0,e.v1,true);
    REQUIRE(!ops::extrudeEdges(plane,{}).ok);
    REQUIRE(!ops::extrudeEdges(plane,plane.vertices[e.v1].pos-plane.vertices[e.v0].pos).ok);
    REQUIRE(plane.vertices.size()==4 && plane.faces.size()==1);
    std::cout<<"Independent opposing regions, tangent edges, invalid preview recovery and commit refusals passed\n";
}

static void extrusionPreviews() {
    for (int mode = 0; mode <= 2; ++mode) {
        Scene base;
        REQUIRE(base.setObjectTransform(1, {2, -3, 1}, {17, 31, 48}, {-2, .6f, 3}));
        auto live = base;
        REQUIRE(live.beginSession(ModalOpType::Extrude, AxisLock::Free));
        for (int i = 0; i < 120; ++i) {
            const float distance = (i % 2 ? -1.f : 1.f) * (.01f + i * .002f);
            auto fresh = base;
            const AxisLock axis = i < 60 ? AxisLock::Free : AxisLock::Y;
            const int style = i < 90 ? mode : (mode + 1) % 3;
            REQUIRE(fresh.beginSession(ModalOpType::Extrude, axis));
            REQUIRE(fresh.updateModalOpSession(distance, 0, style, false, axis));
            auto version = live.activeObject()->baseMesh.geometryVersion();
            REQUIRE(live.updateModalOpSession(distance, 0, style, false, axis));
            REQUIRE(!live.session.extrusion.empty());
            auto& a = live.activeObject()->baseMesh;
            auto& b = fresh.activeObject()->baseMesh;
            if (i != 0 && i != 60 && i != 90) REQUIRE(a.geometryVersion() == version + 1);
            REQUIRE(a.faces.size() == b.faces.size() && a.vertices.size() == b.vertices.size());
            for (size_t j = 0; j < a.faces.size(); ++j) REQUIRE(a.faces[j].verts == b.faces[j].verts);
            for (size_t j = 0; j < a.vertices.size(); ++j) {
                REQUIRE((a.vertices[j].pos - b.vertices[j].pos).length() < 1e-6f);
                REQUIRE((a.vertices[j].normal - b.vertices[j].normal).length() < 1e-6f);
            }
        }
        REQUIRE(live.cancelSession());
        REQUIRE(live.activeObject()->baseMesh.faces.size() == 6);
    }
    std::cout << "360 absolute extrusion previews matched fresh operations\n";
}

static void sharedSceneBudget() {
    // One 36-triangle array fits. Two such arrays must compete for the same
    // 60-unit scene allowance, regardless of evaluation order or prior caches.
    Scene scene;
    scene.evaluationBudgetBytes = 60 * 768;
    const auto stack = scene.addModifier(1, ModifierType::Array);
    REQUIRE(scene.ensureEvaluated(1).triangleCount() == 36);
    const auto copy = scene.duplicateObject(1);
    REQUIRE(scene.findObject(copy)->evaluatedMesh.faces.empty());
    for (auto id : {copy, 1u}) {
        REQUIRE(scene.ensureEvaluated(id).evaluationFailed);
        REQUIRE(scene.findObject(id)->budgetLimited);
        REQUIRE(scene.ensureEvaluated(id).triangleCount() == 12);
    }
    REQUIRE(!scene.applyModifier(1, stack));
    REQUIRE(!io::exportGLB(scene, "over-budget.glb"));
    REQUIRE(io::saveProject(scene, "over-budget.tmesh"));
    Scene restored;
    restored.evaluationBudgetBytes = 60 * 768;
    REQUIRE(io::loadProject("over-budget.tmesh", restored));
    for (auto id : {1u, copy}) {
        REQUIRE(restored.ensureEvaluated(id).evaluationFailed);
        REQUIRE(restored.findObject(id)->budgetLimited);
        REQUIRE(restored.findObject(id)->modifiers.size() == 1);
    }
    restored.evaluationBudgetBytes = 72 * 768;
    REQUIRE(restored.totalTriangles() == 72);
    REQUIRE(!restored.findObject(1)->budgetLimited && !restored.findObject(copy)->budgetLimited);
    restored.evaluationBudgetBytes = 60 * 768;
    REQUIRE(restored.totalTriangles() == 24);
    REQUIRE(restored.deleteObject(copy));
    REQUIRE(restored.ensureEvaluated(1).triangleCount() == 36);
    REQUIRE(restored.applyModifier(1, stack));
    REQUIRE(restored.activeObject()->modifiers.empty());
    REQUIRE(io::exportGLB(restored, "within-budget.glb"));

    // A hidden operand still costs memory. Removing its live stack must
    // release the unused expansion allowance without deleting its geometry.
    scene.findObject(copy)->visible = false;
    REQUIRE(scene.ensureEvaluated(1).evaluationFailed);
    REQUIRE(scene.removeModifier(copy, scene.findObject(copy)->modifiers[0].id));
    REQUIRE(!scene.ensureEvaluated(1).evaluationFailed);
    scene.evaluationBudgetBytes = 47 * 768;
    REQUIRE(scene.ensureEvaluated(1).evaluationFailed);
    scene.evaluationBudgetBytes = 48 * 768;
    REQUIRE(!scene.ensureEvaluated(1).evaluationFailed);
    std::cout << "Scene budget, hidden geometry, cold load and recovery passed\n";
}

static void weldScopes() {
    const auto identity = Mat4::identity();
    ops::WeldReport report;
    Mesh small = makeCube(.010f);
    for (auto& v : small.vertices) v.selected = false;
    REQUIRE(!ops::weldByDistance(small,.02f,false,identity,report).ok);
    small.vertices[0].selected = true;
    REQUIRE(!ops::weldByDistance(small,.02f,false,identity,report).ok);
    REQUIRE(!ops::weldByDistance(small,.02f,true,identity,report).ok);
    REQUIRE(report.lostFaces==6 && report.lostCorners==24 && report.lostVertices==8);
    REQUIRE(small.vertices.size()==8 && small.faces.size()==6 && small.diagnose().watertight);
    for (float bad : {0.f, -1.f, NAN, INFINITY, 1e-38f})
        REQUIRE(!ops::weldByDistance(small,bad,true,identity,report).ok);
    // Identical geometry with a UV seam and conflicting edge tags.
    Mesh split;
    split.addVertex({0,0,0},true,{0,0});
    split.addVertex({1,0,0},false,{1,0});
    split.addVertex({1,1,0},false,{1,1});
    split.addVertex({.0006f,0,0},true,{.3f,.3f});
    split.addVertex({1,1,0},false,{.7f,.7f});
    split.addVertex({0,1,0},false,{0,1});
    split.addFace({0,1,2});
    split.addFace({3,4,5});
    split.setEdgeSharp(3,5,true);
    split.setEdgeCrease(3,4,.75f);
    split.setEdgeCrease(0,2,.25f);
    auto selected = split;
    REQUIRE(!ops::weldByDistance(selected,.001f,false,Mat4::scale({2,1,1}),report).ok);
    REQUIRE(ops::weldByDistance(selected,.001f,false,Mat4::translate({1e8f,0,0}),report).ok);
    REQUIRE(report.merged==1 && report.lostVertices==1 && selected.vertices.size()==5);
    REQUIRE(selected.vertices[1].pos.x==1);
    REQUIRE(ops::weldByDistance(split,.001f,true,identity,report).ok);
    REQUIRE(report.merged==2 && report.examples.size()==2 && report.lostCorners==0);
    REQUIRE(report.lostCreases==1 && !report.lostSharp && split.isEdgeSharp(0,3));
    REQUIRE(split.edgeCrease(0,2)==.75f && split.faces[1].corners.at(0).uv.x==.3f);
    REQUIRE(split.faces[1].corners.at(1).uv.x==.7f && split.vertices[0].uv.x==0);
    // Compare grid survivors against a separate quadratic reference across
    // negative coordinates, threshold ties, chains and mixed scopes.
    uint32_t seed = 11;
    auto random = [&]() { seed = 1664525u*seed + 1013904223u; return seed>>16; };
    for(int trial=0;trial<400;++trial) {
        auto m = makeCube();
        for(auto& v : m.vertices) v.selected = false;
        bool all = trial%2;
        auto radius = (trial%8+1)*.015625f;
        std::vector<uint32_t> survivors;
        uint32_t merged = 0;
        for (int i=0;i<96;++i) {
            Vec3 p{(int(random()%65)-32)*.015625f,(int(random()%13)-6)*.015625f,0};
            auto k = m.addVertex(p,(random()%3)!=0);
            m.addFace({0,1,k});
            if (!all && !m.vertices[k].selected) continue;
            bool merge = false;
            for(auto j : survivors) if((m.vertices[j].pos-p).lengthSq()<=radius*radius) { merge=true; break; }
            if(merge) ++merged;
            else survivors.push_back(k);
        }
        auto result = ops::weldByDistance(m,radius,all,identity,report);
        REQUIRE(result.ok==(merged!=0) && merged==report.merged && m.vertices.size()==104-merged);
    }
    std::cout<<"Weld scopes, empty result, world distance, UV seams, tags and 400 reference comparisons passed\n";
}

int main() {
    weldScopes();
    sharedSceneBudget();
    extrusionPreviews();
    extrusionLimits();
    durableProjects();
    transformAndCancel();
    nestedKeepWorld();
    stackTransforms();
    dependencies();
    circularCutters();
    exchange();
}
