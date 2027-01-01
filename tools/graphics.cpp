#include "renderer.hpp"
#include <EGL/egl.h>
#include <cassert>
#include <iomanip>
#include <iostream>
#include <vector>
using namespace tmesh;
using namespace std;
static bool failOnce = true;
static vector<GLuint> compiled;
extern "C" void __real_glShaderSource(GLuint, GLsizei, const GLchar *const *, const GLint *);
extern "C" void __wrap_glShaderSource(GLuint shader, GLsizei count, const GLchar *const *source,
                                      const GLint *length) {
    if (failOnce) {
        failOnce = false;
        const GLchar *invalid = "deliberately invalid test shader";
        __real_glShaderSource(shader, 1, &invalid, nullptr);
    } else {
        __real_glShaderSource(shader, count, source, length);
    }
}
extern "C" GLuint __real_glCreateProgram();
extern "C" GLuint __wrap_glCreateProgram() {
    auto id = __real_glCreateProgram();
    compiled.push_back(id);
    return id;
}
static constexpr int W = 540, H = 1080;
size_t nUploads = 0, bytes = 0, dynamicBytes = 0;
extern "C" void __real_glBufferData(GLenum, GLsizeiptr, const void *, GLenum);
extern "C" void __wrap_glBufferData(GLenum target, GLsizeiptr n, const void *b, GLenum usage) {
    if (usage == GL_STATIC_DRAW) {
        nUploads++;
        bytes += n;
    } else
        dynamicBytes += n;
    __real_glBufferData(target, n, b, usage);
}
static void clearStats() { nUploads = bytes = dynamicBytes = 0; }
static void show(string label, gl::Renderer &r, Scene &s) {
    clearStats();
    r.render(s);
    glFinish();
    assert(glGetError() == GL_NO_ERROR);
    cout << label << " static vbo calls=" << nUploads << " bytes=" << bytes
         << " dynamicBytes=" << dynamicBytes << " GLerror=" << glGetError() << "\n";
}
static int span(int x, int y, int width) {
    vector<unsigned char> pixels(width * 4);
    glReadPixels(x, y, width, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    int start = width, end = 0;
    for (int j = 0; j < width; j++)
        if (pixels[4 * j + 1] > 80) {
            start = min(j, start);
            end = max(j, end);
        }
    return max(0, 1 + end - start);
}
int main() {
    auto d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint maj, min;
    assert(eglInitialize(d, &maj, &min));
    EGLConfig c;
    EGLint n;
    EGLint attrs[] = {EGL_SURFACE_TYPE,
                      EGL_PBUFFER_BIT,
                      EGL_RENDERABLE_TYPE,
                      EGL_OPENGL_ES3_BIT,
                      EGL_RED_SIZE,
                      8,
                      EGL_GREEN_SIZE,
                      8,
                      EGL_BLUE_SIZE,
                      8,
                      EGL_DEPTH_SIZE,
                      24,
                      EGL_NONE};
    assert(eglChooseConfig(d, attrs, &c, 1, &n) && n == 1);
    EGLint pb[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE},
           ctxAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    auto surface = eglCreatePbufferSurface(d, c, pb);
    auto ctx = eglCreateContext(d, c, EGL_NO_CONTEXT, ctxAttrs);
    assert(eglMakeCurrent(d, surface, surface, ctx));
    cout << glGetString(GL_RENDERER) << " / " << glGetString(GL_VERSION) << endl;
    gl::Renderer r;
    // One invalid shader must fail the whole pipeline and discard all
    // partially linked programs before the user retries in the same context.
    assert(!r.init());
    assert(!compiled.empty());
    for (auto id : compiled)
        assert(glIsProgram(id) == GL_FALSE);
    cout << "Failed initialization cleaned up. Retrying." << endl;
    assert(r.init());
    r.resize(W, H);
    Scene s;
    s.selectMode = SelectMode::Object;
    r.showGrid = false;
    r.showWireOverlay = false;
    r.camera.setPreset(1, false);
    r.camera.orthographic = true;
    s.setObjectTransform(1, {0, .5, 0}, {}, {.12f, .12f, .12f});
    show("first", r, s);
    show("idle redraw", r, s);
    r.loupeActive = true;
    r.loupeTouchX = 270;
    r.loupeTouchY = 540;
    r.loupeCenterX = 270;
    r.loupeCenterY = 372;
    r.loupeSizePx = 156;
    show("loupe", r, s);
    int mainSpan = span(0, 540, W), mag = span(192, H - 372, 156);
    cout << "cube screen width=" << mainSpan << "px loupe width=" << mag
         << "px ratio=" << float(mag) / mainSpan << '\n';
    assert(mainSpan > 0 && abs(float(mag) / mainSpan - 2.6f) < .15f);
    r.loupeActive = false;
    for (int i = 0; i < 7; ++i) {
        r.shadingMode = gl::ShadingMode(i);
        show("mode " + to_string(i), r, s);
        assert(nUploads == 0);
    }
    r.shadingMode = gl::ShadingMode::PBR;
    r.camera.setPreset(0, false);
    for (unsigned i = 1; i < 12; i++)
        s.addPrimitive(PrimitiveType::Cube, "cube", {float(i), .5, 0});
    show("12 objects", r, s);
    s.setObjectTransform(1, {.25, .5, 0}, {}, {1, 1, 1});
    show("move only obj1", r, s);
    assert(nUploads == 0);
    s.materials[4].roughness = .6f;
    show("change unused material", r, s);
    assert(nUploads == 0);
    r.camera.orbit(.5, 0);
    show("orbit", r, s);
    s.selectMode = SelectMode::Vertex;
    show("switch to vertex", r, s);
    auto &o = *s.activeObject();
    o.baseMesh = makePlane(2, 128);
    s.markObjectAndDependentsDirty(o.id);
    show("128 grid, vertex mode", r, s);
    show("repeat vertex mode", r, s);
    s.selectMode = SelectMode::Object;
    show("switch to object", r, s);
    s.beginSession(ModalOpType::Move, AxisLock::X);
    s.updateTransformSession({.1f, 0, 0}, 0, 1, false, .25f, 15);
    show("drag grid in object mode", r, s);
    assert(nUploads == 0);
    s.cancelSession();
    for (float size : {1.f, 10.f, 100.f}) {
        auto m = makeCube(size);
        r.camera.orthographic = false;
        r.camera.setPreset(0, false);
        r.camera.frameBounds(m.bounds());
        for (int i = 0; i < 160; i++)
            r.camera.stepAnimation();
        int clipped = 0;
        for (auto &v : m.vertices) {
            auto p = r.viewProj().transformPoint(v.pos);
            clipped += abs(p.x) > 1 || abs(p.y) > 1 || abs(p.z) > 1;
        }
        assert(!clipped);
        cout << "Frame " << size << " cube portrait, distance=" << r.camera.distance
             << " cornersOutside=" << clipped << "/8\n";
    }
    r.camera.setPreset(3, false);
    assert(abs(r.camera.forward().z) < 1e-6f);
    cout << "top view forward Z=" << r.camera.forward().z << " expected=0\n";
    r.release();
    eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(d, ctx);
    eglDestroySurface(d, surface);
    eglTerminate(d);
}
