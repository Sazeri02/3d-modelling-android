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
#include <fstream>
#include <iostream>
#include <limits>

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

void testMathFull() {
    Vec3 a(1, 2, 3), b(4, 5, 6);
    CHECK(std::fabs(a.dot(b) - 32.0f) < 1e-5f);
    Vec3 c = a.cross(b);
    CHECK(std::fabs(c.x - (-3.0f)) < 1e-5f && std::fabs(c.y - 6.0f) < 1e-5f && std::fabs(c.z - (-3.0f)) < 1e-5f);

    // TRS matrix inverse & decompose round-trip
    Vec3 t0{1.5f, -2.25f, 3.75f};
    Vec3 euler0{25.0f, -60.0f, 15.0f};
    Vec3 s0{1.5f, 2.0f, 0.75f};
    Quat q0 = Quat::fromEulerDegrees(euler0);
    Mat4 trs = Mat4::trs(t0, q0, s0);
    Mat4 inv = trs.inverse();
    Mat4 id = trs * inv;
    for (int r = 0; r < 4; ++r)
        for (int col = 0; col < 4; ++col)
            CHECK(std::fabs(id(r, col) - (r == col ? 1.0f : 0.0f)) < 1e-4f);

    Vec3 t1, s1; Quat q1;
    trs.decomposeTRS(t1, q1, s1);
    CHECK((t1 - t0).length() < 1e-4f);
    CHECK((s1 - s0).length() < 1e-4f);
    Vec3 euler1 = q1.toEulerDegrees();
    Quat qRebuilt = Quat::fromEulerDegrees(euler1);
    Vec3 probe{0.7f, -1.2f, 2.3f};
    CHECK((q0.rotate(probe) - qRebuilt.rotate(probe)).length() < 1e-3f);

    // Gimbal lock Euler round-trip (+90 deg X)
    Quat qGimbal = Quat::fromEulerDegrees({90.0f, 37.0f, 12.0f});
    Quat qGimbalRt = Quat::fromEulerDegrees(qGimbal.toEulerDegrees());
    CHECK((qGimbal.rotate(probe) - qGimbalRt.rotate(probe)).length() < 1e-3f);

    // Ortho projection & ray-AABB & ray-plane
    Mat4 orth = Mat4::ortho(-2, 2, -2, 2, -10, 10);
    Vec3 pClip = orth.transformPoint({1.0f, -1.0f, 0.0f});
    CHECK(std::fabs(pClip.x - 0.5f) < 1e-4f && std::fabs(pClip.y - (-0.5f)) < 1e-4f);

    AABB box;
    box.expand({-1, -1, -1}); box.expand({1, 1, 1});
    float tMin = 0, tMax = 0;
    CHECK(box.intersectsRay({{0, 0, 5}, {0, 0, -1}}, tMin, tMax));
    CHECK(std::fabs(tMin - 4.0f) < 1e-4f && std::fabs(tMax - 6.0f) < 1e-4f);
    CHECK(!box.intersectsRay({{3, 0, 5}, {0, 0, -1}}, tMin, tMax));

    float pt = 0; Vec3 phit;
    CHECK(rayPlaneIntersect({{0, 3, 0}, {0, -1, 0}}, {0, 0, 0}, {0, 1, 0}, pt, phit));
    CHECK(std::fabs(pt - 3.0f) < 1e-4f && phit.length() < 1e-4f);

    CHECK(std::fabs(snapScalar(1.13f, 0.25f) - 1.25f) < 1e-5f);
    CHECK(std::fabs(snapAngleDeg(41.0f, 15.0f) - 45.0f) < 1e-5f);
}

void testAllPrimitivesWatertightAndTopology() {
    for (int i = 0; i <= 10; ++i) {
        auto pt = static_cast<PrimitiveType>(i);
        Mesh m = makePrimitive(pt);
        MeshDiagnostics d = m.diagnose();
        CHECK(d.valid);
        CHECK(!d.hasNaN);
        CHECK(d.manifold);
        CHECK(d.surfaceArea > 0.01f);
        auto split = m.buildSplitRenderMesh();
        CHECK(!split.indices.empty());

        if (pt == PrimitiveType::Plane) {
            CHECK(!d.watertight);
            CHECK(d.boundaryEdgeCount > 0);
        } else {
            CHECK(d.watertight);
            CHECK(d.boundaryEdgeCount == 0);
            CHECK(d.nonManifoldEdgeCount == 0);
            CHECK(d.signedVolume > 0.01f);
            int expectedEuler = (pt == PrimitiveType::Torus || pt == PrimitiveType::Tube) ? 0 : 2;
            CHECK(d.eulerCharacteristic == expectedEuler);
        }
    }

    Mesh cube = makeCube(2.0f);
    CHECK(cube.vertices.size() == 8);
    CHECK(cube.faces.size() == 6);
    CHECK(cube.quadCount() == 6);
    CHECK(cube.edges().size() == 12);
    CHECK(std::fabs(cube.signedVolume() - 8.0f) < 1e-3f);
    CHECK(std::fabs(cube.surfaceArea() - 24.0f) < 1e-3f);
}

