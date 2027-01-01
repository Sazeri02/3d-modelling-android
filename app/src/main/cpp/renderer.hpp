#pragma once

#include "thumbmesh/math.hpp"
#include "thumbmesh/picking.hpp"
#include "thumbmesh/scene.hpp"

#include <GLES3/gl3.h>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace tmesh::gl {

enum class ShadingMode : int {
    PBR = 0,
    MatCap = 1,
    Wireframe = 2,
    XRay = 3,
    ClayRed = 4,
    Chrome = 5,
    NormalMap = 6
};

struct CameraState {
    float aspect = 1.f;
    tmesh::Vec3 target{0.0f, 0.5f, 0.0f};
    float yawRad = 0.62f;
    float pitchRad = 0.42f;
    float distance = 4.2f;
    float fovDeg = 46.0f;
    bool orthographic = false;

    // Smooth view-preset transition state
    bool animating = false;
    tmesh::Vec3 animGoalTarget{0.0f, 0.5f, 0.0f};
    float animGoalYaw = 0.62f;
    float animGoalPitch = 0.42f;
    float animGoalDist = 4.2f;

    tmesh::Vec3 eye() const;
    tmesh::Vec3 forward() const;
    tmesh::Vec3 right() const;
    tmesh::Vec3 up() const;
    float orthoHalfHeight() const;
    float worldUnitsPerPixel(float viewportHeight) const;

    tmesh::Mat4 viewMatrix() const;
    tmesh::Mat4 projMatrix(float width, float height) const;
    tmesh::Mat4 viewProjMatrix(float width, float height) const;

    void orbit(float dYaw, float dPitch);
    void pan(float dxPx, float dyPx, float viewportHeight);
    void zoom(float scale);
    void frameBounds(const tmesh::AABB& box);
    void setPreset(int preset, bool animate = true);
    bool stepAnimation(float dtSec = 0.016f);
};

struct CachedObjectGL {
    GLuint surfVao = 0;
    GLuint surfVbo = 0;
    GLsizei surfVertCount = 0;

    GLuint wireVao = 0;
    GLuint wireVbo = 0;
    GLsizei wireVertCount = 0;

    std::vector<uint32_t> materials;
    uint64_t versionHash = 0;
    tmesh::Mat4 worldMatrix = tmesh::Mat4::identity();
};

class Renderer {
public:
    CameraState camera;
    ShadingMode shadingMode = ShadingMode::PBR;
    bool showGrid = true;
    float gridStep = 0.25f;
    bool showWireOverlay = true;
    bool showBackfaces = false;
    tmesh::AxisLock activeAxisGuide = tmesh::AxisLock::Free;
    int activeToolMode = 0; // 0=Select, 1=Move, 2=Rotate, 3=Scale
    tmesh::GizmoHandle hoveredGizmoHandle = tmesh::GizmoHandle::None;

    // Live GPU 2.5x Magnifier Loupe overlay state
    bool loupeActive = false;
    float loupeTouchX = 0.0f;
    float loupeTouchY = 0.0f;
    float loupeCenterX = 0.0f;
    float loupeCenterY = 0.0f;
    float loupeSizePx = 220.0f;

    ~Renderer();

    bool init();
    void release();
    void resize(int width, int height);
    void invalidateCache();
    void render(const tmesh::Scene& scene);

    int width() const { return width_; }
    int height() const { return height_; }
    float gizmoWorldScale(const tmesh::Vec3& pivotWorld) const;
    tmesh::Mat4 viewProj() const { return camera.viewProjMatrix(static_cast<float>(width_), static_cast<float>(height_)); }

private:
    bool compilePrograms();
    void buildFullscreenQuad();
    void syncObjectCache(const tmesh::Scene& scene);
    void pruneObjectCache(const tmesh::Scene& scene);
    void destroyCachedObject(CachedObjectGL& c);

    void renderPass(const tmesh::Scene& scene, const tmesh::Mat4& vp, const tmesh::Mat4& vpInv, bool isLoupe);
    void renderBackground();
    void renderInfiniteGrid(const tmesh::Mat4& vp, const tmesh::Mat4& vpInv);
    void renderSceneObjects(const tmesh::Scene& scene, const tmesh::Mat4& vp);
    void renderSymmetryPlanes(const tmesh::Scene& scene, const tmesh::Mat4& vp);
    void renderEditOverlays(const tmesh::Scene& scene, const tmesh::Mat4& vp);
    void renderTransformGizmo(const tmesh::Scene& scene, const tmesh::Mat4& vp);
    void renderAxisGuide(const tmesh::Scene& scene, const tmesh::Mat4& vp);
    void renderLoupePass(const tmesh::Scene& scene);

    int width_ = 1;
    int height_ = 1;
    bool initialized_ = false;

    GLuint bgProgram_ = 0;
    GLuint gridProgram_ = 0;
    GLuint surfaceProgram_ = 0;
    GLuint lineProgram_ = 0;
    GLuint pointProgram_ = 0;

    // Cached uniform locations (zero glGetUniformLocation calls per frame)
    GLint uGridVP_ = -1;
    GLint uGridVPInv_ = -1;
    GLint uGridEyePos_ = -1;
    GLint uGridStep_ = -1;
    GLint uGridOrtho_ = -1;

    GLint uSurfVP_ = -1;
    GLint uSurfModel_ = -1;
    GLint uSurfNormalMat_ = -1;
    GLint uSurfView_ = -1;
    GLint uSurfEyePos_ = -1;
    GLint uSurfMode_ = -1;
    GLint uSurfShowBackfaces_ = -1;

    GLint uLineVP_ = -1;
    GLint uPointVP_ = -1;

    GLuint quadVao_ = 0;
    GLuint quadVbo_ = 0;

    GLuint lineVao_ = 0;
    GLuint lineVbo_ = 0;
    GLuint ptVao_ = 0;
    GLuint ptVbo_ = 0;

    std::unordered_map<uint32_t, CachedObjectGL> objectCache_;

    // Reusable CPU staging vectors for dynamic overlays & one-time VBO builds
    std::vector<float> triVerts_;
    std::vector<float> lineVerts_;
    std::vector<float> pointVerts_;
};

} // namespace tmesh::gl
