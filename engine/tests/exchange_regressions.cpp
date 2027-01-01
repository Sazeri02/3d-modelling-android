#include "thumbmesh/io.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace tmesh;
#define REQUIRE(x)                                                                                      \
    do {                                                                                                \
        if (!(x))                                                                                       \
            throw std::runtime_error(#x);                                                               \
    } while (false)

int main() {
    Scene scene, reopened;
    for (auto fixture : {"strip.gltf", "fan.gltf"}) {
        REQUIRE(io::importModel(std::string(ASSETS) + fixture, scene, false));
        REQUIRE(scene.objects.size() == 2);
        auto &m = scene.objects.back().baseMesh;
        REQUIRE(m.triangleCount() == 2);
        REQUIRE(m.diagnose().manifold);
        REQUIRE(std::abs(m.surfaceArea() - 1) < 1e-6);
    }
    auto before = io::serializeScene(scene);
    for (bool append : {false, true}) {
        REQUIRE(!io::importModel(ASSETS "lines.gltf", scene, append));
        REQUIRE(io::serializeScene(scene) == before);
    }
    REQUIRE(io::importModel(ASSETS "packed.gltf", scene, false));
    REQUIRE(scene.objects.size() == 2);
    auto &group = scene.objects[0];
    auto &child = scene.objects[1];
    REQUIRE(group.baseMesh.faces.empty() && child.parentId == group.id);
    auto pos = scene.worldMatrix(child.id).transformPoint({});
    REQUIRE((pos - Vec3{3, 3, 4}).length() < 1e-5f);
    auto &material = scene.materials.at(child.baseMesh.faces.at(0).materialIndex);
    REQUIRE(material.metallic == 1 && material.roughness == 1);
    REQUIRE(material.baseColor.x == 1 && material.baseColor.w == 1);
    REQUIRE(material.baseColorImage && material.baseColorImage->mime == "image/png");
    auto split = child.baseMesh.buildSplitRenderMesh();
    REQUIRE(split.vertices.size() == 3);
    REQUIRE(std::abs((split.vertices[1].uv - split.vertices[0].uv)
                         .cross(split.vertices[2].uv - split.vertices[0].uv)) > .999f);
    group.visible = false;
    REQUIRE(io::saveProject(scene, "packed.tmesh"));
    REQUIRE(io::loadProject("packed.tmesh", reopened));
    REQUIRE(io::exportGLB(reopened, "packed.glb"));
    REQUIRE(io::importGLB("packed.glb", reopened, false));
    REQUIRE(reopened.objects.size() == 2);
    auto &promoted = reopened.objects.front().baseMesh.faces.empty() ? reopened.objects.back()
                                                                     : reopened.objects.front();
    REQUIRE(promoted.parentId && reopened.findObject(promoted.parentId)->baseMesh.faces.empty());
    REQUIRE((reopened.worldMatrix(promoted.id).transformPoint({}) - pos).length() < 1e-5f);
    auto image = reopened.materials.at(promoted.baseMesh.faces.at(0).materialIndex).baseColorImage;
    REQUIRE(image && image->bytes == material.baseColorImage->bytes);

    REQUIRE(io::importModel(ASSETS "seam.obj", scene, false));
    auto &source = scene.objects.front().baseMesh;
    REQUIRE(source.vertices.size() == 4 && source.buildSplitRenderMesh().vertices.size() == 6);
    REQUIRE(io::exportOBJ(scene, "corner.obj"));
    REQUIRE(io::importModel("corner.obj", reopened, false));
    auto mesh = reopened.objects.front().baseMesh.buildSplitRenderMesh();
    REQUIRE(mesh.vertices.size() == 6);
    int tilted = 0;
    for (auto &vertex : mesh.vertices)
        if (std::abs(vertex.normal.y - .6f) < 1e-5f)
            ++tilted;
    REQUIRE(tilted == 3);
    std::cout << "Static asset round trips passed\n";
}