void testConcaveQuadRepairAndNegativeAppend() {
    // Concave boomerang quad: area should equal 0.5 (outer triangle 1.0 minus inner cutout 0.5)
    Mesh boom;
    boom.addVertex({0.0f, 0.0f, 0.0f});
    boom.addVertex({2.0f, 0.0f, 0.0f});
    boom.addVertex({0.5f, 0.0f, -0.5f}); // reflex concave vertex!
    boom.addVertex({0.0f, 0.0f, -2.0f});
    boom.addFace({0, 1, 2, 3});
    auto tris = boom.triangulate();
    CHECK(tris.size() == 2);
    float triAreaSum = 0.0f;
    for (const auto& t : tris) {
        Vec3 e1 = boom.vertices[t.v1].pos - boom.vertices[t.v0].pos;
        Vec3 e2 = boom.vertices[t.v2].pos - boom.vertices[t.v0].pos;
        Vec3 cr = e1.cross(e2);
        CHECK(cr.y > 0.0f); // both triangles must preserve CCW upward normal!
        triAreaSum += 0.5f * cr.length();
    }
    CHECK(std::fabs(triAreaSum - boom.computeFaceArea(0)) < 1e-3f);

    // Negative determinant append flips winding automatically to stay positive volume
    Mesh dst;
    Mesh c = makeCube(1.0f);
    dst.append(c, Mat4::scale({-1.0f, 1.0f, 1.0f}));
    CHECK(dst.signedVolume() > 0.99f);

    // Repair removes NaNs and degenerate faces
    Mesh broken = makeCube(1.0f);
    broken.addFace({0, 0, 1});
    broken.vertices[0].pos.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!broken.isValid());
    CHECK(broken.repair() > 0);
    CHECK(broken.isValid());
}

void testWatertightMultiSegmentBevel() {
    // 1. Single edge beveled on cube (1, 2, 3 segments + concave/round/sharp profiles)
    for (int segs = 1; segs <= 3; ++segs) {
        Mesh c = makeCube(1.0f);
        c.ensureTopology();
        const auto& e0 = c.edges()[0];
        c.setEdgeSelected(e0.v0, e0.v1, true);
        float prof = (segs == 2) ? 0.15f : (segs == 3 ? 0.85f : 0.5f);
        auto r = ops::bevelEdges(c, 0.14f, segs, prof);
        CHECK(r.ok);
        MeshDiagnostics d = c.diagnose();
        CHECK(d.valid && d.manifold && d.watertight);
        CHECK(d.boundaryEdgeCount == 0 && d.nonManifoldEdgeCount == 0);
        CHECK(d.eulerCharacteristic == 2);
        CHECK(d.signedVolume > 0.7f && d.signedVolume < 1.0f);
    }

    // 2. Top face perimeter (4 edges meeting at k=2 corners) with 1, 2, 3 segments
    for (int segs = 1; segs <= 3; ++segs) {
        Mesh c = makeCube(1.0f);
        c.faces[4].selected = true;
        auto r = ops::bevelFaces(c, 0.12f, segs, 0.5f);
        CHECK(r.ok);
        MeshDiagnostics d = c.diagnose();
        CHECK(d.valid && d.manifold && d.watertight);
        CHECK(d.eulerCharacteristic == 2);
        CHECK(d.signedVolume > 0.7f && d.signedVolume < 1.0f);
    }

    // 3. ALL 12 cube edges (k=3 corners!) with 1, 2, 3 segments -> must be 100% watertight with ZERO T-junctions!
    for (int segs = 1; segs <= 3; ++segs) {
        Mesh c = makeCube(1.0f);
        c.selectAll(SelectMode::Edge);
        auto r = ops::bevelEdges(c, 0.12f, segs, 0.5f);
        CHECK(r.ok);
        MeshDiagnostics d = c.diagnose();
        CHECK(d.valid && d.manifold && d.watertight);
        CHECK(d.boundaryEdgeCount == 0 && d.nonManifoldEdgeCount == 0);
        CHECK(d.eulerCharacteristic == 2);
        CHECK(d.signedVolume > 0.6f && d.signedVolume < 1.0f);
    }

    // 4. Concave corner bevel (inset + extrude pocket, then bevel inner corner!)
    Mesh concave = makeCube(2.0f);
    concave.faces[4].selected = true;
    CHECK(ops::insetFaces(concave, 0.35f, 0.0f, true).ok);
    CHECK(ops::extrudeFaces(concave, -0.5f).ok);
    concave.clearSelection();
    concave.ensureTopology();
    // Pick an inner edge of the extruded pocket
    CHECK(ops::selectSharpEdges(concave, 60.0f).ok);
    CHECK(ops::bevelEdges(concave, 0.06f, 2, 0.5f).ok);
    MeshDiagnostics dc = concave.diagnose();
    CHECK(dc.valid && dc.manifold && dc.watertight);
    CHECK(dc.signedVolume > 5.0f);

    // 5. Vertex bevel
    Mesh vc = makeCube(1.0f);
    vc.vertices[0].selected = true;
    CHECK(ops::bevelVertices(vc, 0.2f).ok);
    MeshDiagnostics vd = vc.diagnose();
    CHECK(vd.valid && vd.watertight && vd.eulerCharacteristic == 2);
}

