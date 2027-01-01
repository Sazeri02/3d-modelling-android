#include "renderer.hpp"

#include <android/log.h>
#include <algorithm>
#include <cmath>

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

tmesh::Mat4 CameraState::viewMatrix() const {
    return tmesh::Mat4::lookAt(eye(), target, {0.0f, 1.0f, 0.0f});
}

tmesh::Mat4 CameraState::projMatrix(float width, float height) const {
    float aspect = width / std::max(height, 1.0f);
    return tmesh::Mat4::perspective(fovDeg * tmesh::kDegToRad, aspect, 0.05f, 180.0f);
}

tmesh::Mat4 CameraState::viewProjMatrix(float width, float height) const {
    return projMatrix(width, height) * viewMatrix();
}

void CameraState::orbit(float dYaw, float dPitch) {
    yawRad -= dYaw;
    pitchRad = std::clamp(pitchRad + dPitch, -1.50f, 1.50f);
}

void CameraState::pan(float dxPx, float dyPx, float viewportHeight) {
    float worldPerPx = (2.0f * distance * std::tan(fovDeg * 0.5f * tmesh::kDegToRad)) / std::max(viewportHeight, 1.0f);
    tmesh::Vec3 forward = (target - eye()).normalized();
    tmesh::Vec3 right = forward.cross({0.0f, 1.0f, 0.0f}).normalized({1.0f, 0.0f, 0.0f});
    tmesh::Vec3 up = right.cross(forward).normalized({0.0f, 1.0f, 0.0f});
    target += right * (-dxPx * worldPerPx) + up * (dyPx * worldPerPx);
}

void CameraState::zoom(float scale) {
    if (scale <= 1e-4f) return;
    distance = std::clamp(distance / scale, 0.45f, 60.0f);
}

void CameraState::frameBounds(const tmesh::AABB& box) {
    if (!box.valid()) return;
    target = box.center();
    float radius = std::max(0.5f, box.size().length() * 0.5f);
    distance = std::clamp(radius * 2.8f, 1.2f, 40.0f);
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
    vec2 c = vUv - vec2(0.5, 0.52);
    float r = clamp(length(c * vec2(1.0, 1.15)) * 1.45, 0.0, 1.0);
    vec3 centerCol = vec3(0.145, 0.175, 0.225);
    vec3 edgeCol = vec3(0.068, 0.082, 0.112);
    fragColor = vec4(mix(centerCol, edgeCol, r * r), 1.0);
}
)";

// Interleaved: pos(3), normal(3), color(4), metallic(1), roughness(1) = 12 floats
const char* kSurfVert = R"(#version 300 es
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aPBR; // x=metallic, y=roughness

uniform mat4 uVP;

out vec3 vWorldPos;
out vec3 vNormal;
out vec4 vColor;
out vec2 vPBR;

void main() {
    vWorldPos = aPos;
    vNormal = aNormal;
    vColor = aColor;
    vPBR = aPBR;
    gl_Position = uVP * vec4(aPos, 1.0);
}
)";

const char* kSurfFrag = R"(#version 300 es
precision highp float;

in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vColor;
in vec2 vPBR;

uniform vec3 uEyePos;
uniform int uMode; // 0=PBR, 1=MatCap, 2=Wireframe(dark base), 3=XRay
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

