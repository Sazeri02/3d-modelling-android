#include "renderer.hpp"

#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "ThumbMeshGL", __VA_ARGS__)

namespace tmesh::gl {

// --- CameraState ---

tmesh::Vec3 CameraState::eye() const {
    float cp = std::cos(pitchRad);
    return {
        target.x + distance * cp * std::sin(yawRad),
        target.y + distance * std::sin(pitchRad),
        target.z + distance * cp * std::cos(yawRad)
    };
}

tmesh::Vec3 CameraState::forward() const {
    return (target - eye()).normalized({0.0f, 0.0f, -1.0f});
}

tmesh::Vec3 CameraState::right() const {
    return {std::cos(yawRad), 0.f, -std::sin(yawRad)};
}

tmesh::Vec3 CameraState::up() const {
    return right().cross(forward()).normalized({0.0f, 1.0f, 0.0f});
}

float CameraState::orthoHalfHeight() const {
    return distance * std::tan(fovDeg * 0.5f * tmesh::kDegToRad);
}

float CameraState::worldUnitsPerPixel(float viewportHeight) const {
    return (2.0f * orthoHalfHeight()) / std::max(viewportHeight, 1.0f);
}

tmesh::Mat4 CameraState::viewMatrix() const {
    return tmesh::Mat4::lookAt(eye(), target, up());
}

tmesh::Mat4 CameraState::projMatrix(float width, float height) const {
    float aspect = width / std::max(height, 1.0f);
    if (orthographic) {
        float hh = orthoHalfHeight();
        float hw = hh * aspect;
        return tmesh::Mat4::ortho(-hw, hw, -hh, hh, -distance*4, distance*8);
    }
    return tmesh::Mat4::perspective(fovDeg * tmesh::kDegToRad, aspect, distance*0.002f, distance*100.f);
}

tmesh::Mat4 CameraState::viewProjMatrix(float width, float height) const {
    return projMatrix(width, height) * viewMatrix();
}

void CameraState::orbit(float dYaw, float dPitch) {
    animating = false;
    yawRad -= dYaw;
    pitchRad = std::clamp(pitchRad + dPitch, -1.54f, 1.54f);
}

void CameraState::pan(float dxPx, float dyPx, float viewportHeight) {
    animating = false;
    float wpp = worldUnitsPerPixel(viewportHeight);
    target += right() * (-dxPx * wpp) + up() * (dyPx * wpp);
}

void CameraState::zoom(float scale) {
    if (scale <= 1e-4f) return;
    animating = false;
    distance = std::clamp(distance / scale, 0.0001f, 1e6f);
}

void CameraState::frameBounds(const tmesh::AABB& box) {
    if (!box.valid()) return;
    animGoalTarget = box.center();
    const float radius = std::max(1e-4f, box.size().length()*0.5f);
    // Leave room for the top and bottom toolbars as well as the side gutters.
    const float halfAngle = std::atan(std::min(0.58f, aspect*0.88f) *
                                      std::tan(fovDeg*0.5f*tmesh::kDegToRad));
    animGoalDist = radius / (orthographic ? std::tan(halfAngle) : std::sin(halfAngle));
    animGoalYaw = yawRad;
    animGoalPitch = pitchRad;
    animating = true;
}

void CameraState::setPreset(int preset, bool animate) {
    // 0=Iso, 1=Front(+Z), 2=Right(+X), 3=Top(+Y), 4=Back(-Z), 5=Left(-X), 6=Bottom(-Y)
    float gy = 0.62f, gp = 0.42f;
    switch (preset) {
        case 0: gy = 0.62f; gp = 0.42f; break;
        case 1: gy = 0.0f; gp = 0.0f; break;
        case 2: gy = tmesh::kHalfPi; gp = 0.0f; break;
        case 3: gy = 0.0f; gp = tmesh::kHalfPi; break;
        case 4: gy = tmesh::kPi; gp = 0.0f; break;
        case 5: gy = -tmesh::kHalfPi; gp = 0.0f; break;
        case 6: gy = 0.0f; gp = -tmesh::kHalfPi; break;
        default: break;
    }
    if (!animate) {
        yawRad = gy;
        pitchRad = gp;
        animating = false;
    } else {
        animGoalTarget = target;
        animGoalDist = distance;
        // Shortest angular wrap for yaw
        float diff = std::fmod(gy - yawRad + tmesh::kPi, tmesh::kTwoPi);
        if (diff < 0.0f) diff += tmesh::kTwoPi;
        animGoalYaw = yawRad + (diff - tmesh::kPi);
        animGoalPitch = gp;
        animating = true;
    }
}

bool CameraState::stepAnimation(float dtSec) {
    if (!animating) return false;
    float alpha = 1.0f - std::exp(-14.0f * std::clamp(dtSec, 0.f, 0.25f));
    target = tmesh::lerp(target, animGoalTarget, alpha);
    yawRad += (animGoalYaw - yawRad) * alpha;
    pitchRad += (animGoalPitch - pitchRad) * alpha;
    distance += (animGoalDist - distance) * alpha;

    float err = (target - animGoalTarget).length() +
                std::fabs(animGoalYaw - yawRad) +
                std::fabs(animGoalPitch - pitchRad) +
                std::fabs(animGoalDist - distance) * 0.1f;
    if (err < 0.003f) {
        target = animGoalTarget;
        yawRad = animGoalYaw;
        pitchRad = animGoalPitch;
        distance = animGoalDist;
        animating = false;
    }
    return animating;
}

// --- GLSL ES 3.0 Shaders ---

namespace {

const char* kBgVert = R"(#version 300 es
layout(location = 0) in vec2 aPos;
out vec2 vUv;
void main() {
    vUv = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.9999, 1.0);
}
)";

const char* kBgFrag = R"(#version 300 es
precision mediump float;
in vec2 vUv;
out vec4 fragColor;
void main() {
    vec2 c = vUv - vec2(0.5, 0.54);
    float r = clamp(length(c * vec2(1.0, 1.18)) * 1.48, 0.0, 1.0);
    vec3 zenith = vec3(0.140, 0.172, 0.228);
    vec3 edge = vec3(0.062, 0.078, 0.108);
    vec3 col = mix(zenith, edge, r * r);
    // Subtle horizon warmth
    float horiz = exp(-abs(vUv.y - 0.45) * 6.5) * 0.025;
    col += vec3(0.08, 0.13, 0.20) * horiz;
    fragColor = vec4(col, 1.0);
}
)";

