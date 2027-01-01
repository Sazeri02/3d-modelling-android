#include "thumbmesh/primitives.hpp"

#include <cmath>

namespace tmesh {

Mesh makeCube(float size) {
    Mesh m;
    float h = size * 0.5f;
    // Bottom (y = -h) and top (y = +h)
    m.addVertex({-h, -h,  h}); // 0
    m.addVertex({ h, -h,  h}); // 1
    m.addVertex({ h,  h,  h}); // 2
    m.addVertex({-h,  h,  h}); // 3
    m.addVertex({-h, -h, -h}); // 4
    m.addVertex({ h, -h, -h}); // 5
    m.addVertex({ h,  h, -h}); // 6
    m.addVertex({-h,  h, -h}); // 7

    m.addFace({0, 1, 2, 3}); // front (+Z)
    m.addFace({5, 4, 7, 6}); // back (-Z)
    m.addFace({1, 5, 6, 2}); // right (+X)
    m.addFace({4, 0, 3, 7}); // left (-X)
    m.addFace({3, 2, 6, 7}); // top (+Y)
    m.addFace({4, 5, 1, 0}); // bottom (-Y)
    m.recomputeNormals();
    return m;
}

Mesh makePlane(float size, int subdivisions) {
    Mesh m;
    int n = std::max(1, subdivisions);
    float half = size * 0.5f;
    float step = size / static_cast<float>(n);

    for (int z = 0; z <= n; ++z) {
        for (int x = 0; x <= n; ++x) {
            m.addVertex({-half + x * step, 0.0f, -half + z * step});
        }
    }
    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            uint32_t i0 = static_cast<uint32_t>(z * (n + 1) + x);
            uint32_t i1 = i0 + 1;
            uint32_t i2 = i0 + static_cast<uint32_t>(n + 1) + 1;
            uint32_t i3 = i0 + static_cast<uint32_t>(n + 1);
            // CCW when viewed from +Y
            m.addFace({i0, i3, i2, i1});
        }
    }
    m.recomputeNormals();
    return m;
}

Mesh makeUVSphere(float radius, int segments, int rings) {
    Mesh m;
    int segs = std::max(6, segments);
    int rgs = std::max(4, rings);

    uint32_t topIdx = m.addVertex({0.0f, radius, 0.0f});
    for (int r = 1; r < rgs; ++r) {
        float phi = kPi * static_cast<float>(r) / static_cast<float>(rgs);
        float y = std::cos(phi) * radius;
        float ringR = std::sin(phi) * radius;
        for (int s = 0; s < segs; ++s) {
            float theta = kTwoPi * static_cast<float>(s) / static_cast<float>(segs);
            m.addVertex({std::cos(theta) * ringR, y, std::sin(theta) * ringR});
        }
    }
    uint32_t botIdx = m.addVertex({0.0f, -radius, 0.0f});

    // Top cap
    for (int s = 0; s < segs; ++s) {
        uint32_t next = static_cast<uint32_t>((s + 1) % segs);
        m.addFace({topIdx, 1 + next, 1 + static_cast<uint32_t>(s)});
    }
    // Middle quad bands
    for (int r = 0; r < rgs - 2; ++r) {
        uint32_t row0 = static_cast<uint32_t>(1 + r * segs);
        uint32_t row1 = row0 + static_cast<uint32_t>(segs);
        for (int s = 0; s < segs; ++s) {
            uint32_t sn = static_cast<uint32_t>((s + 1) % segs);
            m.addFace({row0 + static_cast<uint32_t>(s), row0 + sn, row1 + sn, row1 + static_cast<uint32_t>(s)});
        }
    }
    // Bottom cap
    uint32_t lastRow = static_cast<uint32_t>(1 + (rgs - 2) * segs);
    for (int s = 0; s < segs; ++s) {
        uint32_t sn = static_cast<uint32_t>((s + 1) % segs);
        m.addFace({botIdx, lastRow + static_cast<uint32_t>(s), lastRow + sn});
    }
    m.recomputeNormals();
    return m;
}

