#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace tmesh {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;
constexpr float kEps = 1e-6f;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { return {x / s, y / s}; }
    float dot(const Vec2& o) const { return x * o.x + y * o.y; }
    float lengthSq() const { return x * x + y * y; }
    float length() const { return std::sqrt(lengthSq()); }
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator*(const Vec3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }

    float& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
    float operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }

    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const {
        return {
            y * o.z - z * o.y,
            z * o.x - x * o.z,
            x * o.y - y * o.x
        };
    }
    float lengthSq() const { return x * x + y * y + z * z; }
    float length() const { return std::sqrt(lengthSq()); }
    Vec3 normalized(const Vec3& fallback = {0.0f, 1.0f, 0.0f}) const {
        float len = length();
        if (len < 1e-8f) return fallback;
        return *this / len;
    }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }

inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) {
    return a * (1.0f - t) + b * t;
}

struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    constexpr Vec4() = default;
    constexpr Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr Vec4(const Vec3& v, float w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
    Vec3 xyz() const { return {x, y, z}; }
};

struct Quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    static Quat identity() { return {0.0f, 0.0f, 0.0f, 1.0f}; }

    static Quat fromAxisAngle(const Vec3& axis, float radians) {
        Vec3 n = axis.normalized({0.0f, 1.0f, 0.0f});
        float half = radians * 0.5f;
        float s = std::sin(half);
        return {n.x * s, n.y * s, n.z * s, std::cos(half)};
    }

    static Quat fromEulerDegrees(const Vec3& deg) {
        Quat qx = fromAxisAngle({1.0f, 0.0f, 0.0f}, deg.x * kDegToRad);
        Quat qy = fromAxisAngle({0.0f, 1.0f, 0.0f}, deg.y * kDegToRad);
        Quat qz = fromAxisAngle({0.0f, 0.0f, 1.0f}, deg.z * kDegToRad);
        return (qy * qx * qz).normalized();
    }

    Quat normalized() const {
        float l = std::sqrt(x * x + y * y + z * z + w * w);
        if (l < 1e-8f) return identity();
        return {x / l, y / l, z / l, w / l};
    }

    Quat conjugate() const { return {-x, -y, -z, w}; }

    Quat operator*(const Quat& o) const {
        return {
            w * o.x + x * o.w + y * o.z - z * o.y,
            w * o.y - x * o.z + y * o.w + z * o.x,
            w * o.z + x * o.y - y * o.x + z * o.w,
            w * o.w - x * o.x - y * o.y - z * o.z
        };
    }

    Vec3 rotate(const Vec3& v) const {
        Vec3 qv{x, y, z};
        Vec3 t = 2.0f * qv.cross(v);
        return v + w * t + qv.cross(t);
    }
};

// Column-major 4x4 matrix matching OpenGL ES conventions.
struct Mat4 {
    std::array<float, 16> m{};

    static Mat4 identity() {
        Mat4 r;
        r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
        return r;
    }

    float& operator()(int row, int col) { return m[col * 4 + row]; }
    float operator()(int row, int col) const { return m[col * 4 + row]; }