// Infinite analytical anti-aliased multi-scale ground grid (Blender / Maya style)
const char* kGridVert = R"(#version 300 es
layout(location = 0) in vec2 aPos;
uniform mat4 uVPInv;
out vec3 vNear;
out vec3 vFar;
void main() {
    vec4 n = uVPInv * vec4(aPos, -1.0, 1.0);
    vec4 f = uVPInv * vec4(aPos,  1.0, 1.0);
    vNear = n.xyz / max(abs(n.w), 1e-6) * sign(n.w);
    vFar  = f.xyz / max(abs(f.w), 1e-6) * sign(f.w);
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

const char* kGridFrag = R"(#version 300 es
precision highp float;
in vec3 vNear;
in vec3 vFar;
uniform mat4 uVP;
uniform vec3 uEyePos;
uniform int uOrtho;
uniform float uGridStep;
out vec4 fragColor;

float gridLine(vec2 coord, float scale, float lineWidth) {
    vec2 p = coord / scale;
    vec2 deriv = fwidth(p);
    vec2 g = abs(fract(p - 0.5) - 0.5) / max(deriv, vec2(1e-5));
    float l = min(g.x, g.y);
    return 1.0 - min(l / lineWidth, 1.0);
}

void main() {
    float denom = vFar.y - vNear.y;
    if (abs(denom) < 1e-6) discard;
    float t = -vNear.y / denom;
    if (t < 0.0 || t > 1.0) discard;

    vec3 worldPos = vNear + t * (vFar - vNear);
    vec4 clipPos = uVP * vec4(worldPos, 1.0);
    float ndcDepth = clipPos.z / max(clipPos.w, 1e-5);
    if (ndcDepth < -1.0 || ndcDepth > 1.0) discard;
    gl_FragDepth = ndcDepth * 0.5 + 0.5;

    float dist = length(worldPos.xz - uEyePos.xz);
    float maxDist = (uOrtho == 1) ? 90.0 : 48.0;
    float fade = clamp(1.0 - dist / maxDist, 0.0, 1.0);
    fade = fade * fade;

    // Grazing angle fade prevents horizon Moire
    vec3 viewDir = normalize(worldPos - uEyePos);
    float angleFade = smoothstep(0.015, 0.14, abs(viewDir.y));
    float totalFade = fade * ((uOrtho == 1) ? 1.0 : angleFade);
    if (totalFade < 0.005) discard;

    float subGrid   = gridLine(worldPos.xz, uGridStep, 1.0) * (1.0 - smoothstep(2.0, 14.0, dist));
    float unitGrid  = gridLine(worldPos.xz, 4.0*uGridStep, 1.15);
    float majorGrid = gridLine(worldPos.xz, 16.0*uGridStep, 1.4);

    vec3 col = vec3(0.55, 0.62, 0.72);
    float alpha = max(max(subGrid * 0.11, unitGrid * 0.22), majorGrid * 0.36);

    // Crisp X (red) and Z (blue) world axes
    vec2 axisDeriv = fwidth(worldPos.xz);
    float xAxis = 1.0 - clamp(abs(worldPos.z) / max(axisDeriv.y * 1.6, 1e-4), 0.0, 1.0);
    float zAxis = 1.0 - clamp(abs(worldPos.x) / max(axisDeriv.x * 1.6, 1e-4), 0.0, 1.0);

    if (xAxis > 0.01) {
        col = mix(col, vec3(0.95, 0.30, 0.30), xAxis);
        alpha = max(alpha, xAxis * 0.85);
    }
    if (zAxis > 0.01) {
        col = mix(col, vec3(0.28, 0.56, 0.98), zAxis);
        alpha = max(alpha, zAxis * 0.85);
    }

    alpha *= totalFade;
    if (alpha < 0.005) discard;
    fragColor = vec4(col, alpha);
}
)";

// Interleaved cached mesh vertex: pos(3), normal(3), color(4), pbr(metallic, roughness)(2), emissive(3) = 15 floats
const char* kSurfVert = R"(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aPBR;      // x=metallic, y=roughness
layout(location = 4) in vec3 aEmissive; // also encodes selection tint cleanly

uniform mat4 uVP;
uniform mat4 uModel;
uniform mat3 uNormalMat;

out vec3 vWorldPos;
out vec3 vNormal;
out vec4 vColor;
out vec2 vPBR;
out vec3 vEmissive;

void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    vNormal = normalize(uNormalMat * aNormal);
    vColor = aColor;
    vPBR = aPBR;
    vEmissive = aEmissive;
    gl_Position = uVP * wp;
}
)";

const char* kSurfFrag = R"(#version 300 es
precision highp float;

in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;
in vec2 vPBR;
in vec3 vEmissive;

uniform vec3 uEyePos;
uniform int uMode; // 0=PBR, 1=MatCapClay, 2=Wireframe, 3=XRay, 4=ClayRed, 5=Chrome, 6=NormalMap
uniform int uShowBackfaces;
uniform mat4 uView;

out vec4 fragColor;

float distGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float ndh = max(dot(N, H), 0.0);
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    return a2 / max(3.14159265 * d * d, 0.0001);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 acesToneMap(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// Analytical studio environment cubemap approximation for metallic IBL reflections
vec3 sampleStudioEnv(vec3 R, float roughness) {
    float up = R.y * 0.5 + 0.5;
    vec3 ground = vec3(0.08, 0.09, 0.12);
    vec3 horizon = vec3(0.24, 0.28, 0.36);
    vec3 sky = vec3(0.42, 0.52, 0.68);
    vec3 env = (up < 0.5) ? mix(ground, horizon, up * 2.0) : mix(horizon, sky, (up - 0.5) * 2.0);
    // Softbox studio overhead key panel reflection
    float softbox = smoothstep(0.68 - roughness * 0.35, 0.96, dot(R, normalize(vec3(0.45, 0.80, 0.40))));
    float rimbox  = smoothstep(0.72 - roughness * 0.35, 0.97, dot(R, normalize(vec3(-0.75, 0.35, -0.55))));
    env += vec3(1.15, 1.10, 1.02) * softbox * (1.0 - roughness * 0.72);
    env += vec3(0.55, 0.72, 0.95) * rimbox * (1.0 - roughness * 0.65);
    return env;
}

void main() {
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) {
        if (uShowBackfaces == 1) {
            fragColor = vec4(0.90, 0.28, 0.26, vColor.a);
            return;
        }
        N = -N;
    }

    vec3 V = normalize(uEyePos - vWorldPos);
    // Subtle screen-space curvature/cavity highlight for sculpting & hard-surface readability
    float curv = clamp((length(dFdx(N)) + length(dFdy(N))) * 0.65, 0.0, 0.25);

    // Mode 6: Normal Map Inspector
    if (uMode == 6) {
        vec3 nCol = N * 0.5 + 0.5;
        fragColor = vec4(mix(nCol, vColor.rgb, 0.15), 1.0);
        return;
    }

    // Modes 1 (Studio Clay), 4 (Sculpt Red Wax), 5 (Brushed Chrome)
    if (uMode == 1 || uMode == 4 || uMode == 5) {
        vec3 vn = normalize(mat3(uView) * N);
        float key  = pow(max(dot(vn, normalize(vec3(0.42, 0.65, 0.63))), 0.0), 1.35);
        float fill = max(dot(vn, normalize(vec3(-0.65, 0.20, 0.55))), 0.0);
        float rim  = pow(1.0 - max(vn.z, 0.0), 2.6);
        vec3 col;
        if (uMode == 1) {
            float spec = pow(max(dot(reflect(-normalize(vec3(0.42, 0.65, 0.63)), vn), vec3(0.0, 0.0, 1.0)), 0.0), 26.0);
            col = mix(vec3(0.30, 0.27, 0.25), vec3(0.86, 0.79, 0.74), key)
                + vec3(0.10, 0.13, 0.18) * fill
                + vec3(0.20, 0.25, 0.34) * rim
                + vec3(0.32) * spec;
        } else if (uMode == 4) {
            float spec = pow(max(dot(reflect(-normalize(vec3(0.42, 0.65, 0.63)), vn), vec3(0.0, 0.0, 1.0)), 0.0), 38.0);
            col = mix(vec3(0.24, 0.07, 0.06), vec3(0.76, 0.25, 0.20), key)
                + vec3(0.16, 0.06, 0.05) * fill
                + vec3(0.36, 0.14, 0.12) * rim
                + vec3(0.55, 0.42, 0.38) * spec;
        } else {
            vec3 R = reflect(-V, N);
            col = sampleStudioEnv(R, 0.12) * 1.15;
            col = acesToneMap(col);
        }
        col += vec3(curv * 0.18);
        // Preserve face selection cyan tint clearly in all MatCap modes!
        vec3 finalCol = mix(col, vColor.rgb, (vEmissive.b > 0.3) ? 0.55 : 0.14) + vEmissive * 0.35;
        fragColor = vec4(finalCol, vColor.a);
        return;
    }

    if (uMode == 2) {
        float diff = 0.35 + 0.65 * max(dot(N, normalize(vec3(0.5, 0.8, 0.6))), 0.0);
        fragColor = vec4(vec3(0.11, 0.14, 0.19) * diff + vEmissive * 0.4, 1.0);
        return;
    }

    if (uMode == 3) {
        float fres = pow(1.0 - max(dot(N, V), 0.0), 1.7);
        vec3 col = mix(vColor.rgb * 0.65, vec3(0.34, 0.84, 1.0), fres * 0.72) + vEmissive * 0.45;
        fragColor = vec4(col, 0.28 + fres * 0.30);
        return;
    }

    // Studio 3-point PBR metallic-roughness + Analytical IBL + ACES Filmic
    float metallic = clamp(vPBR.x, 0.0, 1.0);
    float roughness = clamp(vPBR.y, 0.04, 1.0);
    vec3 albedo = pow(max(vColor.rgb, vec3(0.001)), vec3(2.2)); // decode sRGB swatch to linear
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    vec3 lights[3] = vec3[3](
        normalize(vec3(0.52, 0.84, 0.60)),
        normalize(vec3(-0.72, 0.36, -0.48)),
        normalize(vec3(0.08, 0.32, -0.94))
    );
    vec3 cols[3] = vec3[3](
        vec3(2.25, 2.15, 2.02),
        vec3(0.65, 0.82, 1.12),
        vec3(0.62, 0.76, 0.98)
    );

    float ndv = max(dot(N, V), 0.001);
    vec3 Lo = vec3(0.0);
    for (int i = 0; i < 3; ++i) {
        vec3 L = lights[i];
        vec3 H = normalize(V + L);
        float ndl = max(dot(N, L), 0.0);
        float D = distGGX(N, H, roughness);
        vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
        float k = (roughness + 1.0);
        k = (k * k) / 8.0;
        float G = (ndv / (ndv * (1.0 - k) + k)) * (ndl / (ndl * (1.0 - k) + k + 0.0001));
        vec3 spec = (D * G * F) / max(4.0 * ndv * ndl, 0.001);
        vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
        Lo += (kD * albedo / 3.14159265 + spec) * cols[i] * ndl;
    }

    // Studio IBL diffuse + glossy specular reflection
    vec3 R = reflect(-V, N);
    vec3 F_env = fresnelSchlick(ndv, F0);
    vec3 kD_env = (vec3(1.0) - F_env) * (1.0 - metallic);
    vec3 hemi = mix(vec3(0.08, 0.09, 0.12), vec3(0.32, 0.38, 0.48), N.y * 0.5 + 0.5);
    vec3 envSpec = sampleStudioEnv(R, roughness) * F_env * (1.0 - roughness * 0.55);
    vec3 ambient = kD_env * hemi * albedo + envSpec;

    vec3 color = ambient + Lo + vEmissive;
    color *= (1.0 + curv * 0.25); // crisp edge relief
    color = acesToneMap(color);
    color = pow(color, vec3(1.0 / 2.2));
    fragColor = vec4(color, vColor.a);
}
)";

// Line vertex: pos(3), color(4) = 7 floats
const char* kLineVert = R"(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
uniform mat4 uVP;
out vec4 vColor;
void main() {
    vColor = aColor;
    gl_Position = uVP * vec4(aPos, 1.0);
}
)";

const char* kLineFrag = R"(#version 300 es
precision mediump float;
in vec4 vColor;
out vec4 fragColor;
void main() {
    fragColor = vColor;
}
)";

// Point vertex: pos(3), color(4), size(1) = 8 floats
const char* kPointVert = R"(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
layout(location = 2) in float aSize;
uniform mat4 uVP;
out vec4 vColor;
void main() {
    vColor = aColor;
    gl_Position = uVP * vec4(aPos, 1.0);
    gl_PointSize = aSize;
}
)";

const char* kPointFrag = R"(#version 300 es
precision mediump float;
in vec4 vColor;
out vec4 fragColor;
void main() {
    vec2 p = gl_PointCoord - vec2(0.5);
    float d = length(p);
    if (d > 0.5) discard;
    float edge = 1.0 - smoothstep(0.34, 0.5, d);
    // Crisp dark rim around vertex dot for high contrast over any material
    float rim = smoothstep(0.32, 0.44, d);
    vec3 col = mix(vColor.rgb, vec3(0.05, 0.08, 0.12), rim * 0.65);
    fragColor = vec4(col, vColor.a * edge);
}
)";

GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512]{};
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        LOGE("Shader compile error: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint linkProgram(const char* vs, const char* fs) {
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512]{};
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        LOGE("Program link error: %s", log);
        glDeleteProgram(p);
        p = 0;
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

void pushSurfVert(std::vector<float>& dst, const Vec3& p, const Vec3& n, const Vec4& col, float met, float rough, const Vec3& em) {
    dst.push_back(p.x); dst.push_back(p.y); dst.push_back(p.z);
    dst.push_back(n.x); dst.push_back(n.y); dst.push_back(n.z);
    dst.push_back(col.x); dst.push_back(col.y); dst.push_back(col.z); dst.push_back(col.w);
    dst.push_back(met); dst.push_back(rough);
    dst.push_back(em.x); dst.push_back(em.y); dst.push_back(em.z);
}