void main() {
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) {
        if (uShowBackfaces == 1) {
            fragColor = vec4(0.88, 0.30, 0.28, vColor.a);
            return;
        }
        N = -N;
    }

    vec3 V = normalize(uEyePos - vWorldPos);
    if (uMode == 1) {
        // Analytical studio MatCap clay shading
        vec3 vn = normalize(mat3(uView) * N);
        float key = pow(max(dot(vn, normalize(vec3(0.45, 0.65, 0.60))), 0.0), 1.4);
        float spec = pow(max(dot(reflect(-normalize(vec3(0.45, 0.65, 0.60)), vn), vec3(0.0, 0.0, 1.0)), 0.0), 22.0);
        float rim = pow(1.0 - max(vn.z, 0.0), 2.5);
        vec3 clay = mix(vec3(0.32, 0.26, 0.24), vec3(0.88, 0.78, 0.72), key);
        clay += vec3(0.18, 0.22, 0.30) * rim + vec3(0.35) * spec;
        // Blend subtle selection tint if vertex color alpha carries flag via tint
        vec3 finalCol = mix(clay, vColor.rgb, 0.22);
        fragColor = vec4(finalCol, vColor.a);
        return;
    }

    if (uMode == 2) {
        float diff = 0.35 + 0.65 * max(dot(N, normalize(vec3(0.5, 0.8, 0.6))), 0.0);
        fragColor = vec4(vec3(0.13, 0.16, 0.21) * diff, 1.0);
        return;
    }

    if (uMode == 3) {
        float fres = pow(1.0 - max(dot(N, V), 0.0), 1.8);
        vec3 col = mix(vColor.rgb * 0.65, vec3(0.38, 0.82, 1.0), fres * 0.7);
        fragColor = vec4(col, 0.32 + fres * 0.28);
        return;
    }

    // Studio 3-point PBR metallic-roughness
    float metallic = clamp(vPBR.x, 0.0, 1.0);
    float roughness = clamp(vPBR.y, 0.05, 1.0);
    vec3 albedo = vColor.rgb;
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    vec3 L1 = normalize(vec3(0.55, 0.82, 0.62)); // Key warm light
    vec3 C1 = vec3(1.55, 1.48, 1.38);
    vec3 L2 = normalize(vec3(-0.70, 0.35, -0.50)); // Fill cool light
    vec3 C2 = vec3(0.48, 0.60, 0.82);
    vec3 L3 = normalize(vec3(0.05, 0.30, -0.95)); // Rim light
    vec3 C3 = vec3(0.45, 0.56, 0.72);

    vec3 Lo = vec3(0.0);
    vec3 lights[3] = vec3[3](L1, L2, L3);
    vec3 cols[3] = vec3[3](C1, C2, C3);
    for (int i = 0; i < 3; ++i) {
        vec3 L = lights[i];
        vec3 H = normalize(V + L);
        float ndl = max(dot(N, L), 0.0);
        float ndv = max(dot(N, V), 0.001);
        float D = distGGX(N, H, roughness);
        vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
        float k = (roughness + 1.0);
        k = (k * k) / 8.0;
        float G = (ndv / (ndv * (1.0 - k) + k)) * (ndl / (ndl * (1.0 - k) + k + 0.0001));
        vec3 spec = (D * G * F) / max(4.0 * ndv * ndl, 0.001);
        vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
        Lo += (kD * albedo / 3.14159265 + spec) * cols[i] * ndl;
    }

    vec3 hemi = mix(vec3(0.09, 0.10, 0.13), vec3(0.26, 0.30, 0.36), N.y * 0.5 + 0.5);
    vec3 ambient = hemi * albedo * (1.0 - metallic * 0.45);
    vec3 color = ambient + Lo;
    // ACES-lite tone map & gamma
    color = color / (color + vec3(1.0));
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
    float edge = smoothstep(0.5, 0.36, d);
    fragColor = vec4(vColor.rgb, vColor.a * edge);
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
    if (!v || !f) return 0;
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

void pushTriVert(std::vector<float>& dst, const Vec3& p, const Vec3& n, const Vec4& col, float met, float rough) {
    dst.push_back(p.x); dst.push_back(p.y); dst.push_back(p.z);
    dst.push_back(n.x); dst.push_back(n.y); dst.push_back(n.z);
    dst.push_back(col.x); dst.push_back(col.y); dst.push_back(col.z); dst.push_back(col.w);
    dst.push_back(met); dst.push_back(rough);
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

} // namespace

Renderer::~Renderer() {
    release();
}

