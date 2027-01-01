#include "thumbmesh/primitives.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace tmesh {

Mesh makeCube(float size) {
    Mesh m;
    m.smoothShading = false;
    m.autoSmoothAngleDeg = 42.0f;
    float h = size * 0.5f;
    m.addVertex({-h, -h,  h}, false, {0.0f, 0.0f}); // 0
    m.addVertex({ h, -h,  h}, false, {1.0f, 0.0f}); // 1
    m.addVertex({ h,  h,  h}, false, {1.0f, 1.0f}); // 2
    m.addVertex({-h,  h,  h}, false, {0.0f, 1.0f}); // 3
    m.addVertex({-h, -h, -h}, false, {1.0f, 0.0f}); // 4
    m.addVertex({ h, -h, -h}, false, {0.0f, 0.0f}); // 5
    m.addVertex({ h,  h, -h}, false, {0.0f, 1.0f}); // 6
    m.addVertex({-h,  h, -h}, false, {1.0f, 1.0f}); // 7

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
    m.smoothShading = false;
    int n = std::max(1, subdivisions);
    float half = size * 0.5f;
    float step = size / static_cast<float>(n);

    for (int z = 0; z <= n; ++z) {
        for (int x = 0; x <= n; ++x) {
            float u = static_cast<float>(x) / static_cast<float>(n);
            float v = static_cast<float>(z) / static_cast<float>(n);
            m.addVertex({-half + x * step, 0.0f, -half + z * step}, false, {u, v});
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
    m.smoothShading = true;
    m.autoSmoothAngleDeg = 60.0f;
    int segs = std::max(6, segments);
    int rgs = std::max(4, rings);

    uint32_t topIdx = m.addVertex({0.0f, radius, 0.0f}, false, {0.5f, 1.0f});
    for (int r = 1; r < rgs; ++r) {
        float vFrac = 1.0f - static_cast<float>(r) / static_cast<float>(rgs);
        float phi = kPi * static_cast<float>(r) / static_cast<float>(rgs);
        float y = std::cos(phi) * radius;
        float ringR = std::sin(phi) * radius;
        for (int s = 0; s < segs; ++s) {
            float uFrac = static_cast<float>(s) / static_cast<float>(segs);
            float theta = kTwoPi * uFrac;
            m.addVertex({std::cos(theta) * ringR, y, std::sin(theta) * ringR}, false, {uFrac, vFrac});
        }
    }
    uint32_t botIdx = m.addVertex({0.0f, -radius, 0.0f}, false, {0.5f, 0.0f});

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
    m.smoothShading = (segments >= 10);
    m.autoSmoothAngleDeg = 42.0f; // keeps caps crisp while cylinder wall shades smoothly
    int segs = std::max(3, segments);
    float hh = height * 0.5f;

    std::vector<uint32_t> topRing(segs), botRing(segs);
    for (int i = 0; i < segs; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(segs);
        float a = kTwoPi * u;
        float x = std::cos(a) * radius;
        float z = std::sin(a) * radius;
        botRing[i] = m.addVertex({x, -hh, z}, false, {u, 0.0f});
    }
    for (int i = 0; i < segs; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(segs);
        float a = kTwoPi * u;
        float x = std::cos(a) * radius;
        float z = std::sin(a) * radius;
        topRing[i] = m.addVertex({x, hh, z}, false, {u, 1.0f});
    }

    for (int i = 0; i < segs; ++i) {
        int n = (i + 1) % segs;
        m.addFace({botRing[i], topRing[i], topRing[n], botRing[n]});
    }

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
    m.smoothShading = true;
    m.autoSmoothAngleDeg = 42.0f;
    int segs = std::max(3, segments);
    float hh = height * 0.5f;

    uint32_t apex = m.addVertex({0.0f, hh, 0.0f}, false, {0.5f, 1.0f});
    std::vector<uint32_t> ring(segs);
    for (int i = 0; i < segs; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(segs);
        float a = kTwoPi * u;
        ring[i] = m.addVertex({std::cos(a) * radius, -hh, std::sin(a) * radius}, false, {u, 0.0f});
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
    m.smoothShading = true;
    m.autoSmoothAngleDeg = 60.0f;
    int ma = std::max(6, majorSegs);
    int mi = std::max(4, minorSegs);

    for (int i = 0; i < ma; ++i) {
        float uFrac = static_cast<float>(i) / static_cast<float>(ma);
        float u = kTwoPi * uFrac;
        float cu = std::cos(u), su = std::sin(u);
        for (int j = 0; j < mi; ++j) {
            float vFrac = static_cast<float>(j) / static_cast<float>(mi);
            float v = kTwoPi * vFrac;
            float cv = std::cos(v), sv = std::sin(v);
            float r = majorRadius + minorRadius * cv;
            m.addVertex({r * cu, minorRadius * sv, r * su}, false, {uFrac, vFrac});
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
    Mesh m = makeCylinder(radius, height, std::max(3, sides));
    m.smoothShading = false;
    for (auto& f : m.faces) f.smooth = false;
    return m;
}

Mesh makeIcoSphere(float radius, int subdivisions) {
    Mesh m;
    m.smoothShading = true;
    m.autoSmoothAngleDeg = 60.0f;
    int sub = std::clamp(subdivisions, 0, 4);

    const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
    const Vec3 baseVerts[12] = {
        {-1,  t,  0}, { 1,  t,  0}, {-1, -t,  0}, { 1, -t,  0},
        { 0, -1,  t}, { 0,  1,  t}, { 0, -1, -t}, { 0,  1, -t},
        { t,  0, -1}, { t,  0,  1}, {-t,  0, -1}, {-t,  0,  1}
    };
    for (const auto& p : baseVerts) {
        m.addVertex(p.normalized() * radius);
    }

    std::vector<std::array<uint32_t, 3>> tris = {
        {0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11},
        {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
        {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9},
        {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}
    };

    for (int s = 0; s < sub; ++s) {
        std::unordered_map<EdgeKey, uint32_t, EdgeKeyHash> midCache;
        auto getMid = [&](uint32_t a, uint32_t b) -> uint32_t {
            EdgeKey ek(a, b);
            auto it = midCache.find(ek);
            if (it != midCache.end()) return it->second;
            Vec3 mid = ((m.vertices[a].pos + m.vertices[b].pos) * 0.5f).normalized() * radius;
            uint32_t idx = m.addVertex(mid);
            midCache.emplace(ek, idx);
            return idx;
        };
        std::vector<std::array<uint32_t, 3>> nextTris;
        nextTris.reserve(tris.size() * 4);
        for (const auto& tr : tris) {
            uint32_t m01 = getMid(tr[0], tr[1]);
            uint32_t m12 = getMid(tr[1], tr[2]);
            uint32_t m20 = getMid(tr[2], tr[0]);
            nextTris.push_back({tr[0], m01, m20});
            nextTris.push_back({tr[1], m12, m01});
            nextTris.push_back({tr[2], m20, m12});
            nextTris.push_back({m01, m12, m20});
        }
        tris = std::move(nextTris);
    }

    for (const auto& tr : tris) {
        m.addFace({tr[0], tr[1], tr[2]});
    }
    m.projectUVs(UVProjection::Spherical, 1.0f);
    m.recomputeNormals();
    return m;
}

Mesh makeCapsule(float radius, float cylinderHeight, int segments, int capRings) {
    Mesh m;
    m.smoothShading = true;
    m.autoSmoothAngleDeg = 60.0f;
    int segs = std::max(8, segments);
    int cr = std::max(2, capRings);
    float hh = std::max(0.0f, cylinderHeight) * 0.5f;

    uint32_t topPole = m.addVertex({0.0f, hh + radius, 0.0f}, false, {0.5f, 1.0f});
    std::vector<uint32_t> ringStarts;

    // Top hemisphere rings (from pole down to equator)
    for (int r = 1; r <= cr; ++r) {
        float phi = kHalfPi * static_cast<float>(r) / static_cast<float>(cr);
        float y = hh + std::cos(phi) * radius;
        float ringR = std::sin(phi) * radius;
        float vCoord = 1.0f - 0.35f * (static_cast<float>(r) / static_cast<float>(cr));
        ringStarts.push_back(static_cast<uint32_t>(m.vertices.size()));
        for (int s = 0; s < segs; ++s) {
            float u = static_cast<float>(s) / static_cast<float>(segs);
            float th = kTwoPi * u;
            m.addVertex({std::cos(th) * ringR, y, std::sin(th) * ringR}, false, {u, vCoord});
        }
    }

    // Bottom hemisphere rings (from equator down to bottom pole)
    for (int r = 0; r < cr; ++r) {
        float phi = kHalfPi + kHalfPi * static_cast<float>(r) / static_cast<float>(cr);
        float y = -hh + std::cos(phi) * radius;
        float ringR = std::sin(phi) * radius;
        float vCoord = 0.35f * (1.0f - static_cast<float>(r) / static_cast<float>(cr));
        ringStarts.push_back(static_cast<uint32_t>(m.vertices.size()));
        for (int s = 0; s < segs; ++s) {
            float u = static_cast<float>(s) / static_cast<float>(segs);
            float th = kTwoPi * u;
            m.addVertex({std::cos(th) * ringR, y, std::sin(th) * ringR}, false, {u, vCoord});
        }
    }

    uint32_t botPole = m.addVertex({0.0f, -hh - radius, 0.0f}, false, {0.5f, 0.0f});

    // Top pole fan
    uint32_t firstRing = ringStarts.front();
    for (int s = 0; s < segs; ++s) {
        uint32_t sn = static_cast<uint32_t>((s + 1) % segs);
        m.addFace({topPole, firstRing + sn, firstRing + static_cast<uint32_t>(s)});
    }
    // Quad rings
    for (size_t ri = 0; ri + 1 < ringStarts.size(); ++ri) {
        uint32_t r0 = ringStarts[ri];
        uint32_t r1 = ringStarts[ri + 1];
        for (int s = 0; s < segs; ++s) {
            uint32_t sn = static_cast<uint32_t>((s + 1) % segs);
            m.addFace({r0 + static_cast<uint32_t>(s), r0 + sn, r1 + sn, r1 + static_cast<uint32_t>(s)});
        }
    }
    // Bottom pole fan
    uint32_t lastRing = ringStarts.back();
    for (int s = 0; s < segs; ++s) {
        uint32_t sn = static_cast<uint32_t>((s + 1) % segs);
        m.addFace({botPole, lastRing + static_cast<uint32_t>(s), lastRing + sn});
    }

    m.recomputeNormals();
    return m;
}

Mesh makePyramid(float baseSize, float height) {
    Mesh m;
    m.smoothShading = false;
    float h = baseSize * 0.5f;
    float hh = height * 0.5f;
    uint32_t v0 = m.addVertex({-h, -hh,  h}, false, {0, 0});
    uint32_t v1 = m.addVertex({ h, -hh,  h}, false, {1, 0});
    uint32_t v2 = m.addVertex({ h, -hh, -h}, false, {1, 1});
    uint32_t v3 = m.addVertex({-h, -hh, -h}, false, {0, 1});
    uint32_t apex = m.addVertex({0.0f, hh, 0.0f}, false, {0.5f, 0.5f});

    m.addFace({v0, v1, apex}); // front
    m.addFace({v1, v2, apex}); // right
    m.addFace({v2, v3, apex}); // back
    m.addFace({v3, v0, apex}); // left
    m.addFace({v3, v2, v1, v0}); // bottom (-Y)
    m.recomputeNormals();
    return m;
}

Mesh makeTube(float outerRadius, float innerRadius, float height, int segments) {
    Mesh m;
    m.smoothShading = true;
    m.autoSmoothAngleDeg = 42.0f;
    int segs = std::max(6, segments);
    float rOut = std::max(outerRadius, 0.05f);
    float rIn = std::clamp(innerRadius, 0.01f, rOut * 0.92f);
    float hh = height * 0.5f;

    std::vector<uint32_t> ob(segs), ot(segs), ib(segs), it(segs);
    for (int i = 0; i < segs; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(segs);
        float a = kTwoPi * u;
        float ca = std::cos(a), sa = std::sin(a);
        ob[i] = m.addVertex({ca * rOut, -hh, sa * rOut}, false, {u, 0.0f});
        ot[i] = m.addVertex({ca * rOut,  hh, sa * rOut}, false, {u, 1.0f});
        ib[i] = m.addVertex({ca * rIn,  -hh, sa * rIn}, false, {u, 0.0f});
        it[i] = m.addVertex({ca * rIn,   hh, sa * rIn}, false, {u, 1.0f});
    }

    for (int i = 0; i < segs; ++i) {
        int n = (i + 1) % segs;
        // Outer wall (outward)
        m.addFace({ob[i], ot[i], ot[n], ob[n]});
        // Inner wall (inward toward hole center)
        m.addFace({ib[i], ib[n], it[n], it[i]});
        // Top rim (+Y)
        m.addFace({ot[i], it[i], it[n], ot[n]});
        // Bottom rim (-Y)
        m.addFace({ob[i], ob[n], ib[n], ib[i]});
    }
    m.recomputeNormals();
    return m;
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
        case PrimitiveType::IcoSphere: return makeIcoSphere(0.6f, 2);
        case PrimitiveType::Capsule: return makeCapsule(0.35f, 0.7f, 16, 6);
        case PrimitiveType::Pyramid: return makePyramid(1.1f, 1.1f);
        case PrimitiveType::Tube: return makeTube(0.55f, 0.34f, 1.0f, 20);
    }
    return makeCube(1.0f);
}

} // namespace tmesh