void pushLine(std::vector<float>& dst, const Vec3& a, const Vec3& b, const Vec4& col) {
    dst.push_back(a.x); dst.push_back(a.y); dst.push_back(a.z);
    dst.push_back(col.x); dst.push_back(col.y); dst.push_back(col.z); dst.push_back(col.w);
    dst.push_back(b.x); dst.push_back(b.y); dst.push_back(b.z);
    dst.push_back(col.x); dst.push_back(col.y); dst.push_back(col.z); dst.push_back(col.w);
}

void pushPoint(std::vector<float>& dst, const Vec3& p, const Vec4& col, float sizePx) {
    dst.push_back(p.x); dst.push_back(p.y); dst.push_back(p.z);
    dst.push_back(col.x); dst.push_back(col.y); dst.push_back(col.z); dst.push_back(col.w);
    dst.push_back(sizePx);
}

uint64_t hashMix(uint64_t h, uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2);
    return h;
}

uint64_t computeMaterialsHash(const tmesh::Scene& scene, const std::vector<uint32_t>& indices) {
    uint64_t h = 0;
    for (uint32_t i : indices) {
        if (i>=scene.materials.size()) continue;
        const auto& m = scene.materials[i];
        auto fBits = [](float f) -> uint64_t { uint32_t u = 0; std::memcpy(&u, &f, 4); return u; };
        h = hashMix(h, fBits(m.baseColor.x));
        h = hashMix(h, fBits(m.baseColor.y));
        h = hashMix(h, fBits(m.baseColor.z));
        h = hashMix(h, fBits(m.metallic));
        h = hashMix(h, fBits(m.roughness));
        h = hashMix(h, fBits(m.emissive.x));
        h = hashMix(h, fBits(m.emissive.y));
        h = hashMix(h, fBits(m.emissive.z));
    }
    return h;
}

void extractNormalMat3(const Mat4& world, float out3x3[9]) {
    Mat4 invT = world.inverse().transpose();
    out3x3[0] = invT(0, 0); out3x3[1] = invT(1, 0); out3x3[2] = invT(2, 0);
    out3x3[3] = invT(0, 1); out3x3[4] = invT(1, 1); out3x3[5] = invT(2, 1);
    out3x3[6] = invT(0, 2); out3x3[7] = invT(1, 2); out3x3[8] = invT(2, 2);
}

} // namespace

Renderer::~Renderer() {
    release();
}

void Renderer::destroyCachedObject(CachedObjectGL& c) {
    if (c.surfVao) { glDeleteVertexArrays(1, &c.surfVao); c.surfVao = 0; }
    if (c.surfVbo) { glDeleteBuffers(1, &c.surfVbo); c.surfVbo = 0; }
    if (c.wireVao) { glDeleteVertexArrays(1, &c.wireVao); c.wireVao = 0; }
    if (c.wireVbo) { glDeleteBuffers(1, &c.wireVbo); c.wireVbo = 0; }
    c.surfVertCount = 0;
    c.wireVertCount = 0;
    c.versionHash = 0;
}

bool Renderer::init() {
    initialized_ = false;
    // On EGL context recreation (Android resume), old GL names belong to destroyed context -> reset cleanly
    bgProgram_ = gridProgram_ = surfaceProgram_ = lineProgram_ = pointProgram_ = 0;
    quadVao_ = quadVbo_ = lineVao_ = lineVbo_ = ptVao_ = ptVbo_ = 0;
    objectCache_.clear();

    if (!compilePrograms()) return false;
    buildFullscreenQuad();

    glGenVertexArrays(1, &lineVao_);
    glGenBuffers(1, &lineVbo_);
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    constexpr GLsizei lineStride = 7 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, lineStride, reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, lineStride, reinterpret_cast<void*>(3 * sizeof(float)));

    glGenVertexArrays(1, &ptVao_);
    glGenBuffers(1, &ptVbo_);
    glBindVertexArray(ptVao_);
    glBindBuffer(GL_ARRAY_BUFFER, ptVbo_);
    constexpr GLsizei ptStride = 8 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, ptStride, reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, ptStride, reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, ptStride, reinterpret_cast<void*>(7 * sizeof(float)));

    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    initialized_ = true;
    return true;
}

void Renderer::release() {
    if (!initialized_) {
        objectCache_.clear();
        return;
    }
    for (auto& [id, c] : objectCache_) destroyCachedObject(c);
    objectCache_.clear();

    if (bgProgram_) { glDeleteProgram(bgProgram_); bgProgram_ = 0; }
    if (gridProgram_) { glDeleteProgram(gridProgram_); gridProgram_ = 0; }
    if (surfaceProgram_) { glDeleteProgram(surfaceProgram_); surfaceProgram_ = 0; }
    if (lineProgram_) { glDeleteProgram(lineProgram_); lineProgram_ = 0; }
    if (pointProgram_) { glDeleteProgram(pointProgram_); pointProgram_ = 0; }
    if (quadVao_) { glDeleteVertexArrays(1, &quadVao_); quadVao_ = 0; }
    if (quadVbo_) { glDeleteBuffers(1, &quadVbo_); quadVbo_ = 0; }
    if (lineVao_) { glDeleteVertexArrays(1, &lineVao_); lineVao_ = 0; }
    if (lineVbo_) { glDeleteBuffers(1, &lineVbo_); lineVbo_ = 0; }
    if (ptVao_) { glDeleteVertexArrays(1, &ptVao_); ptVao_ = 0; }
    if (ptVbo_) { glDeleteBuffers(1, &ptVbo_); ptVbo_ = 0; }
    initialized_ = false;
}

void Renderer::invalidateCache() {
    for (auto& [id, c] : objectCache_) c.versionHash = 0;
}

void Renderer::resize(int width, int height) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    camera.aspect = float(width_)/height_;
    glViewport(0, 0, width_, height_);
}

float Renderer::gizmoWorldScale(const tmesh::Vec3& pivotWorld) const {
    float d = camera.orthographic ? camera.distance : (pivotWorld - camera.eye()).length();
    return std::clamp(d * 0.17f, 0.18f, 12.0f);
}