    Mat4 operator*(const Mat4& b) const {
        Mat4 r;
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    sum += (*this)(row, k) * b(k, col);
                }
                r(row, col) = sum;
            }
        }
        return r;
    }

    Vec4 operator*(const Vec4& v) const {
        return {
            m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w,
            m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
            m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w,
            m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w
        };
    }

    Vec3 transformPoint(const Vec3& p) const {
        Vec4 r = (*this) * Vec4(p, 1.0f);
        if (std::fabs(r.w) > 1e-8f) {
            return {r.x / r.w, r.y / r.w, r.z / r.w};
        }
        return r.xyz();
    }

    Vec3 transformVector(const Vec3& v) const {
        Vec4 r = (*this) * Vec4(v, 0.0f);
        return r.xyz();
    }

    static Mat4 translate(const Vec3& t) {
        Mat4 r = identity();
        r(0, 3) = t.x;
        r(1, 3) = t.y;
        r(2, 3) = t.z;
        return r;
    }

    static Mat4 scale(const Vec3& s) {
        Mat4 r = identity();
        r(0, 0) = s.x;
        r(1, 1) = s.y;
        r(2, 2) = s.z;
        return r;
    }

    static Mat4 fromQuat(const Quat& q_in) {
        Quat q = q_in.normalized();
        Mat4 r = identity();
        float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
        float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
        float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;

        r(0, 0) = 1.0f - 2.0f * (yy + zz);
        r(0, 1) = 2.0f * (xy - wz);
        r(0, 2) = 2.0f * (xz + wy);
        r(1, 0) = 2.0f * (xy + wz);
        r(1, 1) = 1.0f - 2.0f * (xx + zz);
        r(1, 2) = 2.0f * (yz - wx);
        r(2, 0) = 2.0f * (xz - wy);
        r(2, 1) = 2.0f * (yz + wx);
        r(2, 2) = 1.0f - 2.0f * (xx + yy);
        return r;
    }

    static Mat4 trs(const Vec3& t, const Quat& q, const Vec3& s) {
        return translate(t) * fromQuat(q) * scale(s);
    }

    static Mat4 perspective(float fovYRad, float aspect, float zNear, float zFar) {
        Mat4 r;
        float f = 1.0f / std::tan(fovYRad * 0.5f);
        r(0, 0) = f / std::max(aspect, 1e-4f);
        r(1, 1) = f;
        r(2, 2) = (zFar + zNear) / (zNear - zFar);
        r(2, 3) = (2.0f * zFar * zNear) / (zNear - zFar);
        r(3, 2) = -1.0f;
        return r;
    }

    static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
        Vec3 f = (target - eye).normalized({0.0f, 0.0f, -1.0f});
        Vec3 s = f.cross(up).normalized({1.0f, 0.0f, 0.0f});
        Vec3 u = s.cross(f);

        Mat4 r = identity();
        r(0, 0) = s.x;  r(0, 1) = s.y;  r(0, 2) = s.z;  r(0, 3) = -s.dot(eye);
        r(1, 0) = u.x;  r(1, 1) = u.y;  r(1, 2) = u.z;  r(1, 3) = -u.dot(eye);
        r(2, 0) = -f.x; r(2, 1) = -f.y; r(2, 2) = -f.z; r(2, 3) = f.dot(eye);
        return r;
    }

    Mat4 inverse() const {
        const auto& a = m;
        std::array<float, 16> inv{};

        inv[0] = a[5]*a[10]*a[15] - a[5]*a[11]*a[14] - a[9]*a[6]*a[15] + a[9]*a[7]*a[14] + a[13]*a[6]*a[11] - a[13]*a[7]*a[10];
        inv[4] = -a[4]*a[10]*a[15] + a[4]*a[11]*a[14] + a[8]*a[6]*a[15] - a[8]*a[7]*a[14] - a[12]*a[6]*a[11] + a[12]*a[7]*a[10];
        inv[8] = a[4]*a[9]*a[15] - a[4]*a[11]*a[13] - a[8]*a[5]*a[15] + a[8]*a[7]*a[13] + a[12]*a[5]*a[11] - a[12]*a[7]*a[9];
        inv[12] = -a[4]*a[9]*a[14] + a[4]*a[10]*a[13] + a[8]*a[5]*a[14] - a[8]*a[6]*a[13] - a[12]*a[5]*a[10] + a[12]*a[6]*a[9];
        inv[1] = -a[1]*a[10]*a[15] + a[1]*a[11]*a[14] + a[9]*a[2]*a[15] - a[9]*a[3]*a[14] - a[13]*a[2]*a[11] + a[13]*a[3]*a[10];
        inv[5] = a[0]*a[10]*a[15] - a[0]*a[11]*a[14] - a[8]*a[2]*a[15] + a[8]*a[3]*a[14] + a[12]*a[2]*a[11] - a[12]*a[3]*a[10];
        inv[9] = -a[0]*a[9]*a[15] + a[0]*a[11]*a[13] + a[8]*a[1]*a[15] - a[8]*a[3]*a[13] - a[12]*a[1]*a[11] + a[12]*a[3]*a[9];
        inv[13] = a[0]*a[9]*a[14] - a[0]*a[10]*a[13] - a[8]*a[1]*a[14] + a[8]*a[2]*a[13] + a[12]*a[1]*a[10] - a[12]*a[2]*a[9];
        inv[2] = a[1]*a[6]*a[15] - a[1]*a[7]*a[14] - a[5]*a[2]*a[15] + a[5]*a[3]*a[14] + a[13]*a[2]*a[7] - a[13]*a[3]*a[6];
        inv[6] = -a[0]*a[6]*a[15] + a[0]*a[7]*a[14] + a[4]*a[2]*a[15] - a[4]*a[3]*a[14] - a[12]*a[2]*a[7] + a[12]*a[3]*a[6];
        inv[10] = a[0]*a[5]*a[15] - a[0]*a[7]*a[13] - a[4]*a[1]*a[15] + a[4]*a[3]*a[13] + a[12]*a[1]*a[7] - a[12]*a[3]*a[5];
        inv[14] = -a[0]*a[5]*a[14] + a[0]*a[6]*a[13] + a[4]*a[1]*a[14] - a[4]*a[2]*a[13] - a[12]*a[1]*a[6] + a[12]*a[2]*a[5];
        inv[3] = -a[1]*a[6]*a[11] + a[1]*a[7]*a[10] + a[5]*a[2]*a[11] - a[5]*a[3]*a[10] - a[9]*a[2]*a[7] + a[9]*a[3]*a[6];
        inv[7] = a[0]*a[6]*a[11] - a[0]*a[7]*a[10] - a[4]*a[2]*a[11] + a[4]*a[3]*a[10] + a[8]*a[2]*a[7] - a[8]*a[3]*a[6];
        inv[11] = -a[0]*a[5]*a[11] + a[0]*a[7]*a[9] + a[4]*a[1]*a[11] - a[4]*a[3]*a[9] - a[8]*a[1]*a[7] + a[8]*a[3]*a[5];
        inv[15] = a[0]*a[5]*a[10] - a[0]*a[6]*a[9] - a[4]*a[1]*a[10] + a[4]*a[2]*a[9] + a[8]*a[1]*a[6] - a[8]*a[2]*a[5];

        float det = a[0]*inv[0] + a[1]*inv[4] + a[2]*inv[8] + a[3]*inv[12];
        if (std::fabs(det) < 1e-10f) return identity();
        float invDet = 1.0f / det;
        Mat4 r;
        for (int i = 0; i < 16; ++i) r.m[i] = inv[i] * invDet;
        return r;
    }

    Mat4 transpose() const {
        Mat4 r;
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row)
                r(c, row) = (*this)(row, c);
        return r;
    }
};