void testLoopCutOrientationAndMultiCut() {
    // Off-center slide (0.2f) MUST NOT zigzag! All 4 new vertices must be coplanar!
    Mesh c = makeCube(1.0f);
    c.ensureTopology();
    auto lc = ops::loopCut(c, 0, 0.2f, 1);
    CHECK(lc.ok);
    MeshDiagnostics d = c.diagnose();
    CHECK(d.valid && d.watertight && d.quadCount == 10 && d.eulerCharacteristic == 2);

    // Verify all 4 newly created vertices share one constant axis coordinate (zero zigzag!)
    CHECK(c.vertices.size() == 12);
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (size_t i = 8; i < 12; ++i) {
        minX = std::min(minX, c.vertices[i].pos.x); maxX = std::max(maxX, c.vertices[i].pos.x);
        minY = std::min(minY, c.vertices[i].pos.y); maxY = std::max(maxY, c.vertices[i].pos.y);
        minZ = std::min(minZ, c.vertices[i].pos.z); maxZ = std::max(maxZ, c.vertices[i].pos.z);
    }
    bool coplanar = ((maxX - minX) < 1e-4f) || ((maxY - minY) < 1e-4f) || ((maxZ - minZ) < 1e-4f);
    CHECK(coplanar);

    // Multi-cut (3 cuts -> 6 - 4 + 16 = 18 pure quads!)
    Mesh c3 = makeCube(1.0f);
    c3.ensureTopology();
    CHECK(ops::loopCut(c3, 0, 0.5f, 3).ok);
    MeshDiagnostics d3 = c3.diagnose();
    CHECK(d3.valid && d3.watertight && d3.quadCount == 18 && d3.eulerCharacteristic == 2);
}

void testExtrudeRegionInsetAndCreaseSubD() {
    // Extrude Region, Individual, AlongNormals
    Mesh cube = makeCube(1.0f);
    cube.faces[4].selected = true;
    CHECK(ops::extrudeFaces(cube, 0.5f, AxisLock::Free, ops::ExtrudeMode::Region).ok);
    CHECK(cube.diagnose().watertight);
    CHECK(std::fabs(cube.signedVolume() - 1.5f) < 1e-3f);

    // Region Inset across 2 adjacent faces of a loop-cut cube
    Mesh rc = makeCube(2.0f);
    rc.ensureTopology();
    CHECK(ops::loopCut(rc, 0, 0.5f, 1).ok);
    rc.clearSelection();
    // Select both coplanar faces on +Y top
    for (auto& f : rc.faces) {
        if (f.normal.y > 0.9f) f.selected = true;
    }
    CHECK(rc.selectedFaceCount() == 2);
    CHECK(ops::insetFaces(rc, 0.25f, 0.0f, false).ok);
    CHECK(rc.diagnose().watertight);

    // Catmull-Clark with full edge crease preserves box volume much better than uncreased smooth
    Mesh smoothCube = makeCube(1.0f);
    CHECK(ops::subdivideCatmullClark(smoothCube, 2).ok);
    CHECK(smoothCube.diagnose().watertight);
    CHECK(smoothCube.quadCount() == 96);

    Mesh creasedCube = makeCube(1.0f);
    creasedCube.selectAll(SelectMode::Edge);
    CHECK(ops::setEdgeCreaseOnSelection(creasedCube, 1.0f).ok);
    CHECK(ops::subdivideCatmullClark(creasedCube, 2).ok);
    CHECK(creasedCube.diagnose().watertight);
    CHECK(creasedCube.signedVolume() > smoothCube.signedVolume() + 0.2f);
    CHECK(std::fabs(creasedCube.signedVolume() - 1.0f) < 0.08f);
}

