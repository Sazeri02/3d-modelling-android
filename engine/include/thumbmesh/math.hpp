#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace tmesh {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kHalfPi = 1.57079632679489661923f;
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
    Vec2 operator-() const { return {-x, -y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { return {x / s, y / s}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    Vec2& operator*=(float s) { x *= s; y *= s; return *this; }

    float dot(const Vec2& o) const { return x * o.x + y * o.y; }
    float cross(const Vec2& o) const { return x * o.y - y * o.x; }
    float lengthSq() const { return x * x + y * y; }
    float length() const { return std::sqrt(lengthSq()); }
    bool isFinite() const { return std::isfinite(x) && std::isfinite(y); }
    Vec2 normalized(const Vec2& fallback = {1.0f, 0.0f}) const {
        float len = length();
        if (len < 1e-8f) return fallback;
        return *this / len;
    }
};

inline Vec2 lerp(const Vec2& a, const Vec2& b, float t) {
    return a * (1.0f - t) + b * t;
}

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
    bool isFinite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
    Vec3 normalized(const Vec3& fallback = {0.0f, 1.0f, 0.0f}) const {
        float len = length();
        if (len < 1e-8f || !std::isfinite(len)) return fallback;
        return *this / len;
    }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }

inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) {
    return a * (1.0f - t) + b * t;
}

inline Vec3 minVec3(const Vec3& a, const Vec3& b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
}

inline Vec3 maxVec3(const Vec3& a, const Vec3& b) {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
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
    bool isFinite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && std::isfinite(w); }
};

