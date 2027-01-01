#include "thumbmesh/history.hpp"
#include "thumbmesh/io.hpp"
#include "thumbmesh/math.hpp"
#include "thumbmesh/mesh.hpp"
#include "thumbmesh/modifiers.hpp"
#include "thumbmesh/ops.hpp"
#include "thumbmesh/picking.hpp"
#include "thumbmesh/primitives.hpp"
#include "thumbmesh/scene.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>

using namespace tmesh;

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::cerr << "FAIL at line " << __LINE__ << ": " #cond "\n"; \
        ++g_failed; \
        return; \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    int before = g_failed; \
    fn(); \
    if (g_failed == before) { ++g_passed; std::cout << "[PASS] " #fn "\n"; } \
    else { std::cout << "[FAIL] " #fn "\n"; } \
} while (0)

void testMath() {
    Vec3 a(1, 2, 3), b(4, 5, 6);
    CHECK(std::fabs(a.dot(b) - 32.0f) < 1e-5f);
    Vec3 c = a.cross(b);
    CHECK(std::fabs(c.x - (-3.0f)) < 1e-5f && std::fabs(c.y - 6.0f) < 1e-5f && std::fabs(c.z - (-3.0f)) < 1e-5f);

    Mat4 trs = Mat4::trs({1, 2, 3}, Quat::fromEulerDegrees({0, 90, 0}), {2, 2, 2});
    Mat4 inv = trs.inverse();
    Mat4 id = trs * inv;
    for (int r = 0; r < 4; ++r)
        for (int col = 0; col < 4; ++col)
            CHECK(std::fabs(id(r, col) - (r == col ? 1.0f : 0.0f)) < 1e-4f);

    CHECK(std::fabs(snapScalar(1.13f, 0.25f) - 1.25f) < 1e-5f);
    CHECK(std::fabs(snapAngleDeg(41.0f, 15.0f) - 45.0f) < 1e-5f);
}

void testPrimitives() {
    for (int i = 0; i <= 6; ++i) {
        Mesh m = makePrimitive(static_cast<PrimitiveType>(i));
        CHECK(m.isValid());
        CHECK(m.vertices.size() >= 4);
        CHECK(m.faces.size() >= 4);
        auto tris = m.triangulate();
        CHECK(!tris.empty());
    }
    Mesh cube = makeCube(2.0f);
    CHECK(cube.vertices.size() == 8);
    CHECK(cube.faces.size() == 6);
    CHECK(cube.quadCount() == 6);
    CHECK(cube.edges().size() == 12);
    CHECK(std::fabs(cube.signedVolume() - 8.0f) < 1e-3f);
}

void testExtrudeAndInset() {
    Mesh cube = makeCube(1.0f);
    cube.faces[4].selected = true; // top face (+Y)
    auto r1 = ops::extrudeFaces(cube, 0.5f);
    CHECK(r1.ok);
    CHECK(cube.isValid());
    CHECK(cube.faces.size() == 10); // 6 original + 4 side walls
    CHECK(cube.vertices.size() == 12); // 8 + 4
    CHECK(std::fabs(cube.signedVolume() - 1.5f) < 1e-3f);

    // Now inset the still-selected top face
    auto r2 = ops::insetFaces(cube, 0.35f);
    CHECK(r2.ok);
    CHECK(cube.isValid());
    CHECK(cube.faces.size() == 14);
}

void testBevelAndLoopCut() {
    Mesh cube = makeCube(1.0f);
    cube.ensureTopology();
    // Loop cut across one edge -> adds 4 quads to cube (6 -> 10 faces)
    auto lc = ops::loopCut(cube, 0, 0.5f);
    CHECK(lc.ok);
    CHECK(cube.isValid());
    CHECK(cube.faces.size() == 10);
    CHECK(cube.quadCount() == 10);

    // Select 1 edge on a fresh cube and bevel with 2 segments
    Mesh c2 = makeCube(1.0f);
    c2.ensureTopology();
    const auto& e0 = c2.edges()[0];
    c2.setEdgeSelected(e0.v0, e0.v1, true);
    auto bv = ops::bevelEdges(c2, 0.12f, 2);
    CHECK(bv.ok);
    CHECK(c2.isValid());
    CHECK(c2.faces.size() > 6);
}

void testCatmullClarkAndTopologySelect() {
    Mesh cube = makeCube(1.0f);
    auto r = ops::subdivideCatmullClark(cube, 1);
    CHECK(r.ok);
    CHECK(cube.isValid());
    CHECK(cube.faces.size() == 24);
    CHECK(cube.quadCount() == 24);
    CHECK(cube.vertices.size() == 26); // 8 + 6 + 12

    auto r2 = ops::subdivideCatmullClark(cube, 1);
    CHECK(r2.ok);
    CHECK(cube.faces.size() == 96);
    CHECK(cube.quadCount() == 96);

    cube.ensureTopology();
    auto loop = ops::selectEdgeLoop(cube, 0, false);
    CHECK(loop.ok && loop.affectedCount >= 4);
    auto ring = ops::selectEdgeRing(cube, 0, false);
    CHECK(ring.ok && ring.affectedCount >= 4);
}

void testMergeBridgeDelete() {
    Mesh cube = makeCube(1.0f);
    cube.vertices[0].selected = true;
    cube.vertices[1].selected = true;
    auto mg = ops::mergeSelectedVertices(cube, -1.0f);
    CHECK(mg.ok);
    CHECK(cube.isValid());
    CHECK(cube.vertices.size() == 7);

    Mesh p1 = makePlane(1.0f, 1);
    Mesh p2 = makePlane(1.0f, 1);
    p1.append(p2, Mat4::translate({2.0f, 0.0f, 0.0f}));
    p1.ensureTopology();
    p1.setEdgeSelected(1, 3, true);
    p1.setEdgeSelected(4, 6, true);
    auto br = ops::bridgeSelectedEdges(p1);
    CHECK(br.ok);
    CHECK(p1.faces.size() == 3);

    p1.clearSelection();
    p1.faces[0].selected = true;
    auto del = ops::deleteSelection(p1, SelectMode::Face);
    CHECK(del.ok && p1.faces.size() == 2);
}

void testModifiersAndBooleanCSG() {
    Mesh cube = makeCube(1.0f);

    // Mirror X
    Mesh half = makeCube(1.0f);
    for (auto& v : half.vertices) v.pos.x += 0.5f;
    Mesh mir = applyMirrorModifier(half, true, false, false, true, 0.01f);
    CHECK(mir.isValid());
    CHECK(mir.bounds().min.x < -0.9f && mir.bounds().max.x > 0.9f);

    // Array
    Mesh arr = applyArrayModifier(cube, 4, {1.5f, 0, 0}, {0, 15, 0});
    CHECK(arr.isValid());
    CHECK(arr.faces.size() == 24);

    // Boolean Subtract / Union / Intersect
    Mesh cutter = makeCube(0.8f);
    for (auto& v : cutter.vertices) v.pos += Vec3{0.35f, 0.35f, 0.35f};
    Mesh sub = computeBooleanCSG(cube, cutter, BooleanOp::Subtract);
    CHECK(sub.isValid() && !sub.faces.empty());
    CHECK(std::fabs(sub.signedVolume()) < std::fabs(cube.signedVolume()));

    Mesh uni = computeBooleanCSG(cube, cutter, BooleanOp::Union);
    CHECK(uni.isValid() && uni.signedVolume() > cube.signedVolume());

    Mesh inter = computeBooleanCSG(cube, cutter, BooleanOp::Intersect);
    CHECK(inter.isValid() && inter.signedVolume() > 0.01f && inter.signedVolume() < cube.signedVolume());
}

void testSceneHistoryAndPicking() {
    Scene scene;
    History history(32);
    history.push(scene, "Initial");

    uint32_t cyl = scene.addPrimitive(PrimitiveType::Cylinder, "Column", {1.5f, 0.6f, 0.0f});
    history.push(scene, "Add Cylinder");
    CHECK(scene.objects.size() == 2);

    uint32_t modId = scene.addModifier(cyl, ModifierType::Subdivision);
    CHECK(modId != 0);
    CHECK(scene.ensureEvaluated(cyl).faces.size() > scene.findObject(cyl)->baseMesh.faces.size());

    CHECK(history.undo(scene));
    CHECK(scene.objects.size() == 1);
    CHECK(history.redo(scene));
    CHECK(scene.objects.size() == 2);

    // Picking straight down center at Hero Cube
    Mat4 view = Mat4::lookAt({0, 1.5f, 4.0f}, {0, 0.5f, 0}, {0, 1, 0});
    Mat4 proj = Mat4::perspective(45.0f * kDegToRad, 1.0f, 0.1f, 100.0f);
    Mat4 vp = proj * view;
    scene.activeObjectId = scene.objects[0].id;
    auto pick = pickScene(scene, {500, 500}, 1000, 1000, vp, SelectMode::Face, 36.0f);
    CHECK(pick.hit);
    CHECK(pick.objectId == scene.objects[0].id);

    auto pickVert = pickScene(scene, {500, 500}, 1000, 1000, vp, SelectMode::Vertex, 400.0f);
    CHECK(pickVert.hit && pickVert.elementType == SelectMode::Vertex);

    SnapConfig snapCfg;
    snapCfg.gridStep = 0.25f;
    bool snapped = false;
    Vec3 sp = snapPosition(scene, {0.14f, 0.61f, -0.12f}, snapCfg, 0, &snapped);
    CHECK(snapped);
    CHECK(std::fabs(sp.x - 0.25f) < 1e-4f || std::fabs(sp.x) < 1e-4f);
}

void testIOFormats() {
    auto tmpDir = std::filesystem::temp_directory_path();
    std::string tmPath = (tmpDir / "thumbmesh_test.tmesh").string();
    std::string histPath = (tmpDir / "thumbmesh_test.hist").string();
    std::string objPath = (tmpDir / "thumbmesh_test.obj").string();
    std::string glbPath = (tmpDir / "thumbmesh_test.glb").string();

    Scene s;
    s.name = "Prop Crate";
    s.addPrimitive(PrimitiveType::Torus, "Handle", {0, 1.2f, 0});
    s.addModifier(s.activeObjectId, ModifierType::Array);

    // Native .tmesh round-trip
    CHECK(io::saveProject(s, tmPath));
    Scene sLoaded;
    CHECK(io::loadProject(tmPath, sLoaded));
    CHECK(sLoaded.name == "Prop Crate");
    CHECK(sLoaded.objects.size() == 2);
    CHECK(sLoaded.objects[1].modifiers.size() == 1);

    // History persistence round-trip
    History h;
    h.push(s, "Step 1");
    s.addPrimitive(PrimitiveType::Sphere, "Ball");
    h.push(s, "Step 2");
    CHECK(h.saveToFile(histPath));
    History h2;
    CHECK(h2.loadFromFile(histPath));
    CHECK(h2.count() == 2 && h2.canUndo());

    // OBJ + MTL round-trip
    CHECK(io::exportOBJ(s, objPath));
    Scene sObj;
    CHECK(io::importOBJ(objPath, sObj));
    CHECK(!sObj.objects.empty());
    CHECK(sObj.totalTriangles() > 0);

    // GLB round-trip
    CHECK(io::exportGLB(s, glbPath));
    Scene sGlb;
    CHECK(io::importGLB(glbPath, sGlb));
    CHECK(!sGlb.objects.empty());
    CHECK(sGlb.totalTriangles() > 0);

    std::filesystem::remove(tmPath);
    std::filesystem::remove(histPath);
    std::filesystem::remove(objPath);
    std::filesystem::remove((tmpDir / "thumbmesh_test.mtl").string());
    std::filesystem::remove(glbPath);
}

int main() {
    RUN_TEST(testMath);
    RUN_TEST(testPrimitives);
    RUN_TEST(testExtrudeAndInset);
    RUN_TEST(testBevelAndLoopCut);
    RUN_TEST(testCatmullClarkAndTopologySelect);
    RUN_TEST(testMergeBridgeDelete);
    RUN_TEST(testModifiersAndBooleanCSG);
    RUN_TEST(testSceneHistoryAndPicking);
    RUN_TEST(testIOFormats);

    std::cout << "\nResults: " << g_passed << " passed, " << g_failed << " failed.\n";
    return g_failed == 0 ? 0 : 1;
}