void testProModelingToolkit() {
    // Bridge multi-edge open loops with segments
    Mesh p1 = makePlane(1.0f, 2);
    Mesh p2 = makePlane(1.0f, 2);
    p1.append(p2, Mat4::translate({2.5f, 0.0f, 0.0f}));
    p1.ensureTopology();
    // Select right boundary edges of p1 (x == 0.5) and left boundary edges of p2 (x == 2.0)
    for (const auto& e : p1.edges()) {
        if (e.faces.size() != 1) continue;
        float x0 = p1.vertices[e.v0].pos.x, x1 = p1.vertices[e.v1].pos.x;
        if ((std::fabs(x0 - 0.5f) < 0.02f && std::fabs(x1 - 0.5f) < 0.02f) ||
            (std::fabs(x0 - 2.0f) < 0.02f && std::fabs(x1 - 2.0f) < 0.02f)) {
            p1.setEdgeSelected(e.v0, e.v1, true);
        }
    }
    CHECK(p1.selectedEdgeCount() == 4);
    auto br = ops::bridgeSelectedEdges(p1, 2);
    CHECK(br.ok && br.affectedCount == 4); // 2 edges * 2 segments = 4 bridge quads!

    // Triangulate -> Quadrangulate round-trip back to 6 quads!
    Mesh qCube = makeCube(1.0f);
    CHECK(ops::triangulateSelection(qCube).ok);
    CHECK(qCube.faces.size() == 12 && qCube.quadCount() == 0);
    CHECK(ops::quadrangulateSelection(qCube, 20.0f).ok);
    CHECK(qCube.faces.size() == 6 && qCube.quadCount() == 6 && qCube.diagnose().watertight);

    // Dissolve loop cut edges returns cleanly to 6 faces
    Mesh dCube = makeCube(1.0f);
    dCube.ensureTopology();
    CHECK(ops::loopCut(dCube, 0, 0.5f, 1).ok);
    CHECK(dCube.faces.size() == 10);
    CHECK(ops::dissolveEdges(dCube).ok);
    CHECK(dCube.faces.size() == 6 && dCube.diagnose().watertight);

    // Bisect cube in half with cap -> exact volume 0.5 & watertight!
    Mesh bCube = makeCube(1.0f);
    CHECK(ops::bisectMesh(bCube, {0, 0, 0}, {0, 1, 0}, false, true, true).ok);
    MeshDiagnostics bd = bCube.diagnose();
    CHECK(bd.valid && bd.watertight);
    CHECK(std::fabs(bd.signedVolume - 0.5f) < 1e-3f);

    // Recalculate normals outside fixes mixed inverted faces!
    Mesh badCube = makeCube(1.0f);
    std::reverse(badCube.faces[0].verts.begin(), badCube.faces[0].verts.end());
    std::reverse(badCube.faces[2].verts.begin(), badCube.faces[2].verts.end());
    std::reverse(badCube.faces[4].verts.begin(), badCube.faces[4].verts.end());
    CHECK(ops::recalculateNormalsOutside(badCube).ok);
    CHECK(std::fabs(badCube.signedVolume() - 1.0f) < 1e-3f);

    // Connect vertices splits quad into 2 triangles
    Mesh plane1 = makePlane(1.0f, 1);
    plane1.vertices[0].selected = true;
    plane1.vertices[3].selected = true;
    CHECK(ops::connectVertices(plane1).ok);
    CHECK(plane1.faces.size() == 2);

    // Poke, Smooth, Flatten, Symmetrize, Selection conversion/grow/shrink
    Mesh sp = makeUVSphere(1.0f, 12, 8);
    sp.faces[0].selected = true;
    CHECK(ops::growSelection(sp, SelectMode::Face).ok);
    CHECK(sp.selectedFaceCount() > 1);
    CHECK(ops::shrinkSelection(sp, SelectMode::Face).ok);
    CHECK(ops::convertSelection(sp, SelectMode::Face, SelectMode::Vertex).ok);
    CHECK(sp.selectedVertexCount() >= 3);
    CHECK(ops::smoothSelection(sp, SelectMode::Vertex, 2, 0.4f).ok);
    CHECK(ops::flattenSelection(sp, SelectMode::Vertex, AxisLock::Y).ok);
    CHECK(sp.isValid());
}

