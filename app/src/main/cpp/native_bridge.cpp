#include "renderer.hpp"
#include "thumbmesh/history.hpp"
#include "thumbmesh/io.hpp"
#include "thumbmesh/ops.hpp"
#include "thumbmesh/picking.hpp"
#include "thumbmesh/scene.hpp"

#include <jni.h>
#include <mutex>
#include <sstream>
#include <string>

using namespace tmesh;

namespace {

std::mutex g_mutex;
Scene g_scene;
History g_history(128);
gl::Renderer g_renderer;
SnapConfig g_snapConfig;

std::string jstrToStd(JNIEnv* env, jstring s) {
    if (!s) return "";
    const char* c = env->GetStringUTFChars(s, nullptr);
    std::string out(c ? c : "");
    if (c) env->ReleaseStringUTFChars(s, c);
    return out;
}

void ensureHistorySeeded() {
    if (g_history.count() == 0) {
        g_history.push(g_scene, "Initial");
    }
}

std::string escapeField(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '|' || c == '\n' || c == ';') out.push_back(' ');
        else out.push_back(c);
    }
    return out;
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

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRender(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.render(g_scene);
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
        AABB box = g_scene.ensureEvaluated(o->id).bounds();
        Mat4 w = g_scene.worldMatrix(o->id);
        AABB wBox;
        wBox.expand(w.transformPoint(box.min));
        wBox.expand(w.transformPoint(box.max));
        g_renderer.camera.frameBounds(wBox);
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetViewPreset(JNIEnv*, jobject, jint preset) {
    std::lock_guard<std::mutex> lk(g_mutex);
    // 0=Iso, 1=Front, 2=Right, 3=Top
    if (preset == 0) { g_renderer.camera.yawRad = 0.62f; g_renderer.camera.pitchRad = 0.42f; }
    else if (preset == 1) { g_renderer.camera.yawRad = 0.0f; g_renderer.camera.pitchRad = 0.02f; }
    else if (preset == 2) { g_renderer.camera.yawRad = 1.5708f; g_renderer.camera.pitchRad = 0.02f; }
    else if (preset == 3) { g_renderer.camera.yawRad = 0.0f; g_renderer.camera.pitchRad = 1.48f; }
}

JNIEXPORT jfloatArray JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeGetCameraBasis(JNIEnv* env, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    jfloat out[6] = {
        g_renderer.camera.yawRad,
        g_renderer.camera.pitchRad,
        g_renderer.camera.distance,
        g_renderer.camera.target.x,
        g_renderer.camera.target.y,
        g_renderer.camera.target.z
    };
    jfloatArray arr = env->NewFloatArray(6);
    env->SetFloatArrayRegion(arr, 0, 6, out);
    return arr;
}

// --- Viewport Settings ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetShadingMode(JNIEnv*, jobject, jint mode) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_renderer.shadingMode = static_cast<gl::ShadingMode>(std::clamp<int>(mode, 0, 3));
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
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetSnapConfig(JNIEnv*, jobject, jboolean enabled, jfloat gridStep, jfloat angleStep) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_snapConfig.enabled = enabled;
    g_snapConfig.gridStep = gridStep;
    g_snapConfig.angleStepDeg = angleStep;
}

