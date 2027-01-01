#include "thumbmesh/picking.hpp"
#include <algorithm>
#include <array>
#include <ctime>
#include <iostream>
#include <stdexcept>

using namespace tmesh;
#define REQUIRE(x)                                                                                      \
    do {                                                                                                \
        if (!(x))                                                                                       \
            throw std::runtime_error(#x);                                                               \
    } while (false)

int main() {
    const auto vp = Mat4::ortho(-1, 1, -1, 1, .1f, 25) * Mat4::lookAt({0, 0, 5}, {}, {0, 1, 0});
    Scene scene;
    scene.activeObject()->position = {};
    auto pick = [&](SelectMode mode, Vec2 point) {
        return pickScene(scene, point, 1000, 1000, vp, mode, 24, false);
    };
    REQUIRE(!pick(SelectMode::Vertex, {500, 500}).hit);
    REQUIRE(!pick(SelectMode::Edge, {500, 500}).hit);
    auto box = [&](SelectMode mode, SelectAction action, bool xray = false) {
        return pickBoxSelection(scene, {100, 100}, {900, 900}, 1000, 1000, vp, mode, action, xray);
    };
    REQUIRE(box(SelectMode::Vertex, SelectAction::Replace) == 4);
    REQUIRE(scene.activeObject()->baseMesh.selectedVertexCount() == 4);
    REQUIRE(box(SelectMode::Vertex, SelectAction::Replace, true) == 8);
    auto front = scene.addPrimitive(PrimitiveType::Cube, "Front", {0, 0, 2});
    scene.findObject(front)->scale = {1.4f, 1.4f, 1};
    scene.activeObjectId = 1;
    REQUIRE(pick(SelectMode::Face, {500, 500}).objectId == front);
    REQUIRE(!pick(SelectMode::Vertex, {250, 250}).hit);
    REQUIRE(!pick(SelectMode::Edge, {250, 499}).hit);
    REQUIRE(box(SelectMode::Object, SelectAction::Replace) == 1);
    REQUIRE(scene.activeObjectId == front);
    scene.activeObjectId = 1;
    REQUIRE(box(SelectMode::Object, SelectAction::Subtract) == 0);
    REQUIRE(scene.activeObjectId == 1);
    auto cutter = scene.findObject(front);
    cutter->position = {};
    cutter->scale = {.6f, .6f, 2};
    cutter->visible = false;
    cutter->markDirty();
    auto mod = scene.addModifier(1, ModifierType::Boolean);
    scene.findModifier(1, mod)->booleanTargetObjectId = front;
    REQUIRE(!pick(SelectMode::Object, {502, 501}).hit);
    REQUIRE(!pick(SelectMode::Face, {502, 501}).hit);
    REQUIRE(pick(SelectMode::Object, {280, 501}).hit);

    Scene target;
    target.activeObject()->position = {};
    SnapConfig snap;
    snap.snapGrid = false;
    snap.snapMidpoint = false;
    bool hit = false;
    auto point = snapPosition(target, {.48f, .5f, .55f}, snap, 0, &hit);
    REQUIRE(hit && (point - Vec3{.5f, .5f, .5f}).length() < 1e-5f);
    snap.snapVertex = false;
    snap.snapMidpoint = true;
    point = snapPosition(target, {.04f, .5f, .51f}, snap, 0, &hit);
    REQUIRE(hit && (point - Vec3{0, .5f, .5f}).length() < 1e-5f);
    snap.snapMidpoint = false;
    snap.snapEdge = true;
    point = snapPosition(target, {.26f, .5f, .51f}, snap, 0, &hit);
    REQUIRE(hit && (point - Vec3{.26f, .5f, .5f}).length() < 1e-5f);
    snapPosition(target, {.26f, .5f, .51f}, snap, 1, &hit);
    REQUIRE(!hit);
    snap.snapEdge = false;
    snap.snapGrid = true;
    point = snapPosition(target, {.13f, .5f, -.14f}, snap, 0, &hit);
    REQUIRE(hit && (point - Vec3{.25f, .5f, -.25f}).length() < 1e-5f);

    Scene grid;
    grid.activeObject()->position = {};
    grid.activeObject()->baseMesh = makePlane(2, 256);
    grid.activeObject()->markDirty();
    const auto top =
        Mat4::ortho(-1.2f, 1.2f, -1.2f, 1.2f, .1f, 100) * Mat4::lookAt({0, 3, 0}, {}, {0, 0, -1});
    std::array<double, 7> millis;
    for (auto &sample : millis) {
        const auto start = std::clock();
        auto result = pickScene(grid, {501, 501}, 1000, 1000, top, SelectMode::Edge, 76, false);
        REQUIRE(result.hit && result.elementType == SelectMode::Edge);
        sample = 1000.0 * (std::clock() - start) / CLOCKS_PER_SEC;
    }
    std::cout << "Cold grid edge pick (CPU ms) " << millis.front() << '\n';
    std::sort(millis.begin(), millis.end());
    std::cout << "Median grid edge pick (CPU ms) " << millis[3] << '\n';
#ifdef NDEBUG
    // Catch the old seconds-long quadratic search. Device frame budgets are tested separately.
    REQUIRE(millis[3] < 250);
#endif
}
