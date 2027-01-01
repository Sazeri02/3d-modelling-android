#pragma once

#include "thumbmesh/math.hpp"
#include "thumbmesh/scene.hpp"

#include <GLES3/gl3.h>
#include <cstdint>
#include <vector>

namespace tmesh::gl {

enum class ShadingMode : int {
    PBR = 0,
    MatCap = 1,
    Wireframe = 2,
    XRay = 3
};

struct CameraState {
    tmesh::Vec3 target{0.0f, 0.5f, 0.0f};
    float yawRad = 0.62f;
    float pitchRad = 0.42f;
    float distance = 4.2f;
    float fovDeg = 46.0f;

    tmesh::Vec3 eye() const;
    tmesh::Mat4 viewMatrix() const;
    tmesh::Mat4 projMatrix(float width, float height) const;
    tmesh::Mat4 viewProjMatrix(float width, float height) const;
    void orbit(float dYaw, float dPitch);
    void pan(float dxPx, float dyPx, float viewportHeight);
    void zoom(float scale);
    void frameBounds(const tmesh::AABB& box);
};

class Renderer {
public:
    CameraState camera;
    ShadingMode shadingMode = ShadingMode::PBR;
    bool showGrid = true;
    bool showWireOverlay = true;
    bool showBackfaces = false;
    tmesh::AxisLock activeAxisGuide = tmesh::AxisLock::Free;

    ~Renderer();

    bool init();
    void release();
    void resize(int width, int height);
    void render(const tmesh::Scene& scene);

    int width() const { return width_; }
    int height() const { return height_; }
    tmesh::Mat4 viewProj() const { return camera.viewProjMatrix(static_cast<float>(width_), static_cast<float>(height_)); }

private:
    bool compilePrograms();
    void buildGridBuffers();
    void buildBackgroundQuad();
    void renderBackground();
    void renderGridAndAxes(const tmesh::Mat4& vp);
    void renderSymmetryPlanes(const tmesh::Scene& scene, const tmesh::Mat4& vp);
    void renderAxisGuide(const tmesh::Scene& scene, const tmesh::Mat4& vp);
    void renderSceneObjects(const tmesh::Scene& scene, const tmesh::Mat4& vp);
    void renderEditOverlays(const tmesh::Scene& scene, const tmesh::Mat4& vp);

    int width_ = 1;
    int height_ = 1;
    bool initialized_ = false;

    GLuint bgProgram_ = 0;
    GLuint surfaceProgram_ = 0;
    GLuint lineProgram_ = 0;
    GLuint pointProgram_ = 0;

    GLuint bgVao_ = 0;
    GLuint bgVbo_ = 0;

    GLuint gridVao_ = 0;
    GLuint gridVbo_ = 0;
    GLsizei gridVertexCount_ = 0;

    GLuint dynVao_ = 0;
    GLuint dynVbo_ = 0;
    GLuint lineVao_ = 0;
    GLuint lineVbo_ = 0;
    GLuint ptVao_ = 0;
    GLuint ptVbo_ = 0;

    // Reusable CPU staging vectors to avoid per-frame allocations.
    std::vector<float> triVerts_;
    std::vector<float> lineVerts_;
    std::vector<float> pointVerts_;
};

} // namespace tmesh::gl