bool Renderer::compilePrograms() {
    bgProgram_ = linkProgram(kBgVert, kBgFrag);
    gridProgram_ = linkProgram(kGridVert, kGridFrag);
    surfaceProgram_ = linkProgram(kSurfVert, kSurfFrag);
    lineProgram_ = linkProgram(kLineVert, kLineFrag);
    pointProgram_ = linkProgram(kPointVert, kPointFrag);
    if (!bgProgram_ || !gridProgram_ || !surfaceProgram_ || !lineProgram_ || !pointProgram_) {
        // Retry can happen on the same EGL context. Release successful siblings
        // now because the renderer has not yet reached initialized_.
        for (GLuint* program : {&bgProgram_, &gridProgram_, &surfaceProgram_, &lineProgram_, &pointProgram_}) {
            if (*program) glDeleteProgram(*program);
            *program = 0;
        }
        return false;
    }

    uGridVP_ = glGetUniformLocation(gridProgram_, "uVP");
    uGridVPInv_ = glGetUniformLocation(gridProgram_, "uVPInv");
    uGridEyePos_ = glGetUniformLocation(gridProgram_, "uEyePos");
    uGridStep_ = glGetUniformLocation(gridProgram_, "uGridStep");
    uGridOrtho_ = glGetUniformLocation(gridProgram_, "uOrtho");

    uSurfVP_ = glGetUniformLocation(surfaceProgram_, "uVP");
    uSurfModel_ = glGetUniformLocation(surfaceProgram_, "uModel");
    uSurfNormalMat_ = glGetUniformLocation(surfaceProgram_, "uNormalMat");
    uSurfView_ = glGetUniformLocation(surfaceProgram_, "uView");
    uSurfEyePos_ = glGetUniformLocation(surfaceProgram_, "uEyePos");
    uSurfMode_ = glGetUniformLocation(surfaceProgram_, "uMode");
    uSurfShowBackfaces_ = glGetUniformLocation(surfaceProgram_, "uShowBackfaces");

    uLineVP_ = glGetUniformLocation(lineProgram_, "uVP");
    uPointVP_ = glGetUniformLocation(pointProgram_, "uVP");
    return true;
}

void Renderer::buildFullscreenQuad() {
    const float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenVertexArrays(1, &quadVao_);
    glGenBuffers(1, &quadVbo_);
    glBindVertexArray(quadVao_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glBindVertexArray(0);
}

void Renderer::pruneObjectCache(const tmesh::Scene& scene) {
    std::unordered_set<uint32_t> alive;
    alive.reserve(scene.objects.size());
    for (const auto& o : scene.objects) alive.insert(o.id);

    for (auto it = objectCache_.begin(); it != objectCache_.end(); ) {
        if (!alive.count(it->first)) {
            destroyCachedObject(it->second);
            it = objectCache_.erase(it);
        } else {
            ++it;
        }
    }
}

void Renderer::syncObjectCache(const tmesh::Scene& scene) {
    pruneObjectCache(scene);


    for (const auto& obj : scene.objects) {
        if (!obj.visible) continue;
        const Mesh& evalMesh = scene.ensureEvaluated(obj.id);
        bool isActive = (obj.id == scene.activeObjectId);

        uint64_t vHash = hashMix(obj.evalVersion, obj.baseMesh.geometryVersion());
        vHash = hashMix(vHash, evalMesh.geometryVersion());
        if (isActive) vHash = hashMix(vHash, static_cast<uint64_t>(scene.selectMode)+1);
        auto& cache = objectCache_[obj.id];
        cache.worldMatrix = scene.worldMatrix(obj.id);
        auto version = [&] { return hashMix(vHash, computeMaterialsHash(scene,cache.materials)); };
        if (cache.versionHash == version() && cache.surfVao != 0) continue;

        // Rebuild surface VBO (in object local space -> zero rebuild when transforming object!)
        SplitRenderMesh split = evalMesh.buildSplitRenderMesh();
        triVerts_.clear();
        triVerts_.reserve(split.indices.size() * 15);

        for (size_t ti = 0; ti < split.triFaceIndex.size(); ++ti) {
            uint32_t fi = split.triFaceIndex[ti];
            uint32_t mIdx = std::min<uint32_t>(split.triMaterialIndex[ti], static_cast<uint32_t>(std::max<size_t>(1, scene.materials.size()) - 1));
            Material mat = scene.materials.empty() ? Material{} : scene.materials[mIdx];
            Vec4 col = mat.baseColor;
            Vec3 em = mat.emissive;

            // Modifier-aware face selection highlight via sourceFaceId provenance!
            bool faceSelected = false;
            if (isActive && scene.selectMode == SelectMode::Face && fi < evalMesh.faces.size()) {
                uint32_t srcFi = evalMesh.faces[fi].sourceFaceId;
                if (srcFi < obj.baseMesh.faces.size()) {
                    faceSelected = obj.baseMesh.faces[srcFi].selected;
                } else if (fi < obj.baseMesh.faces.size()) {
                    faceSelected = obj.baseMesh.faces[fi].selected;
                }
            }
            if (faceSelected) {
                col = {0.22f, 0.80f, 1.0f, 1.0f};
                em = {0.06f, 0.24f, 0.38f};
            } else if (isActive && scene.selectMode == SelectMode::Object) {
                em += Vec3{0.03f, 0.06f, 0.09f};
            }

            for (int k = 0; k < 3; ++k) {
                const auto& sv = split.vertices[split.indices[ti * 3 + static_cast<size_t>(k)]];
                pushSurfVert(triVerts_, sv.pos, sv.normal, col, mat.metallic, mat.roughness, em);
            }
        }

        if (!cache.surfVao) {
            glGenVertexArrays(1, &cache.surfVao);
            glGenBuffers(1, &cache.surfVbo);
            glBindVertexArray(cache.surfVao);
            glBindBuffer(GL_ARRAY_BUFFER, cache.surfVbo);
            constexpr GLsizei stride = 15 * sizeof(float);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(0));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(3 * sizeof(float)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(6 * sizeof(float)));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(10 * sizeof(float)));
            glEnableVertexAttribArray(4);
            glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(12 * sizeof(float)));
        } else {
            glBindVertexArray(cache.surfVao);
            glBindBuffer(GL_ARRAY_BUFFER, cache.surfVbo);
        }
        cache.surfVertCount = static_cast<GLsizei>(triVerts_.size() / 15);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(triVerts_.size() * sizeof(float)), triVerts_.data(), GL_STATIC_DRAW);

        // Rebuild local-space wireframe VBO (preserving sharp/crease edge accents!)
        lineVerts_.clear();
        const auto& edges = evalMesh.edges();
        lineVerts_.reserve(edges.size() * 14);
        Vec4 wireCol = isActive ? Vec4{0.28f,0.68f,0.86f,0.80f} : Vec4{0.42f,0.53f,0.64f,0.50f};
        for (const auto& e : edges) {
            Vec4 col = wireCol;
            if (isActive && e.crease > 0.01f) {
                col = {0.95f, 0.28f, 0.92f, 0.95f}; // Magenta crease edges (Blender convention)
            } else if (isActive && e.sharp) {
                col = {0.18f, 0.82f, 1.0f, 0.92f};  // Cyan sharp shading-break edges
            }
            pushLine(lineVerts_, evalMesh.vertices[e.v0].pos, evalMesh.vertices[e.v1].pos, col);
        }

        if (!cache.wireVao) {
            glGenVertexArrays(1, &cache.wireVao);
            glGenBuffers(1, &cache.wireVbo);
            glBindVertexArray(cache.wireVao);
            glBindBuffer(GL_ARRAY_BUFFER, cache.wireVbo);
            constexpr GLsizei lStride = 7 * sizeof(float);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, lStride, reinterpret_cast<void*>(0));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, lStride, reinterpret_cast<void*>(3 * sizeof(float)));
        } else {
            glBindVertexArray(cache.wireVao);
            glBindBuffer(GL_ARRAY_BUFFER, cache.wireVbo);
        }
        cache.wireVertCount = static_cast<GLsizei>(lineVerts_.size() / 7);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lineVerts_.size() * sizeof(float)), lineVerts_.data(), GL_STATIC_DRAW);
        glBindVertexArray(0);

        cache.materials = std::move(split.triMaterialIndex);
        std::sort(cache.materials.begin(), cache.materials.end());
        cache.materials.erase(std::unique(cache.materials.begin(),cache.materials.end()),cache.materials.end());
        cache.versionHash = version();
    }
}