void testModifiersFixedCSGAndStack() {
    // 1. Mirror on centered cube with bisect -> ZERO internal septum, 100% watertight, exact volume 1.0!
    Mesh centered = makeCube(1.0f);
    Mesh mir = applyMirrorModifier(centered, true, false, false, true, 0.01f, true);
    MeshDiagnostics md = mir.diagnose();
    CHECK(md.valid && md.manifold && md.watertight);
    CHECK(md.nonManifoldEdgeCount == 0 && md.boundaryEdgeCount == 0);
    CHECK(std::fabs(md.signedVolume - 1.0f) < 0.02f);

    // 2. Boolean CSG EXACT volumes (proves Union polygon-doubling bug is fixed!)
    Mesh boxA = makeCube(1.0f);
    Mesh boxB = makeCube(1.0f);
    for (auto& v : boxB.vertices) v.pos.x += 0.5f; // overlap volume = 0.5 * 1 * 1 = 0.5

    Mesh uni = computeBooleanCSG(boxA, boxB, BooleanOp::Union);
    CHECK(uni.isValid() && std::fabs(uni.signedVolume() - 1.5f) < 0.05f);

    Mesh sub = computeBooleanCSG(boxA, boxB, BooleanOp::Subtract);
    CHECK(sub.isValid() && std::fabs(sub.signedVolume() - 0.5f) < 0.05f);

    Mesh inter = computeBooleanCSG(boxA, boxB, BooleanOp::Intersect);
    CHECK(inter.isValid() && std::fabs(inter.signedVolume() - 0.5f) < 0.05f);

    // Non-overlapping AABB early-out
    Mesh farBox = makeCube(1.0f);
    for (auto& v : farBox.vertices) v.pos.x += 5.0f;
    CHECK(computeBooleanCSG(boxA, farBox, BooleanOp::Intersect).faces.empty());
    CHECK(std::fabs(computeBooleanCSG(boxA, farBox, BooleanOp::Union).signedVolume() - 2.0f) < 0.02f);

    // 3. Solidify open plane into watertight 2x2x0.2 slab (volume = 0.8!)
    Mesh pl = makePlane(2.0f, 2);
    Mesh slab = applySolidifyModifier(pl, 0.2f, -1.0f, true);
    MeshDiagnostics sd = slab.diagnose();
    CHECK(sd.valid && sd.watertight);
    CHECK(std::fabs(sd.signedVolume - 0.8f) < 0.03f);

    // 4. Simple Deform (Twist, Bend, Taper), Wireframe, Displace, Array
    Mesh tall = makeCylinder(0.4f, 2.0f, 12);
    CHECK(applyDeformModifier(tall, DeformMode::Twist, 1, 90.0f, 0.5f).isValid());
    CHECK(applyDeformModifier(tall, DeformMode::Bend, 1, 45.0f, 0.5f).isValid());
    CHECK(applyDeformModifier(tall, DeformMode::Taper, 1, 0.0f, 0.5f).isValid());
    CHECK(applyWireframeModifier(makeCube(1.0f), 0.06f).diagnose().watertight);
    CHECK(applyDisplaceModifier(makeUVSphere(0.8f, 12, 8), 0.1f, 2.0f, 42).diagnose().watertight);
    CHECK(applyArrayModifier(makeCube(1.0f), 4, {1.5f, 0, 0}, {0, 15, 0}, {0.9f, 0.9f, 0.9f}).faces.size() == 24);
}