bool Renderer::init() {
    if (!compilePrograms()) return false;
    buildBackgroundQuad();
    buildGridBuffers();

    glGenVertexArrays(1, &dynVao_);
    glGenBuffers(1, &dynVbo_);
    glBindVertexArray(dynVao_);
    glBindBuffer(GL_ARRAY_BUFFER, dynVbo_);
    constexpr GLsizei surfStride = 12 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, surfStride, reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, surfStride, reinterpret_cast<void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, surfStride, reinterpret_cast<void*>(6 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, surfStride, reinterpret_cast<void*>(10 * sizeof(float)));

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
    if (bgProgram_) { glDeleteProgram(bgProgram_); bgProgram_ = 0; }
    if (surfaceProgram_) { glDeleteProgram(surfaceProgram_); surfaceProgram_ = 0; }
    if (lineProgram_) { glDeleteProgram(lineProgram_); lineProgram_ = 0; }
    if (pointProgram_) { glDeleteProgram(pointProgram_); pointProgram_ = 0; }
    if (bgVao_) { glDeleteVertexArrays(1, &bgVao_); bgVao_ = 0; }
    if (bgVbo_) { glDeleteBuffers(1, &bgVbo_); bgVbo_ = 0; }
    if (gridVao_) { glDeleteVertexArrays(1, &gridVao_); gridVao_ = 0; }
    if (gridVbo_) { glDeleteBuffers(1, &gridVbo_); gridVbo_ = 0; }
    if (dynVao_) { glDeleteVertexArrays(1, &dynVao_); dynVao_ = 0; }
    if (dynVbo_) { glDeleteBuffers(1, &dynVbo_); dynVbo_ = 0; }
    if (lineVao_) { glDeleteVertexArrays(1, &lineVao_); lineVao_ = 0; }
    if (lineVbo_) { glDeleteBuffers(1, &lineVbo_); lineVbo_ = 0; }
    if (ptVao_) { glDeleteVertexArrays(1, &ptVao_); ptVao_ = 0; }
    if (ptVbo_) { glDeleteBuffers(1, &ptVbo_); ptVbo_ = 0; }
    initialized_ = false;
}

void Renderer::resize(int width, int height) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    glViewport(0, 0, width_, height_);
}

bool Renderer::compilePrograms() {
    bgProgram_ = linkProgram(kBgVert, kBgFrag);
    surfaceProgram_ = linkProgram(kSurfVert, kSurfFrag);
    lineProgram_ = linkProgram(kLineVert, kLineFrag);
    pointProgram_ = linkProgram(kPointVert, kPointFrag);
    return bgProgram_ && surfaceProgram_ && lineProgram_ && pointProgram_;
}

void Renderer::buildBackgroundQuad() {
    const float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenVertexArrays(1, &bgVao_);
    glGenBuffers(1, &bgVbo_);
    glBindVertexArray(bgVao_);
    glBindBuffer(GL_ARRAY_BUFFER, bgVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glBindVertexArray(0);
}

void Renderer::buildGridBuffers() {
    std::vector<float> verts;
    const int half = 12;
    for (int i = -half; i <= half; ++i) {
        float t = static_cast<float>(i);
        float fade = 1.0f - (std::fabs(t) / (half + 1.0f)) * 0.7f;
        if (i == 0) {
            pushLine(verts, {-static_cast<float>(half), 0.0f, 0.0f}, {static_cast<float>(half), 0.0f, 0.0f}, {0.92f, 0.32f, 0.32f, 0.85f});
            pushLine(verts, {0.0f, 0.0f, -static_cast<float>(half)}, {0.0f, 0.0f, static_cast<float>(half)}, {0.30f, 0.56f, 0.96f, 0.85f});
        } else {
            bool major = (i % 4 == 0);
            float a = (major ? 0.28f : 0.13f) * fade;
            Vec4 col{0.62f, 0.68f, 0.78f, a};
            pushLine(verts, {t, 0.0f, -static_cast<float>(half)}, {t, 0.0f, static_cast<float>(half)}, col);
            pushLine(verts, {-static_cast<float>(half), 0.0f, t}, {static_cast<float>(half), 0.0f, t}, col);
        }
    }
    // Vertical Y origin indicator
    pushLine(verts, {0.0f, 0.0f, 0.0f}, {0.0f, 1.4f, 0.0f}, {0.34f, 0.86f, 0.44f, 0.65f});

    gridVertexCount_ = static_cast<GLsizei>(verts.size() / 7);
    glGenVertexArrays(1, &gridVao_);
    glGenBuffers(1, &gridVbo_);
    glBindVertexArray(gridVao_);
    glBindBuffer(GL_ARRAY_BUFFER, gridVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)), verts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(0));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
}