struct Mat4;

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

    // Intrinsic Y-X-Z Euler rotation: R = Ry(deg.y) * Rx(deg.x) * Rz(deg.z).
    static Quat fromEulerDegrees(const Vec3& deg) {
        Quat qx = fromAxisAngle({1.0f, 0.0f, 0.0f}, deg.x * kDegToRad);
        Quat qy = fromAxisAngle({0.0f, 1.0f, 0.0f}, deg.y * kDegToRad);
        Quat qz = fromAxisAngle({0.0f, 0.0f, 1.0f}, deg.z * kDegToRad);
        return (qy * qx * qz).normalized();
    }

    // Exact inverse of fromEulerDegrees (Y-X-Z intrinsic order).
    Vec3 toEulerDegrees() const {
        Quat q = normalized();
        float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
        float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
        float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;

        float r00 = 1.0f - 2.0f * (yy + zz);
        float r02 = 2.0f * (xz + wy);
        float r10 = 2.0f * (xy + wz);
        float r11 = 1.0f - 2.0f * (xx + zz);
        float r12 = 2.0f * (yz - wx);
        float r20 = 2.0f * (xz - wy);
        float r22 = 1.0f - 2.0f * (xx + yy);

        float sinX = std::clamp(-r12, -1.0f, 1.0f);
        float rx = std::asin(sinX);
        float ry = 0.0f;
        float rz = 0.0f;
        if (std::fabs(std::cos(rx)) > 1e-4f) {
            ry = std::atan2(r02, r22);
            rz = std::atan2(r10, r11);
        } else {
            ry = std::atan2(-r20, r00);
            rz = 0.0f;
        }
        return {rx * kRadToDeg, ry * kRadToDeg, rz * kRadToDeg};
    }

    Quat normalized() const {
        float l = std::sqrt(x * x + y * y + z * z + w * w);
        if (l < 1e-8f || !std::isfinite(l)) return identity();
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

    static Quat slerp(const Quat& aIn, const Quat& bIn, float t) {
        Quat a = aIn.normalized();
        Quat b = bIn.normalized();
        float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        if (dot < 0.0f) {
            b = {-b.x, -b.y, -b.z, -b.w};
            dot = -dot;
        }
        if (dot > 0.9995f) {
            return Quat{
                a.x + t * (b.x - a.x),
                a.y + t * (b.y - a.y),
                a.z + t * (b.z - a.z),
                a.w + t * (b.w - a.w)
            }.normalized();
        }
        float theta0 = std::acos(std::clamp(dot, -1.0f, 1.0f));
        float theta = theta0 * t;
        float sinTheta = std::sin(theta);
        float sinTheta0 = std::sin(theta0);
        float s0 = std::cos(theta) - dot * sinTheta / sinTheta0;
        float s1 = sinTheta / sinTheta0;
        return Quat{
            s0 * a.x + s1 * b.x,
            s0 * a.y + s1 * b.y,
            s0 * a.z + s1 * b.z,
            s0 * a.w + s1 * b.w
        }.normalized();
    }

    static Quat fromRotationBasis(const Vec3& c0, const Vec3& c1, const Vec3& c2) {
        // Columns are the 3 orthonormal basis axes (right, up, forward)
        float trace = c0.x + c1.y + c2.z;
        Quat q;
        if (trace > 0.0f) {
            float s = std::sqrt(trace + 1.0f) * 2.0f;
            q.w = 0.25f * s;
            q.x = (c1.z - c2.y) / s;
            q.y = (c2.x - c0.z) / s;
            q.z = (c0.y - c1.x) / s;
        } else if (c0.x > c1.y && c0.x > c2.z) {
            float s = std::sqrt(1.0f + c0.x - c1.y - c2.z) * 2.0f;
            q.w = (c1.z - c2.y) / s;
            q.x = 0.25f * s;
            q.y = (c1.x + c0.y) / s;
            q.z = (c2.x + c0.z) / s;
        } else if (c1.y > c2.z) {
            float s = std::sqrt(1.0f + c1.y - c0.x - c2.z) * 2.0f;
            q.w = (c2.x - c0.z) / s;
            q.x = (c1.x + c0.y) / s;
            q.y = 0.25f * s;
            q.z = (c2.y + c1.z) / s;
        } else {
            float s = std::sqrt(1.0f + c2.z - c0.x - c1.y) * 2.0f;
            q.w = (c0.y - c1.x) / s;
            q.x = (c2.x + c0.z) / s;
            q.y = (c2.y + c1.z) / s;
            q.z = 0.25f * s;
        }
        return q.normalized();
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

    float determinant3x3() const {
        const auto& a = m;
        return a[0] * (a[5] * a[10] - a[6] * a[9]) -
               a[4] * (a[1] * a[10] - a[2] * a[9]) +
               a[8] * (a[1] * a[6] - a[2] * a[5]);
    }

    void decomposeTRS(Vec3& outT, Quat& outR, Vec3& outS) const {
        outT = {m[12], m[13], m[14]};
        Vec3 c0{m[0], m[1], m[2]};
        Vec3 c1{m[4], m[5], m[6]};
        Vec3 c2{m[8], m[9], m[10]};
        outS = {c0.length(), c1.length(), c2.length()};
        if (determinant3x3() < 0.0f) outS.x = -outS.x;
        Vec3 r0 = outS.x != 0.0f ? c0 / outS.x : Vec3{1, 0, 0};
        Vec3 r1 = outS.y != 0.0f ? c1 / outS.y : Vec3{0, 1, 0};
        Vec3 r2 = outS.z != 0.0f ? c2 / outS.z : Vec3{0, 0, 1};
        outR = Quat::fromRotationBasis(r0, r1, r2);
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

    static Mat4 ortho(float left, float right, float bottom, float top, float zNear, float zFar) {
        Mat4 r = identity();
        float rl = right - left;
        float tb = top - bottom;
        float fn = zFar - zNear;
        if (std::fabs(rl) < 1e-6f || std::fabs(tb) < 1e-6f || std::fabs(fn) < 1e-6f) return r;
        r(0, 0) = 2.0f / rl;
        r(1, 1) = 2.0f / tb;
        r(2, 2) = -2.0f / fn;
        r(0, 3) = -(right + left) / rl;
        r(1, 3) = -(top + bottom) / tb;
        r(2, 3) = -(zFar + zNear) / fn;
        return r;
    }

    static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
        Vec3 f = (target - eye).normalized({0.0f, 0.0f, -1.0f});
        Vec3 upRef = up;
        if (std::fabs(f.dot(upRef.normalized())) > 0.999f) {
            upRef = {0.0f, 0.0f, -1.0f};
        }
        Vec3 s = f.cross(upRef).normalized({1.0f, 0.0f, 0.0f});
        Vec3 u = s.cross(f);

        Mat4 r = identity();
        r(0, 0) = s.x;  r(0, 1) = s.y;  r(0, 2) = s.z;  r(0, 3) = -s.dot(eye);
        r(1, 0) = u.x;  r(1, 1) = u.y;  r(1, 2) = u.z;  r(1, 3) = -u.dot(eye);
        r(2, 0) = -f.x; r(2, 1) = -f.y; r(2, 2) = -f.z; r(2, 3) = f.dot(eye);
        return r;
    }

    bool tryInverse(Mat4& result) const {
        // Cofactors may overflow or underflow float even when the inverse fits.
        std::array<double, 16> a, inv;
        std::copy(m.begin(), m.end(), a.begin());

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

        const double det = a[0]*inv[0] + a[1]*inv[4] + a[2]*inv[8] + a[3]*inv[12];
        double threshold = 1e-10;
        if (a[3] == 0 && a[7] == 0 && a[11] == 0 && a[15] == 1) {
            // Judge an affine basis relative to its column lengths. A pair of
            // 1% scales has determinant 1e-12 but can be perfectly invertible.
            for (int i : {0, 4, 8})
                threshold *= std::max({std::abs(a[i]), std::abs(a[i+1]), std::abs(a[i+2])});
        }
        if (!std::isfinite(det) || std::abs(det) <= threshold) return false;
        Mat4 candidate;
        for (int i = 0; i < 16; ++i) {
            const double value = inv[i] / det;
            if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max()) return false;
            candidate.m[i] = static_cast<float>(value);
        }
        result = candidate;
        return true;
    }

    Mat4 inverse() const {
        Mat4 result;
        return tryInverse(result) ? result : identity();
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

    void expand(const AABB& o) {
        if (!o.valid()) return;
        expand(o.min);
        expand(o.max);
    }

    bool valid() const { return min.x <= max.x && min.y <= max.y && min.z <= max.z; }
    Vec3 center() const { return valid() ? (min + max) * 0.5f : Vec3{}; }
    Vec3 size() const { return valid() ? (max - min) : Vec3{}; }

    bool intersects(const AABB& o, float eps = 1e-5f) const {
        if (!valid() || !o.valid()) return false;
        return (min.x <= o.max.x + eps && max.x >= o.min.x - eps) &&
               (min.y <= o.max.y + eps && max.y >= o.min.y - eps) &&
               (min.z <= o.max.z + eps && max.z >= o.min.z - eps);
    }

    bool intersectsRay(const Ray& ray, float& outTMin, float& outTMax) const {
        if (!valid()) return false;
        float tmin = -std::numeric_limits<float>::max();
        float tmax = std::numeric_limits<float>::max();
        for (int a = 0; a < 3; ++a) {
            if (std::fabs(ray.dir[a]) < 1e-8f) {
                if (ray.origin[a] < min[a] || ray.origin[a] > max[a]) return false;
            } else {
                float invD = 1.0f / ray.dir[a];
                float t0 = (min[a] - ray.origin[a]) * invD;
                float t1 = (max[a] - ray.origin[a]) * invD;
                if (t0 > t1) std::swap(t0, t1);
                tmin = std::max(tmin, t0);
                tmax = std::min(tmax, t1);
                if (tmax < tmin) return false;
            }
        }
        if (tmax < 0.0f) return false;
        outTMin = std::max(0.0f, tmin);
        outTMax = tmax;
        return true;
    }

    AABB transformed(const Mat4& mat) const {
        if (!valid()) return {};
        AABB out;
        for (int i = 0; i < 8; ++i) {
            Vec3 corner{
                (i & 1) ? max.x : min.x,
                (i & 2) ? max.y : min.y,
                (i & 4) ? max.z : min.z
            };
            out.expand(mat.transformPoint(corner));
        }
        return out;
    }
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

inline bool rayPlaneIntersect(
    const Ray& ray,
    const Vec3& planePoint,
    const Vec3& planeNormal,
    float& outT,
    Vec3& outHit
) {
    float denom = planeNormal.dot(ray.dir);
    if (std::fabs(denom) < 1e-6f) return false;
    float t = (planePoint - ray.origin).dot(planeNormal) / denom;
    if (t < 0.0f) return false;
    outT = t;
    outHit = ray.origin + ray.dir * t;
    return true;
}

// Closest parameter t1 on line (p1 + t1*d1) to line (p2 + t2*d2).
inline bool closestLineToRayParam(
    const Vec3& lineOrigin,
    const Vec3& lineDir,
    const Ray& ray,
    float& outLineT
) {
    Vec3 w0 = lineOrigin - ray.origin;
    float a = lineDir.dot(lineDir);
    float b = lineDir.dot(ray.dir);
    float c = ray.dir.dot(ray.dir);
    float d = lineDir.dot(w0);
    float e = ray.dir.dot(w0);
    float denom = a * c - b * b;
    if (std::fabs(denom) < 1e-7f) return false;
    outLineT = (b * e - c * d) / denom;
    return std::isfinite(outLineT);
}

inline float distancePointToSegment3D(const Vec3& p, const Vec3& a, const Vec3& b, float* outT = nullptr) {
    Vec3 ab = b - a;
    float lenSq = ab.lengthSq();
    float t = (lenSq < 1e-8f) ? 0.0f : std::clamp((p - a).dot(ab) / lenSq, 0.0f, 1.0f);
    if (outT) *outT = t;
    return (p - (a + ab * t)).length();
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