Mesh makeCylinder(float radius, float height, int segments) {
    Mesh m;
    int segs = std::max(3, segments);
    float hh = height * 0.5f;

    std::vector<uint32_t> topRing(segs), botRing(segs);
    for (int i = 0; i < segs; ++i) {
        float a = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
        float x = std::cos(a) * radius;
        float z = std::sin(a) * radius;
        botRing[i] = m.addVertex({x, -hh, z});
    }
    for (int i = 0; i < segs; ++i) {
        float a = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
        float x = std::cos(a) * radius;
        float z = std::sin(a) * radius;
        topRing[i] = m.addVertex({x, hh, z});
    }

    for (int i = 0; i < segs; ++i) {
        int n = (i + 1) % segs;
        m.addFace({botRing[i], topRing[i], topRing[n], botRing[n]});
    }

    // Quad/n-gon top and bottom caps (CCW outward)
    std::vector<uint32_t> topCap(segs), botCap(segs);
    for (int i = 0; i < segs; ++i) {
        topCap[i] = topRing[segs - 1 - i];
        botCap[i] = botRing[i];
    }
    m.addFace(topCap);
    m.addFace(botCap);
    m.recomputeNormals();
    return m;
}

Mesh makeCone(float radius, float height, int segments) {
    Mesh m;
    int segs = std::max(3, segments);
    float hh = height * 0.5f;

    uint32_t apex = m.addVertex({0.0f, hh, 0.0f});
    std::vector<uint32_t> ring(segs);
    for (int i = 0; i < segs; ++i) {
        float a = kTwoPi * static_cast<float>(i) / static_cast<float>(segs);
        ring[i] = m.addVertex({std::cos(a) * radius, -hh, std::sin(a) * radius});
    }
    for (int i = 0; i < segs; ++i) {
        int n = (i + 1) % segs;
        m.addFace({ring[i], apex, ring[n]});
    }
    m.addFace(ring);
    m.recomputeNormals();
    return m;
}

Mesh makeTorus(float majorRadius, float minorRadius, int majorSegs, int minorSegs) {
    Mesh m;
    int ma = std::max(6, majorSegs);
    int mi = std::max(4, minorSegs);

    for (int i = 0; i < ma; ++i) {
        float u = kTwoPi * static_cast<float>(i) / static_cast<float>(ma);
        float cu = std::cos(u), su = std::sin(u);
        for (int j = 0; j < mi; ++j) {
            float v = kTwoPi * static_cast<float>(j) / static_cast<float>(mi);
            float cv = std::cos(v), sv = std::sin(v);
            float r = majorRadius + minorRadius * cv;
            m.addVertex({r * cu, minorRadius * sv, r * su});
        }
    }
    for (int i = 0; i < ma; ++i) {
        int ni = (i + 1) % ma;
        for (int j = 0; j < mi; ++j) {
            int nj = (j + 1) % mi;
            uint32_t v00 = static_cast<uint32_t>(i * mi + j);
            uint32_t v10 = static_cast<uint32_t>(ni * mi + j);
            uint32_t v11 = static_cast<uint32_t>(ni * mi + nj);
            uint32_t v01 = static_cast<uint32_t>(i * mi + nj);
            m.addFace({v00, v01, v11, v10});
        }
    }
    m.recomputeNormals();
    return m;
}

Mesh makePrism(float radius, float height, int sides) {
    return makeCylinder(radius, height, std::max(3, sides));
}

Mesh makePrimitive(PrimitiveType type) {
    switch (type) {
        case PrimitiveType::Cube: return makeCube(1.0f);
        case PrimitiveType::Plane: return makePlane(2.4f, 4);
        case PrimitiveType::Sphere: return makeUVSphere(0.6f, 20, 12);
        case PrimitiveType::Cylinder: return makeCylinder(0.5f, 1.2f, 16);
        case PrimitiveType::Cone: return makeCone(0.55f, 1.2f, 16);
        case PrimitiveType::Torus: return makeTorus(0.62f, 0.22f, 24, 12);
        case PrimitiveType::Prism: return makePrism(0.55f, 1.0f, 6);
    }
    return makeCube(1.0f);
}

} // namespace tmesh
