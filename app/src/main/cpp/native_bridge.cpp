#include "renderer.hpp"
#include "thumbmesh/history.hpp"
#include "thumbmesh/io.hpp"
#include "thumbmesh/ops.hpp"
#include "thumbmesh/picking.hpp"
#include "thumbmesh/scene.hpp"

#include <jni.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>

using namespace tmesh;

namespace {

std::mutex g_mutex;
Scene g_scene;
History g_history(128, 32 * 1024 * 1024);
gl::Renderer g_renderer;
SnapConfig g_snapConfig;
uint64_t g_revision = 0;
bool g_historyDiscarded = false;
std::mutex g_fileMutex;

void checkpoint(const std::string& label) {
    if (g_scene.session.active) return;
    g_history.push(g_scene, label);
    ++g_revision;
}

std::string jstrToStd(JNIEnv* env, jstring s) {
    if (!s) return "";
    // File formats and filesystem APIs use standard UTF-8, unlike JNI Modified UTF-8.
    jclass type = env->GetObjectClass(s);
    auto getBytes = env->GetMethodID(type, "getBytes", "(Ljava/lang/String;)[B");
    jstring utf8 = env->NewStringUTF("UTF-8");
    auto buffer = static_cast<jbyteArray>(env->CallObjectMethod(s, getBytes, utf8));
    if (!buffer) return {};
    std::string result(env->GetArrayLength(buffer), '\0');
    env->GetByteArrayRegion(buffer, 0, result.size(), reinterpret_cast<jbyte*>(result.data()));
    return result;
}

jstring javaString(JNIEnv* env, const std::string& text) {
    auto bytes = env->NewByteArray(text.size());
    if (!bytes) return nullptr;
    env->SetByteArrayRegion(bytes, 0, text.size(), reinterpret_cast<const jbyte*>(text.data()));
    jclass type = env->FindClass("java/lang/String");
    auto constructor = env->GetMethodID(type, "<init>", "([BLjava/lang/String;)V");
    return static_cast<jstring>(env->NewObject(type, constructor, bytes, env->NewStringUTF("UTF-8")));
}

void ensureHistorySeeded() {
    if (g_history.count() == 0) {
        checkpoint("Initial");
    }
}

std::string escapeField(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '|' || c == '\n' || c == '\r' || c == ';') out.push_back(' ');
        else out.push_back(c);
    }
    return out;
}

void buildSceneTemplate(int templateId, const std::string& name) {
    g_scene.resetWithDefaultCube();
    g_scene.name = name.empty() ? "Untitled Project" : name;

    if (templateId == 1) {
        // Hard-Surface Sci-Fi Crate starter
        if (auto* o = g_scene.activeObject()) {
            o->name = "Sci-Fi Crate";
            o->baseMesh.selectAll(SelectMode::Face);
            ops::insetFaces(o->baseMesh, 0.22f, -0.08f, true);
            o->baseMesh.clearSelection();
            o->baseMesh.faces[4].selected = true;
            uint32_t bevId = g_scene.addModifier(o->id, ModifierType::Bevel);
            if (auto* m = g_scene.findModifier(o->id, bevId)) {
                m->bevelWidth = 0.04f;
                m->bevelSegments = 2;
            }
            o->markDirty();
        }
    } else if (templateId == 2) {
        // Stylized Sculpt Bust Base (Symmetrical Mirror + Sub-D ready!)
        g_scene.objects.clear();
        uint32_t id = g_scene.addPrimitive(PrimitiveType::Cube, "Sculpt Head", {0.0f, 0.9f, 0.0f});
        if (auto* o = g_scene.findObject(id)) {
            for (auto& v : o->baseMesh.vertices) v.pos.x += 0.5f;
            o->baseMesh.smoothShading = true;
            g_scene.addModifier(id, ModifierType::Mirror);
            uint32_t sub = g_scene.addModifier(id, ModifierType::Subdivision);
            if (auto* m = g_scene.findModifier(id, sub)) m->subdivLevels = 2;
            o->markDirty();
        }
    } else if (templateId == 3) {
        // Low-Poly Terrain Island starter
        g_scene.objects.clear();
        uint32_t id = g_scene.addPrimitive(PrimitiveType::Plane, "Terrain Patch", {0.0f, 0.0f, 0.0f});
        if (auto* o = g_scene.findObject(id)) {
            o->baseMesh = makePlane(3.6f, 10);
            o->baseMesh.smoothShading = false;
            uint32_t disp = g_scene.addModifier(id, ModifierType::Displace);
            if (auto* m = g_scene.findModifier(id, disp)) {
                m->displaceStrength = 0.55f;
                m->displaceScale = 1.3f;
                m->displaceSeed = 7;
            }
            o->markDirty();
        }
    }
    g_history.clear();
    g_historyDiscarded = false;
    checkpoint("New Project");
    g_renderer.camera = gl::CameraState{};
    g_renderer.invalidateCache();
}

} // namespace