void Renderer::render(const tmesh::Scene& scene) {
    if (!initialized_) return;
    syncObjectCache(scene);

    glViewport(0, 0, width_, height_);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.07f, 0.09f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Mat4 vp = viewProj();
    Mat4 vpInv = vp.inverse();
    renderPass(scene, vp, vpInv, false);

    if (loupeActive) {
        renderLoupePass(scene);
    }
}

void Renderer::renderPass(const tmesh::Scene& scene, const tmesh::Mat4& vp, const tmesh::Mat4& vpInv, bool isLoupe) {
    renderBackground();
    renderSceneObjects(scene, vp);
    if (showGrid) renderInfiniteGrid(vp, vpInv);
    renderSymmetryPlanes(scene, vp);
    renderEditOverlays(scene, vp);
    if (!isLoupe) {
        renderAxisGuide(scene, vp);
        renderTransformGizmo(scene, vp);
    }
}

void Renderer::renderBackground() {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glUseProgram(bgProgram_);
    glBindVertexArray(quadVao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void Renderer::renderInfiniteGrid(const tmesh::Mat4& vp, const tmesh::Mat4& vpInv) {
    glUseProgram(gridProgram_);
    glUniformMatrix4fv(uGridVP_, 1, GL_FALSE, vp.m.data());
    glUniformMatrix4fv(uGridVPInv_, 1, GL_FALSE, vpInv.m.data());
    Vec3 eyePos = camera.eye();
    glUniform3f(uGridEyePos_, eyePos.x, eyePos.y, eyePos.z);
    glUniform1f(uGridStep_, gridStep);
    glUniform1i(uGridOrtho_, camera.orthographic ? 1 : 0);

    glDepthMask(GL_FALSE);
    glBindVertexArray(quadVao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDepthMask(GL_TRUE);
}

void Renderer::renderSceneObjects(const tmesh::Scene& scene, const tmesh::Mat4& vp) {
    bool isXRay = (shadingMode == ShadingMode::XRay);

    glUseProgram(surfaceProgram_);
    glUniformMatrix4fv(uSurfVP_, 1, GL_FALSE, vp.m.data());
    Mat4 view = camera.viewMatrix();
    glUniformMatrix4fv(uSurfView_, 1, GL_FALSE, view.m.data());
    Vec3 eyePos = camera.eye();
    glUniform3f(uSurfEyePos_, eyePos.x, eyePos.y, eyePos.z);
    glUniform1i(uSurfMode_, static_cast<int>(shadingMode));
    glUniform1i(uSurfShowBackfaces_, showBackfaces ? 1 : 0);

    if (isXRay) glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0f, 1.0f);

    for (const auto& obj : scene.objects) {
        if (!obj.visible) continue;
        auto it = objectCache_.find(obj.id);
        if (it == objectCache_.end() || it->second.surfVertCount == 0) continue;
        const auto& c = it->second;

        float nMat3[9];
        extractNormalMat3(c.worldMatrix, nMat3);
        glUniformMatrix4fv(uSurfModel_, 1, GL_FALSE, c.worldMatrix.m.data());
        glUniformMatrix3fv(uSurfNormalMat_, 1, GL_FALSE, nMat3);

        glBindVertexArray(c.surfVao);
        glDrawArrays(GL_TRIANGLES, 0, c.surfVertCount);
    }

    glBindVertexArray(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    if (isXRay) glDepthMask(GL_TRUE);
}

void Renderer::renderSymmetryPlanes(const tmesh::Scene& scene, const tmesh::Mat4& vp) {
    const SceneObject* active = scene.activeObject();
    if (!active) return;

    lineVerts_.clear();
    for (const auto& mod : active->modifiers) {
        if (!mod.enabled || mod.type != ModifierType::Mirror) continue;
        Mat4 w = scene.worldMatrix(active->id);
        float s = 1.6f;
        if (mod.mirrorX) {
            Vec4 c{0.96f, 0.34f, 0.34f, 0.60f};
            pushLine(lineVerts_, w.transformPoint({0, -s, -s}), w.transformPoint({0, s, -s}), c);
            pushLine(lineVerts_, w.transformPoint({0, s, -s}), w.transformPoint({0, s, s}), c);
            pushLine(lineVerts_, w.transformPoint({0, s, s}), w.transformPoint({0, -s, s}), c);
            pushLine(lineVerts_, w.transformPoint({0, -s, s}), w.transformPoint({0, -s, -s}), c);
        }
        if (mod.mirrorY) {
            Vec4 c{0.30f, 0.90f, 0.44f, 0.60f};
            pushLine(lineVerts_, w.transformPoint({-s, 0, -s}), w.transformPoint({s, 0, -s}), c);
            pushLine(lineVerts_, w.transformPoint({s, 0, -s}), w.transformPoint({s, 0, s}), c);
            pushLine(lineVerts_, w.transformPoint({s, 0, s}), w.transformPoint({-s, 0, s}), c);
            pushLine(lineVerts_, w.transformPoint({-s, 0, s}), w.transformPoint({-s, 0, -s}), c);
        }
        if (mod.mirrorZ) {
            Vec4 c{0.32f, 0.58f, 0.98f, 0.60f};
            pushLine(lineVerts_, w.transformPoint({-s, -s, 0}), w.transformPoint({s, -s, 0}), c);
            pushLine(lineVerts_, w.transformPoint({s, -s, 0}), w.transformPoint({s, s, 0}), c);
            pushLine(lineVerts_, w.transformPoint({s, s, 0}), w.transformPoint({-s, s, 0}), c);
            pushLine(lineVerts_, w.transformPoint({-s, s, 0}), w.transformPoint({-s, -s, 0}), c);
        }
    }
    if (lineVerts_.empty()) return;

    glUseProgram(lineProgram_);
    glUniformMatrix4fv(uLineVP_, 1, GL_FALSE, vp.m.data());
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lineVerts_.size() * sizeof(float)), lineVerts_.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVerts_.size() / 7));
}