void Renderer::render(const tmesh::Scene& scene) {
    if (!initialized_) return;
    glClearColor(0.08f, 0.10f, 0.13f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    renderBackground();
    Mat4 vp = viewProj();

    if (showGrid) renderGridAndAxes(vp);
    renderSceneObjects(scene, vp);
    renderSymmetryPlanes(scene, vp);
    renderEditOverlays(scene, vp);
    renderAxisGuide(scene, vp);
}

void Renderer::renderBackground() {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glUseProgram(bgProgram_);
    glBindVertexArray(bgVao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void Renderer::renderGridAndAxes(const tmesh::Mat4& vp) {
    glUseProgram(lineProgram_);
    glUniformMatrix4fv(glGetUniformLocation(lineProgram_, "uVP"), 1, GL_FALSE, vp.m.data());
    glLineWidth(1.0f);
    glBindVertexArray(gridVao_);
    glDrawArrays(GL_LINES, 0, gridVertexCount_);
}

void Renderer::renderSceneObjects(const tmesh::Scene& scene, const tmesh::Mat4& vp) {
    triVerts_.clear();
    bool isXRay = (shadingMode == ShadingMode::XRay);

    for (const auto& obj : scene.objects) {
        if (!obj.visible) continue;
        const Mesh& mesh = scene.ensureEvaluated(obj.id);
        Mat4 world = scene.worldMatrix(obj.id);
        Mat4 nMat = world.inverse().transpose();
        auto tris = mesh.triangulate();
        bool isActive = (obj.id == scene.activeObjectId);

        for (const auto& tri : tris) {
            Vec3 p0 = world.transformPoint(mesh.vertices[tri.v0].pos);
            Vec3 p1 = world.transformPoint(mesh.vertices[tri.v1].pos);
            Vec3 p2 = world.transformPoint(mesh.vertices[tri.v2].pos);
            Vec3 fn = (p1 - p0).cross(p2 - p0).normalized();

            Vec3 n0 = (shadingMode == ShadingMode::MatCap) ? nMat.transformVector(mesh.vertices[tri.v0].normal).normalized() : fn;
            Vec3 n1 = (shadingMode == ShadingMode::MatCap) ? nMat.transformVector(mesh.vertices[tri.v1].normal).normalized() : fn;
            Vec3 n2 = (shadingMode == ShadingMode::MatCap) ? nMat.transformVector(mesh.vertices[tri.v2].normal).normalized() : fn;

            uint32_t mIdx = std::min<uint32_t>(tri.materialIndex, static_cast<uint32_t>(std::max<size_t>(1, scene.materials.size()) - 1));
            Material mat = scene.materials.empty() ? Material{} : scene.materials[mIdx];
            Vec4 col = mat.baseColor;

            // Highlight selected faces cleanly (when base mesh directly matches face index)
            bool faceSelected = isActive && scene.selectMode == SelectMode::Face &&
                                tri.faceIndex < obj.baseMesh.faces.size() &&
                                obj.modifiers.empty() && obj.baseMesh.faces[tri.faceIndex].selected;
            if (faceSelected) {
                col = {0.20f, 0.78f, 0.98f, 1.0f};
            } else if (isActive && scene.selectMode == SelectMode::Object) {
                col = {std::min(1.0f, col.x + 0.08f), std::min(1.0f, col.y + 0.14f), std::min(1.0f, col.z + 0.18f), col.w};
            }

            pushTriVert(triVerts_, p0, n0, col, mat.metallic, mat.roughness);
            pushTriVert(triVerts_, p1, n1, col, mat.metallic, mat.roughness);
            pushTriVert(triVerts_, p2, n2, col, mat.metallic, mat.roughness);
        }
    }

    if (triVerts_.empty()) return;

    glUseProgram(surfaceProgram_);
    glUniformMatrix4fv(glGetUniformLocation(surfaceProgram_, "uVP"), 1, GL_FALSE, vp.m.data());
    Mat4 view = camera.viewMatrix();
    glUniformMatrix4fv(glGetUniformLocation(surfaceProgram_, "uView"), 1, GL_FALSE, view.m.data());
    Vec3 eyePos = camera.eye();
    glUniform3f(glGetUniformLocation(surfaceProgram_, "uEyePos"), eyePos.x, eyePos.y, eyePos.z);
    glUniform1i(glGetUniformLocation(surfaceProgram_, "uMode"), static_cast<int>(shadingMode));
    glUniform1i(glGetUniformLocation(surfaceProgram_, "uShowBackfaces"), showBackfaces ? 1 : 0);

    if (isXRay) glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0f, 1.0f);

    glBindVertexArray(dynVao_);
    glBindBuffer(GL_ARRAY_BUFFER, dynVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(triVerts_.size() * sizeof(float)), triVerts_.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(triVerts_.size() / 12));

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
            Vec4 c{0.96f, 0.36f, 0.36f, 0.55f};
            pushLine(lineVerts_, w.transformPoint({0, -s, -s}), w.transformPoint({0, s, -s}), c);
            pushLine(lineVerts_, w.transformPoint({0, s, -s}), w.transformPoint({0, s, s}), c);
            pushLine(lineVerts_, w.transformPoint({0, s, s}), w.transformPoint({0, -s, s}), c);
            pushLine(lineVerts_, w.transformPoint({0, -s, s}), w.transformPoint({0, -s, -s}), c);
        }
        if (mod.mirrorZ) {
            Vec4 c{0.34f, 0.58f, 0.98f, 0.55f};
            pushLine(lineVerts_, w.transformPoint({-s, -s, 0}), w.transformPoint({s, -s, 0}), c);
            pushLine(lineVerts_, w.transformPoint({s, -s, 0}), w.transformPoint({s, s, 0}), c);
            pushLine(lineVerts_, w.transformPoint({s, s, 0}), w.transformPoint({-s, s, 0}), c);
            pushLine(lineVerts_, w.transformPoint({-s, s, 0}), w.transformPoint({-s, -s, 0}), c);
        }
    }
    if (lineVerts_.empty()) return;

    glUseProgram(lineProgram_);
    glUniformMatrix4fv(glGetUniformLocation(lineProgram_, "uVP"), 1, GL_FALSE, vp.m.data());
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lineVerts_.size() * sizeof(float)), lineVerts_.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVerts_.size() / 7));
}