extern "C" {

// --- Lifecycle & Rendering ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeInitGL(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    ensureHistorySeeded();
    g_renderer.init();
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeResize(JNIEnv*, jobject, jint w, jint h) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.resize(w, h);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRender(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    bool animating = g_renderer.camera.stepAnimation(0.016f);
    g_renderer.render(g_scene);
    return animating ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeReleaseGL(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.release();
}

// --- Camera ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeOrbit(JNIEnv*, jobject, jfloat dx, jfloat dy) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.camera.orbit(dx * 0.008f, dy * 0.008f);
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativePan(JNIEnv*, jobject, jfloat dx, jfloat dy) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.camera.pan(dx, dy, static_cast<float>(g_renderer.height()));
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeZoom(JNIEnv*, jobject, jfloat scaleFactor) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.camera.zoom(scaleFactor);
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeFrameActive(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (auto* o = g_scene.activeObject()) {
        AABB box = g_scene.ensureEvaluated(o->id).bounds().transformed(g_scene.worldMatrix(o->id));
        g_renderer.camera.frameBounds(box);
    } else {
        g_renderer.camera.frameBounds(g_scene.sceneBounds());
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeFrameAll(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.camera.frameBounds(g_scene.sceneBounds());
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetViewPreset(JNIEnv*, jobject, jint preset) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.camera.setPreset(preset, true);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeToggleOrtho(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.camera.orthographic = !g_renderer.camera.orthographic;
    return g_renderer.camera.orthographic ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jfloatArray JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeGetCameraBasis(JNIEnv* env, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    Vec3 r = g_renderer.camera.right();
    Vec3 u = g_renderer.camera.up();
    Vec3 f = g_renderer.camera.forward();
    jfloat out[16] = {
        g_renderer.camera.yawRad,
        g_renderer.camera.pitchRad,
        g_renderer.camera.distance,
        g_renderer.camera.target.x,
        g_renderer.camera.target.y,
        g_renderer.camera.target.z,
        g_renderer.camera.orthographic ? 1.0f : 0.0f,
        r.x, r.y, r.z,
        u.x, u.y, u.z,
        f.x, f.y, f.z
    };
    jfloatArray arr = env->NewFloatArray(16);
    env->SetFloatArrayRegion(arr, 0, 16, out);
    return arr;
}

// --- Viewport Settings & Gizmo ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetShadingMode(JNIEnv*, jobject, jint mode) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.shadingMode = static_cast<gl::ShadingMode>(std::clamp<int>(mode, 0, 6));
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetViewportFlags(JNIEnv*, jobject, jboolean grid, jboolean wire, jboolean backfaces) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.showGrid = grid;
    g_renderer.showWireOverlay = wire;
    g_renderer.showBackfaces = backfaces;
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetAxisGuide(JNIEnv*, jobject, jint axis) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.activeAxisGuide = static_cast<AxisLock>(std::clamp<int>(axis, 0, 6));
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetActiveTool(JNIEnv*, jobject, jint tool) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.activeToolMode = tool;
    if (tool < 1 || tool > 3) g_renderer.hoveredGizmoHandle = GizmoHandle::None;
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetSnapConfig(JNIEnv*, jobject, jboolean enabled, jfloat gridStep, jfloat angleStep) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_snapConfig.enabled = enabled;
    g_snapConfig.gridStep = std::max(0.01f, gridStep);
    g_snapConfig.angleStepDeg = std::max(1.0f, angleStep);
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetPivotMode(JNIEnv*, jobject, jint mode) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_scene.pivotMode = static_cast<PivotMode>(std::clamp<int>(mode, 0, 3));
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetOrientationMode(JNIEnv*, jobject, jint mode) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_scene.transformOrientation = static_cast<TransformOrientation>(std::clamp<int>(mode, 0, 2));
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetLoupeState(
    JNIEnv*, jobject, jboolean active, jfloat touchX, jfloat touchY, jfloat centerX, jfloat centerY, jfloat sizePx
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.loupeActive = active;
    g_renderer.loupeTouchX = touchX;
    g_renderer.loupeTouchY = touchY;
    g_renderer.loupeCenterX = centerX;
    g_renderer.loupeCenterY = centerY;
    g_renderer.loupeSizePx = sizePx;
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativePickGizmoHandle(JNIEnv*, jobject, jfloat xPx, jfloat yPx) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_renderer.activeToolMode < 1 || g_renderer.activeToolMode > 3) {
        g_renderer.hoveredGizmoHandle = GizmoHandle::None;
        return 0;
    }
    const SceneObject* active = g_scene.activeObject();
    if (!active || !active->visible || active->locked) {
        g_renderer.hoveredGizmoHandle = GizmoHandle::None;
        return 0;
    }
    Vec3 pivot = g_scene.computeActivePivotWorld();
    Vec3 bx{1, 0, 0}, by{0, 1, 0}, bz{0, 0, 1};
    if (g_scene.transformOrientation == TransformOrientation::Local) {
        Mat4 w = g_scene.worldMatrix(active->id);
        bx = w.transformVector({1, 0, 0}).normalized({1, 0, 0});
        by = w.transformVector({0, 1, 0}).normalized({0, 1, 0});
        bz = w.transformVector({0, 0, 1}).normalized({0, 0, 1});
    }
    GizmoHandle h = pickGizmoHandle(
        pivot, bx, by, bz, g_renderer.gizmoWorldScale(pivot),
        g_renderer.activeToolMode, {xPx, yPx},
        static_cast<float>(g_renderer.width()), static_cast<float>(g_renderer.height()),
        g_renderer.viewProj(), 34.0f
    );
    g_renderer.hoveredGizmoHandle = h;
    return static_cast<jint>(h);
}

// --- Selection & Picking ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetSelectMode(JNIEnv*, jobject, jint mode) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    g_scene.selectMode = static_cast<SelectMode>(std::clamp<int>(mode, 0, 3));
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativePickAt(JNIEnv*, jobject, jfloat xPx, jfloat yPx, jint selectAction, jfloat radiusPx) {
    std::lock_guard<std::mutex> lk(g_mutex);
    bool allowOccluded = (g_renderer.shadingMode == gl::ShadingMode::XRay || g_renderer.shadingMode == gl::ShadingMode::Wireframe);
    SelectAction act = static_cast<SelectAction>(std::clamp<int>(selectAction, 0, 3));

    PickResult res = pickScene(
        g_scene, {xPx, yPx},
        static_cast<float>(g_renderer.width()), static_cast<float>(g_renderer.height()),
        g_renderer.viewProj(), g_scene.selectMode, radiusPx, allowOccluded
    );
    if (!res.hit) {
        if (act == SelectAction::Replace) {
            if (auto* o = g_scene.activeObject()) o->baseMesh.clearSelection();
        }
        return JNI_FALSE;
    }

    g_scene.activeObjectId = res.objectId;
    SceneObject* o = g_scene.findObject(res.objectId);
    if (!o) return JNI_FALSE;

    if (g_scene.selectMode == SelectMode::Object) return JNI_TRUE;

    if (act == SelectAction::Replace) o->baseMesh.clearSelection();
    auto computeNew = [&](bool cur) -> bool {
        if (act == SelectAction::Add) return true;
        if (act == SelectAction::Subtract) return false;
        if (act == SelectAction::Toggle) return !cur;
        return true;
    };

    if (res.elementType == SelectMode::Face && res.elementIndex < o->baseMesh.faces.size()) {
        o->baseMesh.faces[res.elementIndex].selected = computeNew(o->baseMesh.faces[res.elementIndex].selected);
        o->baseMesh.markGeometryDirty();
    } else if (res.elementType == SelectMode::Edge) {
        o->baseMesh.ensureTopology();
        if (res.elementIndex < o->baseMesh.edges().size()) {
            const auto& e = o->baseMesh.edges()[res.elementIndex];
            bool cur = o->baseMesh.isEdgeSelected(e.v0, e.v1);
            o->baseMesh.setEdgeSelected(e.v0, e.v1, computeNew(cur));
        }
    } else if (res.elementType == SelectMode::Vertex && res.elementIndex < o->baseMesh.vertices.size()) {
        o->baseMesh.vertices[res.elementIndex].selected = computeNew(o->baseMesh.vertices[res.elementIndex].selected);
        o->baseMesh.markGeometryDirty();
    }
    return JNI_TRUE;
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeBoxSelect(
    JNIEnv*, jobject, jfloat x0, jfloat y0, jfloat x1, jfloat y1, jint selectAction
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    SelectAction act = static_cast<SelectAction>(std::clamp<int>(selectAction, 0, 3));
    uint32_t cnt = pickBoxSelection(
        g_scene, {x0, y0}, {x1, y1},
        static_cast<float>(g_renderer.width()), static_cast<float>(g_renderer.height()),
        g_renderer.viewProj(), g_scene.selectMode, act, true
    );
    return static_cast<jint>(cnt);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSelectLoopAt(JNIEnv*, jobject, jfloat xPx, jfloat yPx, jboolean ring) {
    std::lock_guard<std::mutex> lk(g_mutex);
    bool allowOccluded = (g_renderer.shadingMode == gl::ShadingMode::XRay || g_renderer.shadingMode == gl::ShadingMode::Wireframe);
    PickResult res = pickScene(
        g_scene, {xPx, yPx},
        static_cast<float>(g_renderer.width()), static_cast<float>(g_renderer.height()),
        g_renderer.viewProj(), SelectMode::Edge, 44.0f, allowOccluded
    );
    if (!res.hit || res.elementType != SelectMode::Edge) return JNI_FALSE;
    auto* o = g_scene.findObject(res.objectId);
    if (!o) return JNI_FALSE;
    auto op = ring ? ops::selectEdgeRing(o->baseMesh, res.elementIndex, false)
                   : ops::selectEdgeLoop(o->baseMesh, res.elementIndex, false);
    return op.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSelectAll(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (auto* o = g_scene.activeObject()) o->baseMesh.selectAll(g_scene.selectMode);
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeClearSelection(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (auto* o = g_scene.activeObject()) o->baseMesh.clearSelection();
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeInvertSelection(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (auto* o = g_scene.activeObject()) o->baseMesh.invertSelection(g_scene.selectMode);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeGrowSelection(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    return ops::growSelection(o->baseMesh, g_scene.selectMode).ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeShrinkSelection(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    return ops::shrinkSelection(o->baseMesh, g_scene.selectMode).ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSelectCoplanar(JNIEnv*, jobject, jfloat angleTolDeg) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    return ops::selectCoplanarFaces(o->baseMesh, angleTolDeg).ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSelectBoundary(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    g_scene.selectMode = SelectMode::Edge;
    return ops::selectBoundaryEdges(o->baseMesh).ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSelectSharp(JNIEnv*, jobject, jfloat angleDeg) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    g_scene.selectMode = SelectMode::Edge;
    return ops::selectSharpEdges(o->baseMesh, angleDeg).ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSelectNonManifold(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    g_scene.selectMode = SelectMode::Edge;
    return ops::selectNonManifold(o->baseMesh).ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeConvertSelection(JNIEnv*, jobject, jint toMode) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    SelectMode target = static_cast<SelectMode>(std::clamp<int>(toMode, 0, 3));
    auto r = ops::convertSelection(o->baseMesh, g_scene.selectMode, target);
    g_scene.selectMode = target;
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

// --- Zero-Drift Interactive Modal Transform & Modeling Sessions ---

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeBeginSession(JNIEnv*, jobject, jint opType, jint axisLock) {
    std::lock_guard<std::mutex> lk(g_mutex);
    ModalOpType op = static_cast<ModalOpType>(std::clamp<int>(opType, 0, 8));
    AxisLock ax = static_cast<AxisLock>(std::clamp<int>(axisLock, 0, 6));
    return g_scene.beginSession(op, ax) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeUpdateScreenTransform(
    JNIEnv* env, jobject, jfloat totalScreenDx, jfloat totalScreenDy, jint axisOverride
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (!g_scene.session.active) return env->NewStringUTF("");

    if (axisOverride >= 0 && axisOverride <= 6) {
        g_scene.session.axisLock = static_cast<AxisLock>(axisOverride);
        g_renderer.activeAxisGuide = g_scene.session.axisLock;
    }

    // True camera-aligned screen-to-world delta projection!
    float wpp = g_renderer.camera.worldUnitsPerPixel(static_cast<float>(g_renderer.height()));
    Vec3 camRight = g_renderer.camera.right();
    Vec3 camUp = g_renderer.camera.up();
    Vec3 worldDelta = camRight * (totalScreenDx * wpp) + camUp * (-totalScreenDy * wpp);

    float totalAngleDeg = totalScreenDx * 0.42f;
    float totalScale = std::max(0.05f, 1.0f + totalScreenDx * 0.005f);

    g_scene.updateTransformSession(
        worldDelta, totalAngleDeg, totalScale,
        g_snapConfig.enabled, g_snapConfig.gridStep, g_snapConfig.angleStepDeg
    );

    char buf[64]{};
    if (g_scene.session.opType == ModalOpType::Rotate) {
        std::snprintf(buf, sizeof(buf), "%.1f°", g_scene.session.primaryValue);
    } else if (g_scene.session.opType == ModalOpType::Scale) {
        std::snprintf(buf, sizeof(buf), "%.2f×", g_scene.session.primaryValue);
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f m", g_scene.session.primaryValue);
    }
    return env->NewStringUTF(buf);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeUpdateModalOp(
    JNIEnv*, jobject, jfloat primaryVal, jfloat secondaryVal, jint intParam, jboolean flagParam, jint axisLock
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    AxisLock ax = static_cast<AxisLock>(std::clamp<int>(axisLock, 0, 6));
    return g_scene.updateModalOpSession(primaryVal, secondaryVal, intParam, flagParam, ax) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeCommitSession(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.hoveredGizmoHandle = GizmoHandle::None;
    std::string lbl = g_scene.commitSession();
    if (lbl.empty()) return JNI_FALSE;
    checkpoint(lbl);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeCancelSession(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.hoveredGizmoHandle = GizmoHandle::None;
    return g_scene.cancelSession() ? JNI_TRUE : JNI_FALSE;
}

// --- Undo / Redo ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeCommitHistory(JNIEnv* env, jobject, jstring label) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    checkpoint(jstrToStd(env, label));
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeUndo(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) g_scene.cancelSession();
    auto title = g_scene.name;
    bool ok = g_history.undo(g_scene);
    if (ok) {
        g_scene.name = title;
        ++g_revision;
        g_renderer.invalidateCache();
    }
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRedo(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) g_scene.cancelSession();
    auto title = g_scene.name;
    bool ok = g_history.redo(g_scene);
    if (ok) {
        g_scene.name = title;
        ++g_revision;
        g_renderer.invalidateCache();
    }
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeCanUndo(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    return g_history.canUndo() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeCanRedo(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    return g_history.canRedo() ? JNI_TRUE : JNI_FALSE;
}

// --- Scene & Objects ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeNewProject(JNIEnv* env, jobject, jstring name) {
    std::lock_guard<std::mutex> lk(g_mutex);
    buildSceneTemplate(0, jstrToStd(env, name));
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeNewTemplate(JNIEnv* env, jobject, jint templateId, jstring name) {
    std::lock_guard<std::mutex> lk(g_mutex);
    buildSceneTemplate(templateId, jstrToStd(env, name));
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRenameProject(JNIEnv* env, jobject, jstring name) {
    std::lock_guard<std::mutex> lk(g_mutex);
    std::string n = jstrToStd(env, name);
    if (!n.empty()) { g_scene.name = n; ++g_revision; }
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeAddPrimitive(JNIEnv*, jobject, jint type) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return 0;
    PrimitiveType pt = static_cast<PrimitiveType>(std::clamp<int>(type, 0, 10));
    Vec3 pos{0.0f, 0.5f, 0.0f};
    if (!g_scene.objects.empty()) {
        pos.x = static_cast<float>(g_scene.objects.size() % 4) * 1.25f;
    }
    uint32_t id = g_scene.addPrimitive(pt, "", pos);
    checkpoint("Add Primitive");
    return static_cast<jint>(id);
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSelectObject(JNIEnv*, jobject, jint id) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    if (g_scene.findObject(static_cast<uint32_t>(id))) {
        g_scene.activeObjectId = static_cast<uint32_t>(id);
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRenameObject(JNIEnv* env, jobject, jint id, jstring name) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    if (g_scene.renameObject(static_cast<uint32_t>(id), jstrToStd(env, name))) {
        checkpoint("Rename Object");
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetObjectFlags(JNIEnv*, jobject, jint id, jboolean visible, jboolean locked) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    if (auto* o = g_scene.findObject(static_cast<uint32_t>(id))) {
        if (o->visible == bool(visible) && o->locked == bool(locked)) return;
        o->visible = visible;
        o->locked = locked;
        checkpoint("Object visibility and lock");
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetObjectTransform(
    JNIEnv*, jobject, jint id,
    jfloat px, jfloat py, jfloat pz,
    jfloat rx, jfloat ry, jfloat rz,
    jfloat sx, jfloat sy, jfloat sz
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    if (g_scene.setObjectTransform(static_cast<uint32_t>(id), {px, py, pz}, {rx, ry, rz}, {sx, sy, sz})) {
        checkpoint("Edit Transform");
    }
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetParent(JNIEnv*, jobject, jint childId, jint parentId) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    bool ok = g_scene.setParent(static_cast<uint32_t>(childId), static_cast<uint32_t>(std::max(0, parentId)), true);
    if (ok) checkpoint("Set Parent");
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeDuplicateObject(JNIEnv*, jobject, jint id) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return 0;
    uint32_t copyId = g_scene.duplicateObject(static_cast<uint32_t>(id));
    if (copyId) checkpoint("Duplicate Object");
    return static_cast<jint>(copyId);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeDeleteObject(JNIEnv*, jobject, jint id) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    bool ok = g_scene.deleteObject(static_cast<uint32_t>(id));
    if (ok) checkpoint("Delete Object");
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeMergeObjects(JNIEnv*, jobject, jint primaryId, jint secondaryId) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    uint32_t res = g_scene.mergeObjects(static_cast<uint32_t>(primaryId), static_cast<uint32_t>(secondaryId));
    if (res) checkpoint("Merge Objects");
    return res ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeMergeWithNext(JNIEnv*, jobject, jint primaryId) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    uint32_t other = 0;
    for (const auto& o : g_scene.objects) {
        if (o.id != static_cast<uint32_t>(primaryId)) { other = o.id; break; }
    }
    if (!other) return JNI_FALSE;
    uint32_t res = g_scene.mergeObjects(static_cast<uint32_t>(primaryId), other);
    if (res) checkpoint("Merge Objects");
    return res ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSeparateSelection(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return 0;
    auto* o = g_scene.activeObject();
    if (!o) return 0;
    uint32_t id = g_scene.separateSelectedFaces(o->id);
    if (id) checkpoint("Separate Selection");
    return static_cast<jint>(id);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetOrigin(JNIEnv*, jobject, jint mode) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    bool ok = g_scene.setOrigin(o->id, static_cast<OriginMode>(std::clamp<int>(mode, 0, 3)));
    if (ok) checkpoint("Set Origin");
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeApplyTransforms(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    bool ok = g_scene.applyTransforms(o->id);
    if (ok) checkpoint("Freeze Transforms");
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRepairMesh(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return 0;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return 0;
    uint32_t fixed = o->baseMesh.repair();
    auto r = ops::recalculateNormalsOutside(o->baseMesh);
    g_scene.markObjectAndDependentsDirty(o->id);
    checkpoint("Repair Mesh");
    return static_cast<jint>(fixed + r.affectedCount);
}

// --- Direct & Pro Modeling Operations ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeTransformDelta(
    JNIEnv*, jobject, jint toolMode, jint axisLock, jfloat dx, jfloat dy, jfloat dz
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return;
    AxisLock axis = static_cast<AxisLock>(std::clamp<int>(axisLock, 0, 6));
    Vec3 d{dx, dy, dz};

    if (g_scene.selectMode == SelectMode::Object) {
        if (toolMode == 1) o->position += ops::applyAxisLock(d, axis);
        else if (toolMode == 2) {
            if (axis == AxisLock::X) o->rotationDeg.x += dx;
            else if (axis == AxisLock::Z) o->rotationDeg.z += dx;
            else o->rotationDeg.y += dx;
        } else if (toolMode == 3) {
            float f = std::max(0.05f, 1.0f + dx);
            if (axis == AxisLock::X) o->scale.x = std::max(0.05f, o->scale.x * f);
            else if (axis == AxisLock::Y) o->scale.y = std::max(0.05f, o->scale.y * f);
            else if (axis == AxisLock::Z) o->scale.z = std::max(0.05f, o->scale.z * f);
            else o->scale = {std::max(0.05f, o->scale.x * f), std::max(0.05f, o->scale.y * f), std::max(0.05f, o->scale.z * f)};
        }
        g_scene.markObjectAndDependentsDirty(o->id);
        return;
    }

    Vec3 pivot = o->baseMesh.selectionCentroid(g_scene.selectMode);
    if (toolMode == 1) ops::translateSelection(o->baseMesh, g_scene.selectMode, d, axis);
    else if (toolMode == 2) {
        Vec3 rotAxis = (axis == AxisLock::X) ? Vec3{1, 0, 0} : (axis == AxisLock::Z ? Vec3{0, 0, 1} : Vec3{0, 1, 0});
        ops::rotateSelection(o->baseMesh, g_scene.selectMode, pivot, rotAxis, dx * kDegToRad);
    } else if (toolMode == 3) {
        float f = std::max(0.1f, 1.0f + dx);
        ops::scaleSelection(o->baseMesh, g_scene.selectMode, pivot, {f, f, f}, axis);
    }
    g_scene.markObjectAndDependentsDirty(o->id);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeExtrude(JNIEnv*, jobject, jfloat distance, jint axisLock, jint extrudeMode) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    ops::OpResult r;
    if (g_scene.selectMode == SelectMode::Edge) {
        Vec3 dir = axisLock == 1 ? Vec3{distance, 0, 0} : (axisLock == 3 ? Vec3{0, 0, distance} : Vec3{0, distance, 0});
        r = ops::extrudeEdges(o->baseMesh, dir);
    } else if (g_scene.selectMode == SelectMode::Vertex) {
        Vec3 dir = axisLock == 1 ? Vec3{distance, 0, 0} : (axisLock == 3 ? Vec3{0, 0, distance} : Vec3{0, distance, 0});
        r = ops::extrudeVertices(o->baseMesh, dir);
    } else {
        r = ops::extrudeFaces(o->baseMesh, distance, static_cast<AxisLock>(std::clamp<int>(axisLock, 0, 6)),
                              static_cast<ops::ExtrudeMode>(std::clamp<int>(extrudeMode, 0, 2)));
    }
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Extrude"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeInset(JNIEnv*, jobject, jfloat thickness, jfloat depth, jboolean individual) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::insetFaces(o->baseMesh, thickness, depth, individual);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Inset"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeBevel(JNIEnv*, jobject, jfloat width, jint segments, jfloat profile) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    ops::OpResult r;
    if (g_scene.selectMode == SelectMode::Edge) r = ops::bevelEdges(o->baseMesh, width, segments, profile);
    else if (g_scene.selectMode == SelectMode::Vertex) r = ops::bevelVertices(o->baseMesh, width);
    else r = ops::bevelFaces(o->baseMesh, width, segments, profile);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Bevel"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeLoopCut(JNIEnv*, jobject, jfloat slide, jint cuts) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    o->baseMesh.ensureTopology();
    uint32_t edgeIdx = 0;
    if (!o->baseMesh.selectedEdges.empty()) {
        auto ek = *o->baseMesh.selectedEdges.begin();
        int idx = o->baseMesh.findEdgeIndex(ek.a, ek.b);
        if (idx >= 0) edgeIdx = static_cast<uint32_t>(idx);
    }
    auto r = ops::loopCut(o->baseMesh, edgeIdx, slide, cuts);
    if (r.ok) {
        g_scene.selectMode = SelectMode::Edge;
        g_scene.markObjectAndDependentsDirty(o->id);
        checkpoint("Loop Cut");
    }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSubdivide(JNIEnv*, jobject, jint levels, jboolean simple) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = simple ? ops::subdivideSimple(o->baseMesh, levels) : ops::subdivideCatmullClark(o->baseMesh, levels);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint(simple ? "Simple Subdivide" : "Catmull-Clark"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeBridgeEdges(JNIEnv*, jobject, jint segments) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::bridgeSelectedEdges(o->baseMesh, segments);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Bridge"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeFillSelection(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::fillSelection(o->baseMesh, g_scene.selectMode);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Fill Face"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativePokeFaces(JNIEnv*, jobject, jfloat offset) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::pokeFaces(o->baseMesh, offset);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Poke Faces"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeTriangulate(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::triangulateSelection(o->baseMesh);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Triangulate"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeQuadrangulate(JNIEnv*, jobject, jfloat maxAngleDeg) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::quadrangulateSelection(o->baseMesh, maxAngleDeg);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Tris to Quads"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeDissolveEdges(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::dissolveEdges(o->baseMesh);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Dissolve Edges"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeConnectVertices(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::connectVertices(o->baseMesh);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Connect Vertices"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeBisect(
    JNIEnv*, jobject, jint axis, jboolean clearInner, jboolean clearOuter, jboolean fillCap
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    Vec3 center = o->baseMesh.bounds().center();
    Vec3 normal{0, 1, 0};
    if (axis == 0) normal = {1, 0, 0};
    else if (axis == 2) normal = {0, 0, 1};
    auto r = ops::bisectMesh(o->baseMesh, center, normal, clearInner, clearOuter, fillCap);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Bisect Plane"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSmoothSelection(JNIEnv*, jobject, jint iterations, jfloat lambda) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::smoothSelection(o->baseMesh, g_scene.selectMode, iterations, lambda);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Smooth"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeFlattenSelection(JNIEnv*, jobject, jint axis) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::flattenSelection(o->baseMesh, g_scene.selectMode, static_cast<AxisLock>(std::clamp<int>(axis, 0, 6)));
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Flatten"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeMergeVertices(JNIEnv*, jobject, jfloat weldDist) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::mergeSelectedVertices(o->baseMesh, weldDist);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Merge Vertices"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSymmetrize(JNIEnv*, jobject, jint axis) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::symmetrizeMesh(o->baseMesh, axis, true);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Symmetrize"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeDeleteSelection(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    if (g_scene.selectMode == SelectMode::Object) {
        bool ok = g_scene.deleteObject(o->id);
        if (ok) checkpoint("Delete Object");
        return ok ? JNI_TRUE : JNI_FALSE;
    }
    auto r = ops::deleteSelection(o->baseMesh, g_scene.selectMode);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Delete"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeDuplicateFaces(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::duplicateSelectedFaces(o->baseMesh, {0.0f, 0.25f, 0.0f});
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Duplicate Faces"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeFlipNormals(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::flipNormals(o->baseMesh);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Flip Normals"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRecalculateNormals(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::recalculateNormalsOutside(o->baseMesh);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Recalc Normals"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetEdgeCrease(JNIEnv*, jobject, jfloat crease) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::setEdgeCreaseOnSelection(o->baseMesh, crease);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint("Edge Crease"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetEdgeSharp(JNIEnv*, jobject, jboolean sharp) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::setEdgeSharpOnSelection(o->baseMesh, sharp);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint(sharp ? "Mark Sharp" : "Clear Sharp"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetSmoothShading(JNIEnv*, jobject, jboolean smooth, jfloat autoSmoothAngleDeg) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    o->baseMesh.autoSmoothAngleDeg = std::clamp(autoSmoothAngleDeg, 0.0f, 180.0f);
    auto r = ops::setSmoothShading(o->baseMesh, smooth);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); checkpoint(smooth ? "Shade Smooth" : "Shade Flat"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeProjectUVs(JNIEnv*, jobject, jint projMode, jfloat scale) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    o->baseMesh.projectUVs(static_cast<UVProjection>(std::clamp<int>(projMode, 0, 3)), scale);
    g_scene.markObjectAndDependentsDirty(o->id);
    checkpoint("Auto UV Project");
    return JNI_TRUE;
}

// --- Non-Destructive Modifiers ---

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeAddModifier(JNIEnv*, jobject, jint type) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return 0;
    auto* o = g_scene.activeObject();
    if (!o) return 0;
    uint32_t id = g_scene.addModifier(o->id, static_cast<ModifierType>(std::clamp<int>(type, 0, 8)));
    if (id) checkpoint("Add Modifier");
    return static_cast<jint>(id);
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeToggleModifier(JNIEnv*, jobject, jint modId, jboolean enabled) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    if (auto* o = g_scene.activeObject()) {
        if (o->locked) return;
        if (auto* m = g_scene.findModifier(o->id, static_cast<uint32_t>(modId))) {
            if (m->enabled == bool(enabled)) return;
            m->enabled = enabled;
            checkpoint("Toggle Modifier");
            g_scene.markObjectAndDependentsDirty(o->id);
        }
    }
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeReorderModifier(JNIEnv*, jobject, jint modId, jint delta) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    auto* o = g_scene.activeObject();
    if (!o) return JNI_FALSE;
    bool ok = g_scene.reorderModifier(o->id, static_cast<uint32_t>(modId), delta);
    if (ok) checkpoint("Reorder Modifier");
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRemoveModifier(JNIEnv*, jobject, jint modId) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    if (auto* o = g_scene.activeObject()) {
        if (g_scene.removeModifier(o->id, static_cast<uint32_t>(modId))) {
            checkpoint("Remove Modifier");
        }
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeApplyModifier(JNIEnv*, jobject, jint modId) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    if (auto* o = g_scene.activeObject()) {
        if (g_scene.applyModifier(o->id, static_cast<uint32_t>(modId))) {
            checkpoint("Apply Modifier");
        }
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeUpdateModifierParams(
    JNIEnv*, jobject, jint modId,
    jint intA, jint intB,
    jfloat floatA, jfloat floatB, jfloat floatC,
    jboolean flagA, jboolean flagB, jboolean flagC
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return;
    auto* m = g_scene.findModifier(o->id, static_cast<uint32_t>(modId));
    if (!m) return;
    switch (m->type) {
        case ModifierType::Mirror:
            m->mirrorX = flagA; m->mirrorY = flagB; m->mirrorZ = flagC;
            m->mirrorBisect = (intA != 0);
            break;
        case ModifierType::Array:
            m->arrayCount = std::clamp<int>(intA, 1, 24);
            m->arrayOffset.x = floatA;
            m->arrayRotationDeg.y = floatB;
            m->arrayOffset.y = floatC;
            break;
        case ModifierType::Bevel:
            m->bevelWidth = std::clamp(floatA, 0.005f, 0.4f);
            m->bevelSegments = std::clamp<int>(intA, 1, 6);
            m->bevelProfile = std::clamp(floatB, 0.05f, 1.0f);
            m->bevelAngleDeg = std::clamp(floatC, 5.0f, 120.0f);
            break;
        case ModifierType::Boolean:
            if (!g_scene.validBooleanTarget(o->id, intB)) return;
            m->booleanOp = static_cast<BooleanOp>(std::clamp<int>(intA, 0, 2));
            m->booleanTargetObjectId = static_cast<uint32_t>(std::max(0, intB));
            break;
        case ModifierType::Subdivision:
            m->subdivLevels = std::clamp<int>(intA, 1, 3);
            break;
        case ModifierType::Solidify:
            m->solidifyThickness = std::clamp(floatA, 0.005f, 1.5f);
            m->solidifyOffset = std::clamp(floatB, -1.0f, 1.0f);
            m->solidifyRim = flagA;
            break;
        case ModifierType::Deform:
            m->deformMode = static_cast<DeformMode>(std::clamp<int>(intA, 0, 2));
            m->deformAxis = std::clamp<int>(intB, 0, 2);
            m->deformAngleDeg = std::clamp(floatA, -360.0f, 360.0f);
            m->deformFactor = std::clamp(floatB, -1.5f, 2.0f);
            break;
        case ModifierType::Wireframe:
            m->wireThickness = std::clamp(floatA, 0.005f, 0.30f);
            break;
        case ModifierType::Displace:
            m->displaceStrength = std::clamp(floatA, -1.5f, 1.5f);
            m->displaceScale = std::clamp(floatB, 0.2f, 12.0f);
            m->displaceSeed = std::clamp<int>(intA, 1, 999);
            break;
    }
    g_scene.markObjectAndDependentsDirty(o->id);
    checkpoint("Edit Modifier");
}

// --- Materials ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeAssignMaterial(JNIEnv*, jobject, jint materialIndex) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    auto* o = g_scene.activeObject();
    if (!o) return;
    uint32_t idx = static_cast<uint32_t>(std::clamp<int>(materialIndex, 0, std::max(0, static_cast<int>(g_scene.materials.size()) - 1)));
    ops::assignMaterialToSelectedFaces(o->baseMesh, idx);
    g_scene.markObjectAndDependentsDirty(o->id);
    checkpoint("Assign Material");
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeUpdateMaterial(
    JNIEnv*, jobject, jint matIdx, jfloat r, jfloat g, jfloat b, jfloat metallic, jfloat roughness
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return;
    if (matIdx < 0 || matIdx >= static_cast<int>(g_scene.materials.size())) return;
    auto& m = g_scene.materials[static_cast<size_t>(matIdx)];
    m.baseColor = {std::clamp(r, 0.0f, 1.0f), std::clamp(g, 0.0f, 1.0f), std::clamp(b, 0.0f, 1.0f), 1.0f};
    m.metallic = std::clamp(metallic, 0.0f, 1.0f);
    m.roughness = std::clamp(roughness, 0.04f, 1.0f);
    checkpoint("Edit Material");
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeAddMaterial(
    JNIEnv* env, jobject, jstring name, jfloat r, jfloat g, jfloat b, jfloat metallic, jfloat roughness
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return 0;
    uint32_t idx = g_scene.addMaterial(jstrToStd(env, name), {r, g, b, 1.0f}, metallic, roughness);
    checkpoint("Add Material");
    return static_cast<jint>(idx);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeDeleteMaterial(JNIEnv*, jobject, jint matIdx) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    bool ok = g_scene.deleteMaterial(static_cast<uint32_t>(std::max(0, matIdx)));
    if (ok) checkpoint("Delete Material");
    return ok ? JNI_TRUE : JNI_FALSE;
}

// --- Rich Snapshot for Compose UI ---

JNIEXPORT jstring JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeGetSceneSummary(JNIEnv* env, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    // Compact line-delimited protocol:
    // HEADER|name|activeObjId|selectMode|tris|verts|canUndo|canRedo|undoLbl|redoLbl|ortho|pivot|orient|selCount
    // DIAG|watertight|manifold|quads|ngons|boundaryEdges|area|volume
    // OBJ|id|name|visible|locked|faces|verts|modsCount|parentId|px|py|pz|rx|ry|rz|sx|sy|sz|smooth|autoSmoothDeg
    // MOD|id|type|enabled|intA|intB|floatA|floatB|floatC|flagA|flagB|flagC
    // MAT|idx|name|r|g|b|metallic|roughness
    std::ostringstream ss;
    ss.imbue(std::locale::classic());
    ss << std::setprecision(9);

    size_t selCount = 0;
    if (const auto* active = g_scene.activeObject()) {
        if (g_scene.selectMode == SelectMode::Vertex) selCount = active->baseMesh.selectedVertexCount();
        else if (g_scene.selectMode == SelectMode::Edge) selCount = active->baseMesh.selectedEdgeCount();
        else if (g_scene.selectMode == SelectMode::Face) selCount = active->baseMesh.selectedFaceCount();
        else selCount = 1;
    }

    ss << "HEADER|" << escapeField(g_scene.name) << "|" << g_scene.activeObjectId << "|"
       << static_cast<int>(g_scene.selectMode) << "|" << g_scene.totalTriangles() << "|"
       << g_scene.totalVertices() << "|" << (g_history.canUndo() ? 1 : 0) << "|"
       << (g_history.canRedo() ? 1 : 0) << "|" << escapeField(g_history.undoLabel()) << "|"
       << escapeField(g_history.redoLabel()) << "|" << (g_renderer.camera.orthographic ? 1 : 0) << "|"
       << static_cast<int>(g_scene.pivotMode) << "|" << static_cast<int>(g_scene.transformOrientation) << "|"
       << selCount << "|" << g_revision << "|" << g_historyDiscarded << "\n";

    if (const auto* active = g_scene.activeObject()) {
        Mesh worldMesh;
        const Mesh& evaluated = g_scene.ensureEvaluated(active->id);
        worldMesh.append(evaluated, g_scene.worldMatrix(active->id), 0);
        worldMesh.evaluationFailed = evaluated.evaluationFailed;
        MeshDiagnostics d = worldMesh.diagnose();
        ss << "DIAG|" << (d.watertight ? 1 : 0) << "|" << (d.manifold ? 1 : 0) << "|"
           << d.quadCount << "|" << d.ngonCount << "|" << d.boundaryEdgeCount << "|"
           << d.surfaceArea << "|" << std::fabs(d.signedVolume) << "\n";
    }

    for (const auto& o : g_scene.objects) {
        ss << "OBJ|" << o.id << "|" << escapeField(o.name) << "|" << (o.visible ? 1 : 0) << "|"
           << (o.locked ? 1 : 0) << "|" << o.baseMesh.faces.size() << "|" << o.baseMesh.vertices.size() << "|"
           << o.modifiers.size() << "|" << o.parentId << "|"
           << o.position.x << "|" << o.position.y << "|" << o.position.z << "|"
           << o.rotationDeg.x << "|" << o.rotationDeg.y << "|" << o.rotationDeg.z << "|"
           << o.scale.x << "|" << o.scale.y << "|" << o.scale.z << "|"
           << (o.baseMesh.smoothShading ? 1 : 0) << "|" << o.baseMesh.autoSmoothAngleDeg << "\n";
    }

    if (const auto* active = g_scene.activeObject()) {
        for (const auto& m : active->modifiers) {
            int intA = 0, intB = 0;
            float fA = 0, fB = 0, fC = 0;
            int bA = 0, bB = 0, bC = 0;
            switch (m.type) {
                case ModifierType::Mirror:
                    bA = m.mirrorX; bB = m.mirrorY; bC = m.mirrorZ; intA = m.mirrorBisect ? 1 : 0;
                    break;
                case ModifierType::Array:
                    intA = m.arrayCount; fA = m.arrayOffset.x; fB = m.arrayRotationDeg.y; fC = m.arrayOffset.y;
                    break;
                case ModifierType::Bevel:
                    intA = m.bevelSegments; fA = m.bevelWidth; fB = m.bevelProfile; fC = m.bevelAngleDeg;
                    break;
                case ModifierType::Boolean:
                    intA = static_cast<int>(m.booleanOp); intB = static_cast<int>(m.booleanTargetObjectId);
                    break;
                case ModifierType::Subdivision:
                    intA = m.subdivLevels;
                    break;
                case ModifierType::Solidify:
                    fA = m.solidifyThickness; fB = m.solidifyOffset; bA = m.solidifyRim ? 1 : 0;
                    break;
                case ModifierType::Deform:
                    intA = static_cast<int>(m.deformMode); intB = m.deformAxis; fA = m.deformAngleDeg; fB = m.deformFactor;
                    break;
                case ModifierType::Wireframe:
                    fA = m.wireThickness;
                    break;
                case ModifierType::Displace:
                    intA = m.displaceSeed; fA = m.displaceStrength; fB = m.displaceScale;
                    break;
            }
            ss << "MOD|" << m.id << "|" << static_cast<int>(m.type) << "|" << (m.enabled ? 1 : 0)
               << "|" << intA << "|" << intB << "|" << fA << "|" << fB << "|" << fC
               << "|" << bA << "|" << bB << "|" << bC << "\n";
        }
    }

    for (size_t i = 0; i < g_scene.materials.size(); ++i) {
        const auto& mat = g_scene.materials[i];
        ss << "MAT|" << i << "|" << escapeField(mat.name) << "|" << mat.baseColor.x << "|"
           << mat.baseColor.y << "|" << mat.baseColor.z << "|" << mat.metallic << "|" << mat.roughness << "\n";
    }
    return javaString(env, ss.str());
}

// --- File I/O ---

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSaveProject(JNIEnv* env, jobject, jstring path) {
    std::lock_guard<std::mutex> writing(g_fileMutex);
    const std::string p = jstrToStd(env, path);
    History history;
    std::vector<uint8_t> committed;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        committed = io::serializeScene(g_scene);
        history = g_history;
    }
    return io::saveDocument(committed, std::move(history), p) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeCopyDocument(
        JNIEnv* env, jobject, jstring source, jstring destination, jstring name) {
    std::lock_guard<std::mutex> writing(g_fileMutex);
    Scene doc;
    History history;
    if (!io::loadProject(jstrToStd(env, source), doc, &history)) return JNI_FALSE;
    doc.name = jstrToStd(env, name);
    return io::saveDocument(io::serializeScene(doc), std::move(history), jstrToStd(env, destination));
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeLoadProject(JNIEnv* env, jobject, jstring path) {
    std::lock_guard<std::mutex> writing(g_fileMutex);
    Scene loaded;
    History history;
    bool discarded = false;
    if (!io::loadProject(jstrToStd(env, path), loaded, &history, &discarded)) return JNI_FALSE;
    std::lock_guard<std::mutex> lk(g_mutex);
    g_scene = std::move(loaded);
    g_history = std::move(history);
    g_historyDiscarded = discarded;
    ++g_revision;
    g_renderer.camera = gl::CameraState{};
    g_renderer.invalidateCache();
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeExportGLB(JNIEnv* env, jobject, jstring path) {
    std::lock_guard<std::mutex> lk(g_mutex);
    return io::exportGLB(g_scene, jstrToStd(env, path)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeExportOBJ(JNIEnv* env, jobject, jstring path) {
    std::lock_guard<std::mutex> lk(g_mutex);
    return io::exportOBJ(g_scene, jstrToStd(env, path)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeExportSTL(JNIEnv* env, jobject, jstring path, jboolean binary) {
    std::lock_guard<std::mutex> lk(g_mutex);
    return io::exportSTL(g_scene, jstrToStd(env, path), binary) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeImportModel(JNIEnv* env, jobject, jstring path, jboolean append) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.session.active) return JNI_FALSE;
    Scene candidate = g_scene;
    bool ok = io::importModel(jstrToStd(env, path), candidate, append);
    if (ok) {
        g_scene = std::move(candidate);
        checkpoint("Import Model");
        g_renderer.invalidateCache();
        g_renderer.camera.frameBounds(g_scene.sceneBounds());
    }
    return ok ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