void testSceneHierarchySessionsAndPicking() {
    Scene scene;
    uint32_t parentId = scene.activeObjectId;
    uint32_t childId = scene.addPrimitive(PrimitiveType::Cylinder, "Child", {2.0f, 1.0f, 0.0f});

    // Cycle-safe parenting preserving exact world position
    Vec3 worldBefore = scene.worldMatrix(childId).transformPoint({0, 0, 0});
    CHECK(scene.setParent(childId, parentId, true));
    Vec3 worldAfter = scene.worldMatrix(childId).transformPoint({0, 0, 0});
    CHECK((worldBefore - worldAfter).length() < 1e-4f);
    // Reject cyclic parenting!
    CHECK(!scene.setParent(parentId, childId, true));
    CHECK(!scene.setParent(parentId, parentId, true));

    // Circular Boolean dependency guard (must NOT hang/crash!)
    uint32_t b1 = scene.addModifier(parentId, ModifierType::Boolean);
    uint32_t b2 = scene.addModifier(childId, ModifierType::Boolean);
    scene.findModifier(parentId, b1)->booleanTargetObjectId = childId;
    scene.findModifier(childId, b2)->booleanTargetObjectId = parentId;
    CHECK(scene.ensureEvaluated(parentId).isValid());
    CHECK(scene.ensureEvaluated(childId).isValid());
    scene.removeModifier(parentId, b1);
    scene.removeModifier(childId, b2);

    // Modifier reorder & stack-ordered apply
    uint32_t m1 = scene.addModifier(parentId, ModifierType::Bevel);
    uint32_t m2 = scene.addModifier(parentId, ModifierType::Subdivision);
    CHECK(scene.reorderModifier(parentId, m2, -1));
    CHECK(scene.findObject(parentId)->modifiers[0].id == m2);
    CHECK(scene.applyModifier(parentId, m1)); // applies m2 + m1 in order and removes both!
    CHECK(scene.findObject(parentId)->modifiers.empty());

    // Separate, SetOrigin, ApplyTransforms
    Scene s2;
    uint32_t cId = s2.activeObjectId;
    s2.findObject(cId)->rotationDeg = {0, 45, 0};
    s2.findObject(cId)->scale = {2, 1, 1};
    CHECK(s2.applyTransforms(cId));
    CHECK(s2.findObject(cId)->scale.x == 1.0f && std::fabs(s2.findObject(cId)->baseMesh.signedVolume() - 2.0f) < 0.05f);
    CHECK(s2.setOrigin(cId, OriginMode::BottomCenter));
    CHECK(std::fabs(s2.findObject(cId)->baseMesh.bounds().min.y) < 1e-4f);
    uint32_t sepId = s2.separateSelectedFaces(cId);
    CHECK(sepId != 0 && s2.objects.size() == 2);

    // Interactive zero-drift session cancel & commit
    Scene s3;
    Vec3 origV = s3.activeObject()->baseMesh.vertices[2].pos;
    CHECK(s3.beginSession(ModalOpType::Extrude, AxisLock::Free));
    CHECK(s3.updateModalOpSession(0.75f, 0.0f, 0, false, AxisLock::Free));
    CHECK(s3.activeObject()->baseMesh.faces.size() == 10);
    CHECK(s3.cancelSession());
    CHECK(s3.activeObject()->baseMesh.faces.size() == 6);
    CHECK((s3.activeObject()->baseMesh.vertices[2].pos - origV).length() < 1e-5f);

    CHECK(s3.beginSession(ModalOpType::Move, AxisLock::X));
    CHECK(s3.updateTransformSession({0.63f, 0.41f, -0.22f}, 0.0f, 1.0f, true, 0.25f, 15.0f));
    CHECK(std::fabs(s3.session.primaryValue - 0.75f) < 1e-4f); // snapped cleanly to 0.75!
    CHECK(s3.commitSession() == "Move");

    // Picking: face, occluded vertex, box select, 3D gizmo handle
    Scene ps;
    Mat4 view = Mat4::lookAt({0, 1.5f, 4.0f}, {0, 0.5f, 0}, {0, 1, 0});
    Mat4 proj = Mat4::perspective(45.0f * kDegToRad, 1.0f, 0.1f, 100.0f);
    Mat4 vp = proj * view;
    auto pick = pickScene(ps, {500, 500}, 1000, 1000, vp, SelectMode::Face, 36.0f, false);
    CHECK(pick.hit && pick.objectId == ps.objects[0].id);

    uint32_t boxCnt = pickBoxSelection(ps, {200, 200}, {800, 800}, 1000, 1000, vp, SelectMode::Vertex, SelectAction::Replace);
    CHECK(boxCnt == 8);

    // Gizmo picking on +X arrow tip
    Vec3 pivot{0, 0.5f, 0};
    Vec2 xTipPx; float xd = 0;
    CHECK(projectToScreen(pivot + Vec3{0.8f, 0, 0}, vp, 1000, 1000, xTipPx, xd));
    GizmoHandle gh = pickGizmoHandle(pivot, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, 0.8f, 1, xTipPx, 1000, 1000, vp, 30.0f);
    CHECK(gh == GizmoHandle::AxisX);
}