void Renderer::renderEditOverlays(const tmesh::Scene& scene, const tmesh::Mat4& vp) {
    // 1. Draw cached local-space topology wireframes via uVP = vp * worldMatrix (ZERO per-frame upload!)
    glUseProgram(lineProgram_);
    glLineWidth(1.0f);
    for (const auto& obj : scene.objects) {
        if (!obj.visible) continue;
        if (!(showWireOverlay || shadingMode == ShadingMode::Wireframe || shadingMode == ShadingMode::XRay)) {
            continue;
        }
        auto it = objectCache_.find(obj.id);
        if (it == objectCache_.end() || it->second.wireVertCount == 0) continue;
        Mat4 mvp = vp * it->second.worldMatrix;
        glUniformMatrix4fv(uLineVP_, 1, GL_FALSE, mvp.m.data());
        glBindVertexArray(it->second.wireVao);
        glDrawArrays(GL_LINES, 0, it->second.wireVertCount);
    }

    // 2. Dynamic active-object selection highlights (base-mesh cage stays crisp even under modifiers)
    lineVerts_.clear();
    pointVerts_.clear();

    if (const SceneObject* active = scene.activeObject(); active && active->visible) {
        Mat4 world = scene.worldMatrix(active->id);
        const Mesh& base = active->baseMesh;

        if (scene.selectMode == SelectMode::Face) {
            for (const auto& f : base.faces) {
                if (!f.selected) continue;
                for (size_t i = 0; i < f.verts.size(); ++i) {
                    Vec3 a = world.transformPoint(base.vertices[f.verts[i]].pos);
                    Vec3 b = world.transformPoint(base.vertices[f.verts[(i + 1) % f.verts.size()]].pos);
                    pushLine(lineVerts_, a, b, {0.26f, 0.90f, 1.0f, 1.0f});
                }
            }
        } else if (scene.selectMode == SelectMode::Edge) {
            for (const auto& ek : base.selectedEdges) {
                if (ek.a >= base.vertices.size() || ek.b >= base.vertices.size()) continue;
                pushLine(lineVerts_, world.transformPoint(base.vertices[ek.a].pos),
                         world.transformPoint(base.vertices[ek.b].pos), {1.0f, 0.74f, 0.18f, 1.0f});
            }
        } else if (scene.selectMode == SelectMode::Vertex) {
            for (const auto& v : base.vertices) {
                Vec3 wp = world.transformPoint(v.pos);
                if (v.selected) pushPoint(pointVerts_, wp, {1.0f, 0.76f, 0.16f, 1.0f}, 22.0f);
                else pushPoint(pointVerts_, wp, {0.84f, 0.90f, 0.98f, 0.88f}, 11.0f);
            }
        }
    }

    // 3D Cursor marker when in Cursor3D pivot mode
    if (scene.pivotMode == PivotMode::Cursor3D) {
        float cs = 0.18f;
        Vec3 c = scene.cursor3D;
        pushLine(lineVerts_, c - Vec3{cs, 0, 0}, c + Vec3{cs, 0, 0}, {1.0f, 0.45f, 0.45f, 0.95f});
        pushLine(lineVerts_, c - Vec3{0, cs, 0}, c + Vec3{0, cs, 0}, {0.45f, 1.0f, 0.55f, 0.95f});
        pushLine(lineVerts_, c - Vec3{0, 0, cs}, c + Vec3{0, 0, cs}, {0.45f, 0.70f, 1.0f, 0.95f});
    }

    if (!lineVerts_.empty()) {
        glUseProgram(lineProgram_);
        glUniformMatrix4fv(uLineVP_, 1, GL_FALSE, vp.m.data());
        glLineWidth(2.5f);
        glBindVertexArray(lineVao_);
        glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lineVerts_.size() * sizeof(float)), lineVerts_.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVerts_.size() / 7));
        glLineWidth(1.0f);
    }

    if (!pointVerts_.empty()) {
        if (shadingMode == ShadingMode::XRay || shadingMode == ShadingMode::Wireframe) {
            glDisable(GL_DEPTH_TEST);
        }
        glUseProgram(pointProgram_);
        glUniformMatrix4fv(uPointVP_, 1, GL_FALSE, vp.m.data());
        glBindVertexArray(ptVao_);
        glBindBuffer(GL_ARRAY_BUFFER, ptVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(pointVerts_.size() * sizeof(float)), pointVerts_.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(pointVerts_.size() / 8));
        glEnable(GL_DEPTH_TEST);
    }
}