void Renderer::renderEditOverlays(const tmesh::Scene& scene, const tmesh::Mat4& vp) {
    lineVerts_.clear();
    pointVerts_.clear();

    for (const auto& obj : scene.objects) {
        if (!obj.visible) continue;
        bool isActive = (obj.id == scene.activeObjectId);
        Mat4 world = scene.worldMatrix(obj.id);
        const Mesh& evalMesh = scene.ensureEvaluated(obj.id);

        if (showWireOverlay || shadingMode == ShadingMode::Wireframe || shadingMode == ShadingMode::XRay || isActive) {
            Vec4 wireCol = isActive ? Vec4{0.10f, 0.14f, 0.20f, 0.55f} : Vec4{0.08f, 0.10f, 0.14f, 0.30f};
            if (shadingMode == ShadingMode::Wireframe) wireCol = isActive ? Vec4{0.46f, 0.86f, 1.0f, 0.90f} : Vec4{0.48f, 0.56f, 0.68f, 0.55f};
            if (shadingMode == ShadingMode::XRay) wireCol = isActive ? Vec4{0.62f, 0.90f, 1.0f, 0.72f} : Vec4{0.45f, 0.60f, 0.72f, 0.35f};

            for (const auto& e : evalMesh.edges()) {
                Vec3 a = world.transformPoint(evalMesh.vertices[e.v0].pos);
                Vec3 b = world.transformPoint(evalMesh.vertices[e.v1].pos);
                pushLine(lineVerts_, a, b, wireCol);
            }
        }

        // Base-mesh selection overlays (always sharp so non-destructive modifiers don't hide what you're editing!)
        if (isActive) {
            const Mesh& base = obj.baseMesh;
            if (scene.selectMode == SelectMode::Face) {
                for (const auto& f : base.faces) {
                    if (!f.selected) continue;
                    for (size_t i = 0; i < f.verts.size(); ++i) {
                        Vec3 a = world.transformPoint(base.vertices[f.verts[i]].pos);
                        Vec3 b = world.transformPoint(base.vertices[f.verts[(i + 1) % f.verts.size()]].pos);
                        pushLine(lineVerts_, a, b, {0.26f, 0.88f, 1.0f, 1.0f});
                    }
                }
            } else if (scene.selectMode == SelectMode::Edge) {
                for (const auto& ek : base.selectedEdges) {
                    if (ek.a >= base.vertices.size() || ek.b >= base.vertices.size()) continue;
                    pushLine(lineVerts_, world.transformPoint(base.vertices[ek.a].pos),
                             world.transformPoint(base.vertices[ek.b].pos), {1.0f, 0.72f, 0.22f, 1.0f});
                }
            } else if (scene.selectMode == SelectMode::Vertex) {
                for (const auto& v : base.vertices) {
                    Vec3 wp = world.transformPoint(v.pos);
                    if (v.selected) pushPoint(pointVerts_, wp, {1.0f, 0.76f, 0.18f, 1.0f}, 20.0f);
                    else pushPoint(pointVerts_, wp, {0.82f, 0.88f, 0.96f, 0.85f}, 11.0f);
                }
            }
        }
    }

    if (!lineVerts_.empty()) {
        glUseProgram(lineProgram_);
        glUniformMatrix4fv(glGetUniformLocation(lineProgram_, "uVP"), 1, GL_FALSE, vp.m.data());
        glBindVertexArray(lineVao_);
        glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lineVerts_.size() * sizeof(float)), lineVerts_.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVerts_.size() / 7));
    }

    if (!pointVerts_.empty()) {
        glDisable(GL_DEPTH_TEST);
        glUseProgram(pointProgram_);
        glUniformMatrix4fv(glGetUniformLocation(pointProgram_, "uVP"), 1, GL_FALSE, vp.m.data());
        glBindVertexArray(ptVao_);
        glBindBuffer(GL_ARRAY_BUFFER, ptVbo_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(pointVerts_.size() * sizeof(float)), pointVerts_.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(pointVerts_.size() / 8));
        glEnable(GL_DEPTH_TEST);
    }
}