void testPersistenceCompressionAndAll3DIO() {
    auto tmpDir = std::filesystem::temp_directory_path();
    std::string tmPath = (tmpDir / "thumbmesh_v2_test.tmesh").string();
    std::string histPath = (tmpDir / "thumbmesh_v2_test.hist").string();
    std::string objPath = (tmpDir / "thumbmesh_v2_test.obj").string();
    std::string glbPath = (tmpDir / "thumbmesh_v2_test.glb").string();
    std::string gltfPath = (tmpDir / "thumbmesh_v2_test.gltf").string();
    std::string stlBinPath = (tmpDir / "thumbmesh_v2_bin.stl").string();
    std::string stlAscPath = (tmpDir / "thumbmesh_v2_asc.stl").string();
    std::string fuzzObjPath = (tmpDir / "thumbmesh_fuzz.obj").string();

    // 1. LZ77 compression round-trip & corrupt rejection
    Scene s;
    s.name = "Pro Assembly";
    uint32_t rootId = s.activeObjectId;
    s.activeObject()->baseMesh.setEdgeCrease(0, 1, 0.75f);
    s.activeObject()->baseMesh.setEdgeSharp(1, 2, true);
    uint32_t childId = s.addPrimitive(PrimitiveType::Torus, "Ring", {1.5f, 1.2f, 0.0f});
    CHECK(s.setParent(childId, rootId, true));
    uint32_t solId = s.addModifier(childId, ModifierType::Solidify);
    s.findModifier(childId, solId)->solidifyThickness = 0.09f;
    s.addModifier(childId, ModifierType::Deform);

    auto rawBytes = io::serializeScene(s);
    auto compBytes = io::compressBytes(rawBytes.data(), rawBytes.size());
    CHECK(compBytes.size() < rawBytes.size()); // real compression!
    std::vector<uint8_t> decomp;
    CHECK(io::decompressBytes(compBytes.data(), compBytes.size(), decomp));
    CHECK(decomp == rawBytes);

    // 2. .tmesh v2 round-trip + CRC32 tamper detection!
    CHECK(io::saveProject(s, tmPath));
    Scene sLoaded;
    CHECK(io::loadProject(tmPath, sLoaded));
    CHECK(sLoaded.name == "Pro Assembly");
    CHECK(sLoaded.objects.size() == 2);
    CHECK(sLoaded.objects[1].parentId == rootId);
    CHECK(sLoaded.objects[1].modifiers.size() == 2);
    CHECK(std::fabs(sLoaded.objects[1].modifiers[0].solidifyThickness - 0.09f) < 1e-4f);
    CHECK(std::fabs(sLoaded.objects[0].baseMesh.edgeCrease(0, 1) - 0.75f) < 1e-4f);
    CHECK(sLoaded.objects[0].baseMesh.isEdgeSharp(1, 2));

    // Corrupt a single payload byte -> CRC32 MUST reject it!
    auto tampered = rawBytes;
    tampered[tampered.size() / 2] ^= 0xFF;
    Scene dummy;
    CHECK(!io::deserializeScene(tampered.data(), tampered.size(), dummy));

    // 3. Compressed History persistence + labels + undo/redo
    History h(32, 8 * 1024 * 1024);
    h.push(s, "Base");
    s.addPrimitive(PrimitiveType::Capsule, "Cap", {0, 0, 2});
    h.push(s, "Add Capsule");
    CHECK(h.undoLabel() == "Add Capsule");
    CHECK(h.saveToFile(histPath));
    History h2;
    CHECK(h2.loadFromFile(histPath));
    CHECK(h2.count() == 2 && h2.canUndo());
    CHECK(h2.undo(s) && s.objects.size() == 2);
    CHECK(h2.redo(s) && s.objects.size() == 3);

    // 4. OBJ + MTL + UVs round-trip + malformed OBJ fuzz safety
    CHECK(io::exportOBJ(s, objPath));
    Scene sObj;
    CHECK(io::importModel(objPath, sObj));
    CHECK(sObj.objects.size() == 3 && sObj.materials.size() >= 5);

    {
        std::ofstream fuzz(fuzzObjPath);
        fuzz << "v nan inf abc\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf bad/1/2 999999 -99999\nf 1//1 2//2 3//3\n";
    }
    Scene sFuzz;
    CHECK(io::importOBJ(fuzzObjPath, sFuzz)); // must NOT crash!
    CHECK(sFuzz.objects.size() == 1);

    // 5. GLB hierarchy, UVs, split normals, and welded re-import!
    Scene glbSrc;
    uint32_t gRoot = glbSrc.activeObjectId;
    glbSrc.findObject(gRoot)->position = {1.0f, 0.5f, 0.0f};
    uint32_t gChild = glbSrc.addPrimitive(PrimitiveType::Cube, "ChildCube", {3.0f, 0.5f, 0.0f});
    CHECK(glbSrc.setParent(gChild, gRoot, true));
    CHECK(io::exportGLB(glbSrc, glbPath));
    Scene sGlb;
    CHECK(io::importModel(glbPath, sGlb));
    CHECK(sGlb.objects.size() == 2);
    // Child world X position MUST be preserved accurately through parent hierarchy!
    Vec3 childWorld = sGlb.worldMatrix(sGlb.objects[1].id).transformPoint({0, 0, 0});
    CHECK(std::fabs(childWorld.x - 3.0f) < 1e-2f);
    // Imported cube should be welded and quadrangulated back to clean watertight cube!
    CHECK(sGlb.objects[0].baseMesh.diagnose().watertight);

    // 6. JSON .gltf with embedded base64 buffer
    {
        // Minimal single triangle in base64: 3 vec3 floats = 36 bytes
        const float tri[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
        // Pre-encoded base64 for those 36 bytes:
        // Encode directly here to keep test self-contained
        static const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        const auto* raw = reinterpret_cast<const uint8_t*>(tri);
        std::string enc;
        for (size_t i = 0; i < 36; i += 3) {
            uint32_t v = (raw[i] << 16) | (raw[i + 1] << 8) | raw[i + 2];
            enc.push_back(kB64[(v >> 18) & 63]);
            enc.push_back(kB64[(v >> 12) & 63]);
            enc.push_back(kB64[(v >> 6) & 63]);
            enc.push_back(kB64[v & 63]);
        }
        std::ofstream gOut(gltfPath);
        gOut << "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":36,\"uri\":\"data:application/octet-stream;base64,"
             << enc << "\"}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36}],"
             << "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
             << "\"meshes\":[{\"name\":\"Tri\",\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],"
             << "\"nodes\":[{\"name\":\"TriNode\",\"mesh\":0,\"translation\":[2,3,4]}]}";
    }
    Scene sGltf;
    CHECK(io::importModel(gltfPath, sGltf));
    CHECK(sGltf.objects.size() == 1);
    CHECK(std::fabs(sGltf.objects[0].position.x - 2.0f) < 1e-3f && std::fabs(sGltf.objects[0].position.y - 3.0f) < 1e-3f);

    // 7. Binary & ASCII STL export + auto-detected welded import
    Scene stlSrc;
    CHECK(io::exportSTL(stlSrc, stlBinPath, true));
    CHECK(io::exportSTL(stlSrc, stlAscPath, false));
    Scene sBinStl, sAscStl;
    CHECK(io::importModel(stlBinPath, sBinStl));
    CHECK(io::importModel(stlAscPath, sAscStl));
    CHECK(sBinStl.objects[0].baseMesh.diagnose().watertight);
    CHECK(std::fabs(sBinStl.objects[0].baseMesh.signedVolume() - 1.0f) < 1e-2f);
    CHECK(sAscStl.objects[0].baseMesh.diagnose().watertight);
    CHECK(std::fabs(sAscStl.objects[0].baseMesh.signedVolume() - 1.0f) < 1e-2f);

    std::filesystem::remove(tmPath);
    std::filesystem::remove(histPath);
    std::filesystem::remove(objPath);
    std::filesystem::remove((tmpDir / "thumbmesh_v2_test.mtl").string());
    std::filesystem::remove(glbPath);
    std::filesystem::remove(gltfPath);
    std::filesystem::remove(stlBinPath);
    std::filesystem::remove(stlAscPath);
    std::filesystem::remove(fuzzObjPath);
}

int main() {
    RUN_TEST(testMathFull);
    RUN_TEST(testAllPrimitivesWatertightAndTopology);
    RUN_TEST(testConcaveQuadRepairAndNegativeAppend);
    RUN_TEST(testWatertightMultiSegmentBevel);
    RUN_TEST(testLoopCutOrientationAndMultiCut);
    RUN_TEST(testExtrudeRegionInsetAndCreaseSubD);
    RUN_TEST(testProModelingToolkit);
    RUN_TEST(testModifiersFixedCSGAndStack);
    RUN_TEST(testSceneHierarchySessionsAndPicking);
    RUN_TEST(testPersistenceCompressionAndAll3DIO);

    std::cout << "\nResults: " << g_passed << " passed, " << g_failed << " failed.\n";
    return g_failed == 0 ? 0 : 1;
}