void Renderer::renderTransformGizmo(const tmesh::Scene& scene, const tmesh::Mat4& vp) {
    if (activeToolMode < 1 || activeToolMode > 3) return;
    const SceneObject* active = scene.activeObject();
    if (!active || !active->visible) return;

    Vec3 pivot = scene.computeActivePivotWorld();
    float s = gizmoWorldScale(pivot);

    Vec3 bx{1, 0, 0}, by{0, 1, 0}, bz{0, 0, 1};
    if (scene.transformOrientation == TransformOrientation::Local) {
        Mat4 w = scene.worldMatrix(active->id);
        bx = w.transformVector({1, 0, 0}).normalized({1, 0, 0});
        by = w.transformVector({0, 1, 0}).normalized({0, 1, 0});
        bz = w.transformVector({0, 0, 1}).normalized({0, 0, 1});
    }

    auto axisCol = [&](AxisLock lockMatch, GizmoHandle handleMatch, Vec4 baseCol) -> Vec4 {
        bool hot = (hoveredGizmoHandle == handleMatch) || (activeAxisGuide == lockMatch);
        return hot ? Vec4{1.0f, 0.90f, 0.25f, 1.0f} : baseCol;
    };

    Vec4 colX = axisCol(AxisLock::X, GizmoHandle::AxisX, {0.96f, 0.28f, 0.28f, 1.0f});
    Vec4 colY = axisCol(AxisLock::Y, GizmoHandle::AxisY, {0.22f, 0.88f, 0.42f, 1.0f});
    Vec4 colZ = axisCol(AxisLock::Z, GizmoHandle::AxisZ, {0.26f, 0.56f, 1.0f, 1.0f});

    lineVerts_.clear();
    pointVerts_.clear();

    if (activeToolMode == 2) {
        // Rotate Gizmo: 3 crisp 3D axis rings
        const int segs = 36;
        auto pushRing = [&](const Vec3& u, const Vec3& v, const Vec4& c, float r) {
            for (int i = 0; i < segs; ++i) {
                float a0 = kTwoPi * static_cast<float>(i) / segs;
                float a1 = kTwoPi * static_cast<float>(i + 1) / segs;
                Vec3 p0 = pivot + (u * std::cos(a0) + v * std::sin(a0)) * r;
                Vec3 p1 = pivot + (u * std::cos(a1) + v * std::sin(a1)) * r;
                pushLine(lineVerts_, p0, p1, c);
            }
        };
        pushRing(by, bz, colX, s);
        pushRing(bx, bz, colY, s);
        pushRing(bx, by, colZ, s);
        // Outer camera-facing trackball ring
        pushRing(camera.right(), camera.up(), {0.85f, 0.90f, 0.96f, 0.45f}, s * 1.15f);
    } else {
        // Move or Scale Gizmo: 3 stems + arrowheads/cubes + planar squares
        Vec3 ex = pivot + bx * s;
        Vec3 ey = pivot + by * s;
        Vec3 ez = pivot + bz * s;
        pushLine(lineVerts_, pivot, ex, colX);
        pushLine(lineVerts_, pivot, ey, colY);
        pushLine(lineVerts_, pivot, ez, colZ);

        auto pushTip = [&](const Vec3& endPt, const Vec3& dir, const Vec3& side1, const Vec3& side2, const Vec4& col) {
            float tip = s * 0.14f;
            if (activeToolMode == 1) {
                // Arrowhead chevron
                Vec3 base = endPt - dir * tip * 1.3f;
                pushLine(lineVerts_, endPt, base + side1 * tip * 0.55f, col);
                pushLine(lineVerts_, endPt, base - side1 * tip * 0.55f, col);
                pushLine(lineVerts_, endPt, base + side2 * tip * 0.55f, col);
                pushLine(lineVerts_, endPt, base - side2 * tip * 0.55f, col);
            } else {
                // Scale cube handle via point sprite + tick bar
                pushPoint(pointVerts_, endPt, col, 18.0f);
            }
        };
        pushTip(ex, bx, by, bz, colX);
        pushTip(ey, by, bx, bz, colY);
        pushTip(ez, bz, bx, by, colZ);

        if (activeToolMode == 1) {
            // Planar drag handle squares (XY, XZ, YZ)
            float p0 = s * 0.24f, p1 = s * 0.42f;
            auto pushPlaneSquare = [&](const Vec3& u, const Vec3& v, const Vec4& c) {
                Vec3 a = pivot + u * p0 + v * p0;
                Vec3 b = pivot + u * p1 + v * p0;
                Vec3 d = pivot + u * p1 + v * p1;
                Vec3 e = pivot + u * p0 + v * p1;
                pushLine(lineVerts_, a, b, c);
                pushLine(lineVerts_, b, d, c);
                pushLine(lineVerts_, d, e, c);
                pushLine(lineVerts_, e, a, c);
            };
            pushPlaneSquare(bx, by, axisCol(AxisLock::XY, GizmoHandle::PlaneXY, {0.35f, 0.65f, 1.0f, 0.85f}));
            pushPlaneSquare(bx, bz, axisCol(AxisLock::XZ, GizmoHandle::PlaneXZ, {0.30f, 0.90f, 0.48f, 0.85f}));
            pushPlaneSquare(by, bz, axisCol(AxisLock::YZ, GizmoHandle::PlaneYZ, {0.96f, 0.36f, 0.36f, 0.85f}));
        }
        pushPoint(pointVerts_, pivot, {0.96f, 0.98f, 1.0f, 0.95f}, 14.0f);
    }

    glDisable(GL_DEPTH_TEST);
    if (!lineVerts_.empty()) {
        glUseProgram(lineProgram_);
        glUniformMatrix4fv(uLineVP_, 1, GL_FALSE, vp.m.data());
        glLineWidth(3.0f);
        glBindVertexArray(lineVao_);
        glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lineVerts_.size() * sizeof(float)), lineVerts_.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVerts_.size() / 7));
        glLineWidth(1.0f);
    }
    if (!pointVerts_.empty()) {
        glUseProgram(pointProgram_);
        glUniformMatrix4fv(uPointVP_, 1, GL_FALSE, vp.m.data());
        glBindVertexArray(ptVao_);
        glBindBuffer(GL_ARRAY_BUFFER, ptVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(pointVerts_.size() * sizeof(float)), pointVerts_.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(pointVerts_.size() / 8));
    }
    glEnable(GL_DEPTH_TEST);
}

void Renderer::renderAxisGuide(const tmesh::Scene& scene, const tmesh::Mat4& vp) {
    if (activeAxisGuide == AxisLock::Free) return;
    const SceneObject* active = scene.activeObject();
    if (!active) return;

    Vec3 center = scene.computeActivePivotWorld();
    lineVerts_.clear();
    const float len = 14.0f;
    if (activeAxisGuide == AxisLock::X || activeAxisGuide == AxisLock::XY || activeAxisGuide == AxisLock::XZ) {
        pushLine(lineVerts_, center - Vec3{len, 0, 0}, center + Vec3{len, 0, 0}, {1.0f, 0.30f, 0.30f, 0.78f});
    }
    if (activeAxisGuide == AxisLock::Y || activeAxisGuide == AxisLock::XY || activeAxisGuide == AxisLock::YZ) {
        pushLine(lineVerts_, center - Vec3{0, len, 0}, center + Vec3{0, len, 0}, {0.32f, 0.94f, 0.44f, 0.78f});
    }
    if (activeAxisGuide == AxisLock::Z || activeAxisGuide == AxisLock::XZ || activeAxisGuide == AxisLock::YZ) {
        pushLine(lineVerts_, center - Vec3{0, 0, len}, center + Vec3{0, 0, len}, {0.30f, 0.62f, 1.0f, 0.78f});
    }
    if (lineVerts_.empty()) return;

    glUseProgram(lineProgram_);
    glUniformMatrix4fv(uLineVP_, 1, GL_FALSE, vp.m.data());
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lineVerts_.size() * sizeof(float)), lineVerts_.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVerts_.size() / 7));
}

void Renderer::renderLoupePass(const tmesh::Scene& scene) {
    // Render real 2.6x zoomed OpenGL ES sub-frustum at the floating loupe position above the user's thumb!
    int sz = std::min(std::max(64, int(loupeSizePx)), std::max(1, std::min(width_, height_)/2));
    int vx = std::clamp(static_cast<int>(loupeCenterX - sz * 0.5f), 0, std::max(0, width_ - sz));
    // Android screen Y is top-down; GL viewport Y is bottom-up
    int glCenterY = height_ - static_cast<int>(loupeCenterY);
    int vy = std::clamp(glCenterY - sz / 2, 0, std::max(0, height_ - sz));

    // NDC of the touch point we want magnified at the center of the loupe
    float ndcX = (2.0f * loupeTouchX) / std::max(static_cast<float>(width_), 1.0f) - 1.0f;
    float ndcY = 1.0f - (2.0f * loupeTouchY) / std::max(static_cast<float>(height_), 1.0f);

    float zoom = 2.6f;
    Mat4 subZoom = Mat4::scale({zoom*width_/sz, zoom*height_/sz, 1.0f}) *
                   Mat4::translate({-ndcX,-ndcY,0.0f});
    Mat4 vpLoupe = subZoom * viewProj();
    Mat4 vpLoupeInv = vpLoupe.inverse();

    glEnable(GL_SCISSOR_TEST);
    glScissor(vx, vy, sz, sz);
    glViewport(vx, vy, sz, sz);
    glClear(GL_DEPTH_BUFFER_BIT);

    renderPass(scene, vpLoupe, vpLoupeInv, true);

    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, width_, height_);
}

} // namespace tmesh::gl