void Renderer::renderAxisGuide(const tmesh::Scene& scene, const tmesh::Mat4& vp) {
    if (activeAxisGuide == AxisLock::Free) return;
    const SceneObject* active = scene.activeObject();
    if (!active) return;

    Vec3 center = scene.worldMatrix(active->id).transformPoint(active->baseMesh.selectionCentroid(scene.selectMode));
    lineVerts_.clear();
    const float len = 10.0f;
    if (activeAxisGuide == AxisLock::X || activeAxisGuide == AxisLock::XY || activeAxisGuide == AxisLock::XZ) {
        pushLine(lineVerts_, center - Vec3{len, 0, 0}, center + Vec3{len, 0, 0}, {1.0f, 0.30f, 0.30f, 0.90f});
    }
    if (activeAxisGuide == AxisLock::Y || activeAxisGuide == AxisLock::XY || activeAxisGuide == AxisLock::YZ) {
        pushLine(lineVerts_, center - Vec3{0, len, 0}, center + Vec3{0, len, 0}, {0.32f, 0.94f, 0.44f, 0.90f});
    }
    if (activeAxisGuide == AxisLock::Z || activeAxisGuide == AxisLock::XZ || activeAxisGuide == AxisLock::YZ) {
        pushLine(lineVerts_, center - Vec3{0, 0, len}, center + Vec3{0, 0, len}, {0.30f, 0.62f, 1.0f, 0.90f});
    }
    if (lineVerts_.empty()) return;

    glUseProgram(lineProgram_);
    glUniformMatrix4fv(glGetUniformLocation(lineProgram_, "uVP"), 1, GL_FALSE, vp.m.data());
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(lineVerts_.size() * sizeof(float)), lineVerts_.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVerts_.size() / 7));
}

} // namespace tmesh::gl
