#pragma once

#include "thumbmesh/mesh.hpp"

namespace tmesh {

enum class PrimitiveType : uint8_t {
    Cube = 0,
    Plane = 1,
    Sphere = 2,
    Cylinder = 3,
    Cone = 4,
    Torus = 5,
    Prism = 6,
    IcoSphere = 7,
    Capsule = 8,
    Pyramid = 9,
    Tube = 10
};

Mesh makeCube(float size = 1.0f);
Mesh makePlane(float size = 2.0f, int subdivisions = 2);
Mesh makeUVSphere(float radius = 0.6f, int segments = 20, int rings = 12);
Mesh makeCylinder(float radius = 0.5f, float height = 1.2f, int segments = 16);
Mesh makeCone(float radius = 0.55f, float height = 1.2f, int segments = 16);
Mesh makeTorus(float majorRadius = 0.6f, float minorRadius = 0.22f, int majorSegs = 24, int minorSegs = 12);
Mesh makePrism(float radius = 0.55f, float height = 1.0f, int sides = 6);
Mesh makeIcoSphere(float radius = 0.6f, int subdivisions = 2);
Mesh makeCapsule(float radius = 0.35f, float cylinderHeight = 0.7f, int segments = 16, int capRings = 6);
Mesh makePyramid(float baseSize = 1.1f, float height = 1.1f);
Mesh makeTube(float outerRadius = 0.55f, float innerRadius = 0.34f, float height = 1.0f, int segments = 20);

Mesh makePrimitive(PrimitiveType type);

} // namespace tmesh