struct Ray {
    Vec3 origin;
    Vec3 dir; // normalized
};

struct AABB {
    Vec3 min{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vec3 max{-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max()};

    void expand(const Vec3& p) {
        min.x = std::min(min.x, p.x); min.y = std::min(min.y, p.y); min.z = std::min(min.z, p.z);
        max.x = std::max(max.x, p.x); max.y = std::max(max.y, p.y); max.z = std::max(max.z, p.z);
    }

    bool valid() const { return min.x <= max.x && min.y <= max.y && min.z <= max.z; }
    Vec3 center() const { return valid() ? (min + max) * 0.5f : Vec3{}; }
    Vec3 size() const { return valid() ? (max - min) : Vec3{}; }
};

inline float snapScalar(float v, float step) {
    if (step <= 1e-6f) return v;
    return std::round(v / step) * step;
}

inline Vec3 snapVec3(const Vec3& v, float step) {
    return {snapScalar(v.x, step), snapScalar(v.y, step), snapScalar(v.z, step)};
}

inline float snapAngleDeg(float deg, float stepDeg) {
    if (stepDeg <= 1e-6f) return deg;
    return std::round(deg / stepDeg) * stepDeg;
}

inline bool rayTriangleIntersect(
    const Ray& ray,
    const Vec3& v0,
    const Vec3& v1,
    const Vec3& v2,
    float& outT,
    Vec3& outHit
) {
    Vec3 e1 = v1 - v0;
    Vec3 e2 = v2 - v0;
    Vec3 h = ray.dir.cross(e2);
    float a = e1.dot(h);
    if (std::fabs(a) < 1e-7f) return false;
    float f = 1.0f / a;
    Vec3 s = ray.origin - v0;
    float u = f * s.dot(h);
    if (u < -1e-5f || u > 1.0f + 1e-5f) return false;
    Vec3 q = s.cross(e1);
    float v = f * ray.dir.dot(q);
    if (v < -1e-5f || u + v > 1.0f + 1e-5f) return false;
    float t = f * e2.dot(q);
    if (t > 1e-5f) {
        outT = t;
        outHit = ray.origin + ray.dir * t;
        return true;
    }
    return false;
}

inline Ray unprojectRay(const Vec2& screenPx, float width, float height, const Mat4& viewProjInv) {
    float ndcX = (2.0f * screenPx.x) / std::max(width, 1.0f) - 1.0f;
    float ndcY = 1.0f - (2.0f * screenPx.y) / std::max(height, 1.0f);
    Vec3 pNear = viewProjInv.transformPoint({ndcX, ndcY, -1.0f});
    Vec3 pFar = viewProjInv.transformPoint({ndcX, ndcY, 1.0f});
    return {pNear, (pFar - pNear).normalized({0.0f, 0.0f, -1.0f})};
}

inline bool projectToScreen(const Vec3& world, const Mat4& viewProj, float width, float height, Vec2& outPx, float& outDepth) {
    Vec4 clip = viewProj * Vec4(world, 1.0f);
    if (clip.w <= 1e-5f) return false;
    float ndcX = clip.x / clip.w;
    float ndcY = clip.y / clip.w;
    float ndcZ = clip.z / clip.w;
    outPx.x = (ndcX * 0.5f + 0.5f) * width;
    outPx.y = (0.5f - ndcY * 0.5f) * height;
    outDepth = ndcZ;
    return ndcZ >= -1.0f && ndcZ <= 1.0f;
}

} // namespace tmesh