// --- Selection & Picking ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetSelectMode(JNIEnv*, jobject, jint mode) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_scene.selectMode = static_cast<SelectMode>(std::clamp<int>(mode, 0, 3));
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativePickAt(JNIEnv*, jobject, jfloat xPx, jfloat yPx, jboolean additive, jfloat radiusPx) {
    std::lock_guard<std::mutex> lk(g_mutex);
    PickResult res = pickScene(
        g_scene,
        {xPx, yPx},
        static_cast<float>(g_renderer.width()),
        static_cast<float>(g_renderer.height()),
        g_renderer.viewProj(),
        g_scene.selectMode,
        radiusPx
    );
    if (!res.hit) {
        if (!additive) {
            if (auto* o = g_scene.activeObject()) o->baseMesh.clearSelection();
        }
        return JNI_FALSE;
    }

    g_scene.activeObjectId = res.objectId;
    SceneObject* o = g_scene.findObject(res.objectId);
    if (!o) return JNI_FALSE;

    if (g_scene.selectMode == SelectMode::Object) {
        return JNI_TRUE;
    }

    if (!additive) o->baseMesh.clearSelection();
    if (res.elementType == SelectMode::Face && res.elementIndex < o->baseMesh.faces.size()) {
        o->baseMesh.faces[res.elementIndex].selected = additive ? !o->baseMesh.faces[res.elementIndex].selected : true;
    } else if (res.elementType == SelectMode::Edge) {
        o->baseMesh.ensureTopology();
        if (res.elementIndex < o->baseMesh.edges().size()) {
            const auto& e = o->baseMesh.edges()[res.elementIndex];
            bool cur = o->baseMesh.isEdgeSelected(e.v0, e.v1);
            o->baseMesh.setEdgeSelected(e.v0, e.v1, additive ? !cur : true);
        }
    } else if (res.elementType == SelectMode::Vertex && res.elementIndex < o->baseMesh.vertices.size()) {
        o->baseMesh.vertices[res.elementIndex].selected = additive ? !o->baseMesh.vertices[res.elementIndex].selected : true;
    }
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSelectLoopAt(JNIEnv*, jobject, jfloat xPx, jfloat yPx, jboolean ring) {
    std::lock_guard<std::mutex> lk(g_mutex);
    PickResult res = pickScene(
        g_scene, {xPx, yPx},
        static_cast<float>(g_renderer.width()),
        static_cast<float>(g_renderer.height()),
        g_renderer.viewProj(),
        SelectMode::Edge, 44.0f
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
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeInvertSelection(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (auto* o = g_scene.activeObject()) o->baseMesh.invertSelection(g_scene.selectMode);
}

// --- Undo / Redo ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeCommitHistory(JNIEnv* env, jobject, jstring label) {
    std::lock_guard<std::mutex> lk(g_mutex);
    g_history.push(g_scene, jstrToStd(env, label));
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeUndo(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    return g_history.undo(g_scene) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRedo(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    return g_history.redo(g_scene) ? JNI_TRUE : JNI_FALSE;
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
    g_scene.resetWithDefaultCube();
    g_scene.name = jstrToStd(env, name);
    g_history.clear();
    g_history.push(g_scene, "New Project");
    g_renderer.camera = gl::CameraState{};
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeAddPrimitive(JNIEnv*, jobject, jint type) {
    std::lock_guard<std::mutex> lk(g_mutex);
    PrimitiveType pt = static_cast<PrimitiveType>(std::clamp<int>(type, 0, 6));
    // Place slightly offset if another object exists at origin
    Vec3 pos{0.0f, 0.5f, 0.0f};
    if (!g_scene.objects.empty()) {
        pos.x = static_cast<float>(g_scene.objects.size() % 4) * 1.15f;
    }
    uint32_t id = g_scene.addPrimitive(pt, "", pos);
    g_history.push(g_scene, "Add Primitive");
    return static_cast<jint>(id);
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSelectObject(JNIEnv*, jobject, jint id) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_scene.findObject(static_cast<uint32_t>(id))) {
        g_scene.activeObjectId = static_cast<uint32_t>(id);
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSetObjectFlags(JNIEnv*, jobject, jint id, jboolean visible, jboolean locked) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (auto* o = g_scene.findObject(static_cast<uint32_t>(id))) {
        o->visible = visible;
        o->locked = locked;
    }
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeDuplicateObject(JNIEnv*, jobject, jint id) {
    std::lock_guard<std::mutex> lk(g_mutex);
    uint32_t copyId = g_scene.duplicateObject(static_cast<uint32_t>(id));
    if (copyId) g_history.push(g_scene, "Duplicate Object");
    return static_cast<jint>(copyId);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeDeleteObject(JNIEnv*, jobject, jint id) {
    std::lock_guard<std::mutex> lk(g_mutex);
    bool ok = g_scene.deleteObject(static_cast<uint32_t>(id));
    if (ok) g_history.push(g_scene, "Delete Object");
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeMergeWithNext(JNIEnv*, jobject, jint primaryId) {
    std::lock_guard<std::mutex> lk(g_mutex);
    uint32_t other = 0;
    for (const auto& o : g_scene.objects) {
        if (o.id != static_cast<uint32_t>(primaryId)) { other = o.id; break; }
    }
    if (!other) return JNI_FALSE;
    uint32_t res = g_scene.mergeObjects(static_cast<uint32_t>(primaryId), other);
    if (res) g_history.push(g_scene, "Merge Objects");
    return res ? JNI_TRUE : JNI_FALSE;
}

// --- Transform & Modeling Operations ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeTransformDelta(
    JNIEnv*, jobject, jint toolMode, jint axisLock, jfloat dx, jfloat dy, jfloat dz
) {
    // toolMode: 1=Move, 2=Rotate (deg in dx), 3=Scale (factor delta)
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return;
    AxisLock axis = static_cast<AxisLock>(std::clamp<int>(axisLock, 0, 6));
    Vec3 d{dx, dy, dz};

    if (g_scene.selectMode == SelectMode::Object) {
        if (toolMode == 1) {
            o->position += ops::applyAxisLock(d, axis);
        } else if (toolMode == 2) {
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
    if (toolMode == 1) {
        ops::translateSelection(o->baseMesh, g_scene.selectMode, d, axis);
    } else if (toolMode == 2) {
        Vec3 rotAxis = (axis == AxisLock::X) ? Vec3{1, 0, 0} : (axis == AxisLock::Z ? Vec3{0, 0, 1} : Vec3{0, 1, 0});
        ops::rotateSelection(o->baseMesh, g_scene.selectMode, pivot, rotAxis, dx * kDegToRad);
    } else if (toolMode == 3) {
        float f = std::max(0.1f, 1.0f + dx);
        ops::scaleSelection(o->baseMesh, g_scene.selectMode, pivot, {f, f, f}, axis);
    }
    g_scene.markObjectAndDependentsDirty(o->id);
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeExtrude(JNIEnv*, jobject, jfloat distance, jint axisLock) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    ops::OpResult r;
    if (g_scene.selectMode == SelectMode::Edge) {
        Vec3 dir = axisLock == 1 ? Vec3{distance, 0, 0} : (axisLock == 3 ? Vec3{0, 0, distance} : Vec3{0, distance, 0});
        r = ops::extrudeEdges(o->baseMesh, dir);
    } else {
        r = ops::extrudeFaces(o->baseMesh, distance, static_cast<AxisLock>(axisLock));
    }
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); g_history.push(g_scene, "Extrude"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeInset(JNIEnv*, jobject, jfloat thickness) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::insetFaces(o->baseMesh, thickness);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); g_history.push(g_scene, "Inset"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeBevel(JNIEnv*, jobject, jfloat width, jint segments) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    ops::OpResult r = (g_scene.selectMode == SelectMode::Edge)
        ? ops::bevelEdges(o->baseMesh, width, segments)
        : ops::bevelFaces(o->baseMesh, width, segments);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); g_history.push(g_scene, "Bevel"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeLoopCut(JNIEnv*, jobject, jfloat slide) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    o->baseMesh.ensureTopology();
    uint32_t edgeIdx = 0;
    if (!o->baseMesh.selectedEdges.empty()) {
        auto ek = *o->baseMesh.selectedEdges.begin();
        int idx = o->baseMesh.findEdgeIndex(ek.a, ek.b);
        if (idx >= 0) edgeIdx = static_cast<uint32_t>(idx);
    }
    auto r = ops::loopCut(o->baseMesh, edgeIdx, slide);
    if (r.ok) {
        g_scene.selectMode = SelectMode::Edge;
        g_scene.markObjectAndDependentsDirty(o->id);
        g_history.push(g_scene, "Loop Cut");
    }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSubdivide(JNIEnv*, jobject, jint levels) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::subdivideCatmullClark(o->baseMesh, levels);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); g_history.push(g_scene, "Subdivide"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeBridgeEdges(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::bridgeSelectedEdges(o->baseMesh);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); g_history.push(g_scene, "Bridge"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeMergeVertices(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::mergeSelectedVertices(o->baseMesh, -1.0f);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); g_history.push(g_scene, "Merge Vertices"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeDeleteSelection(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    if (g_scene.selectMode == SelectMode::Object) {
        bool ok = g_scene.deleteObject(o->id);
        if (ok) g_history.push(g_scene, "Delete Object");
        return ok ? JNI_TRUE : JNI_FALSE;
    }
    auto r = ops::deleteSelection(o->baseMesh, g_scene.selectMode);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); g_history.push(g_scene, "Delete"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeFlipNormals(JNIEnv*, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o || o->locked) return JNI_FALSE;
    auto r = ops::flipNormals(o->baseMesh);
    if (r.ok) { g_scene.markObjectAndDependentsDirty(o->id); g_history.push(g_scene, "Flip Normals"); }
    return r.ok ? JNI_TRUE : JNI_FALSE;
}

// --- Non-Destructive Modifiers ---

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeAddModifier(JNIEnv*, jobject, jint type) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return 0;
    uint32_t id = g_scene.addModifier(o->id, static_cast<ModifierType>(std::clamp<int>(type, 0, 4)));
    if (id) g_history.push(g_scene, "Add Modifier");
    return static_cast<jint>(id);
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeToggleModifier(JNIEnv*, jobject, jint modId, jboolean enabled) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (auto* o = g_scene.activeObject()) {
        if (auto* m = g_scene.findModifier(o->id, static_cast<uint32_t>(modId))) {
            m->enabled = enabled;
            g_scene.markObjectAndDependentsDirty(o->id);
        }
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeRemoveModifier(JNIEnv*, jobject, jint modId) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (auto* o = g_scene.activeObject()) {
        if (g_scene.removeModifier(o->id, static_cast<uint32_t>(modId))) {
            g_history.push(g_scene, "Remove Modifier");
        }
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeApplyModifier(JNIEnv*, jobject, jint modId) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (auto* o = g_scene.activeObject()) {
        if (g_scene.applyModifier(o->id, static_cast<uint32_t>(modId))) {
            g_history.push(g_scene, "Apply Modifier");
        }
    }
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeUpdateModifierParams(
    JNIEnv*, jobject, jint modId, jint intA, jint intB, jfloat floatA, jfloat floatB, jboolean flagA, jboolean flagB, jboolean flagC
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return;
    auto* m = g_scene.findModifier(o->id, static_cast<uint32_t>(modId));
    if (!m) return;
    switch (m->type) {
        case ModifierType::Mirror:
            m->mirrorX = flagA; m->mirrorY = flagB; m->mirrorZ = flagC;
            break;
        case ModifierType::Array:
            m->arrayCount = std::clamp<int>(intA, 1, 24);
            m->arrayOffset.x = floatA;
            m->arrayRotationDeg.y = floatB;
            break;
        case ModifierType::Bevel:
            m->bevelWidth = std::clamp(floatA, 0.01f, 0.4f);
            m->bevelSegments = std::clamp<int>(intA, 1, 6);
            break;
        case ModifierType::Boolean:
            m->booleanOp = static_cast<BooleanOp>(std::clamp<int>(intA, 0, 2));
            m->booleanTargetObjectId = static_cast<uint32_t>(std::max(0, intB));
            break;
        case ModifierType::Subdivision:
            m->subdivLevels = std::clamp<int>(intA, 1, 3);
            break;
    }
    g_scene.markObjectAndDependentsDirty(o->id);
}

// --- Materials ---

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeAssignMaterial(JNIEnv*, jobject, jint materialIndex) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto* o = g_scene.activeObject();
    if (!o) return;
    uint32_t idx = static_cast<uint32_t>(std::clamp<int>(materialIndex, 0, std::max(0, static_cast<int>(g_scene.materials.size()) - 1)));
    ops::assignMaterialToSelectedFaces(o->baseMesh, idx);
    g_scene.markObjectAndDependentsDirty(o->id);
    g_history.push(g_scene, "Assign Material");
}

JNIEXPORT void JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeUpdateMaterial(
    JNIEnv*, jobject, jint matIdx, jfloat r, jfloat g, jfloat b, jfloat metallic, jfloat roughness
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (matIdx < 0 || matIdx >= static_cast<int>(g_scene.materials.size())) return;
    auto& m = g_scene.materials[matIdx];
    m.baseColor = {r, g, b, 1.0f};
    m.metallic = std::clamp(metallic, 0.0f, 1.0f);
    m.roughness = std::clamp(roughness, 0.05f, 1.0f);
}

JNIEXPORT jint JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeAddMaterial(
    JNIEnv* env, jobject, jstring name, jfloat r, jfloat g, jfloat b, jfloat metallic, jfloat roughness
) {
    std::lock_guard<std::mutex> lk(g_mutex);
    uint32_t idx = g_scene.addMaterial(jstrToStd(env, name), {r, g, b, 1.0f}, metallic, roughness);
    return static_cast<jint>(idx);
}

// --- Snapshots for Compose UI ---

JNIEXPORT jstring JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeGetSceneSummary(JNIEnv* env, jobject) {
    std::lock_guard<std::mutex> lk(g_mutex);
    // Compact line-delimited format:
    // HEADER|name|activeObjId|selectMode|tris|verts|canUndo|canRedo
    // OBJ|id|name|visible|locked|faces|verts|modsCount
    // MOD|id|type|enabled|intA|intB|floatA|floatB|flagA|flagB|flagC
    // MAT|idx|name|r|g|b|metallic|roughness
    std::ostringstream ss;
    ss << "HEADER|" << escapeField(g_scene.name) << "|" << g_scene.activeObjectId << "|"
       << static_cast<int>(g_scene.selectMode) << "|" << g_scene.totalTriangles() << "|"
       << g_scene.totalVertices() << "|" << (g_history.canUndo() ? 1 : 0) << "|"
       << (g_history.canRedo() ? 1 : 0) << "\n";

    for (const auto& o : g_scene.objects) {
        ss << "OBJ|" << o.id << "|" << escapeField(o.name) << "|" << (o.visible ? 1 : 0) << "|"
           << (o.locked ? 1 : 0) << "|" << o.baseMesh.faces.size() << "|" << o.baseMesh.vertices.size()
           << "|" << o.modifiers.size() << "\n";
    }
    if (const auto* active = g_scene.activeObject()) {
        for (const auto& m : active->modifiers) {
            int intA = 0, intB = 0; float fA = 0, fB = 0; int bA = 0, bB = 0, bC = 0;
            switch (m.type) {
                case ModifierType::Mirror: bA = m.mirrorX; bB = m.mirrorY; bC = m.mirrorZ; break;
                case ModifierType::Array: intA = m.arrayCount; fA = m.arrayOffset.x; fB = m.arrayRotationDeg.y; break;
                case ModifierType::Bevel: intA = m.bevelSegments; fA = m.bevelWidth; break;
                case ModifierType::Boolean: intA = static_cast<int>(m.booleanOp); intB = static_cast<int>(m.booleanTargetObjectId); break;
                case ModifierType::Subdivision: intA = m.subdivLevels; break;
            }
            ss << "MOD|" << m.id << "|" << static_cast<int>(m.type) << "|" << (m.enabled ? 1 : 0)
               << "|" << intA << "|" << intB << "|" << fA << "|" << fB
               << "|" << bA << "|" << bB << "|" << bC << "\n";
        }
    }
    for (size_t i = 0; i < g_scene.materials.size(); ++i) {
        const auto& mat = g_scene.materials[i];
        ss << "MAT|" << i << "|" << escapeField(mat.name) << "|" << mat.baseColor.x << "|"
           << mat.baseColor.y << "|" << mat.baseColor.z << "|" << mat.metallic << "|" << mat.roughness << "\n";
    }
    return env->NewStringUTF(ss.str().c_str());
}

// --- File I/O ---

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeSaveProject(JNIEnv* env, jobject, jstring path) {
    std::lock_guard<std::mutex> lk(g_mutex);
    std::string p = jstrToStd(env, path);
    bool ok = io::saveProject(g_scene, p);
    if (ok) g_history.saveToFile(p + ".hist");
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeLoadProject(JNIEnv* env, jobject, jstring path) {
    std::lock_guard<std::mutex> lk(g_mutex);
    std::string p = jstrToStd(env, path);
    Scene loaded;
    if (!io::loadProject(p, loaded)) return JNI_FALSE;
    g_scene = std::move(loaded);
    if (!g_history.loadFromFile(p + ".hist")) {
        g_history.clear();
        g_history.push(g_scene, "Opened");
    }
    g_renderer.camera = gl::CameraState{};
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
Java_com_sazeri_thumbmesh_core_NativeEngine_nativeImportModel(JNIEnv* env, jobject, jstring path, jboolean append) {
    std::lock_guard<std::mutex> lk(g_mutex);
    std::string p = jstrToStd(env, path);
    std::string lower = p;
    for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    bool ok = false;
    if (lower.ends_with(".obj")) ok = io::importOBJ(p, g_scene, append);
    else ok = io::importGLTFOrGLB(p, g_scene, append);
    if (ok) g_history.push(g_scene, "Import Model");
    return ok ? JNI_TRUE : JNI_FALSE;
}

} // extern "C"
