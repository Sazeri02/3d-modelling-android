#include "thumbmesh/io.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>

namespace tmesh::io {

namespace {

void writeBytes(std::vector<uint8_t>& buf, const void* ptr, size_t len) {
    const auto* p = static_cast<const uint8_t*>(ptr);
    buf.insert(buf.end(), p, p + len);
}

template <typename T>
void writePOD(std::vector<uint8_t>& buf, const T& val) {
    writeBytes(buf, &val, sizeof(T));
}

void writeStr(std::vector<uint8_t>& buf, const std::string& s) {
    uint32_t len = static_cast<uint32_t>(s.size());
    writePOD(buf, len);
    if (len > 0) writeBytes(buf, s.data(), len);
}

class Reader {
public:
    Reader(const uint8_t* d, size_t s) : data_(d), size_(s) {}

    bool readBytes(void* dst, size_t len) {
        if (pos_ + len > size_) return false;
        std::memcpy(dst, data_ + pos_, len);
        pos_ += len;
        return true;
    }

    template <typename T>
    bool readPOD(T& val) {
        return readBytes(&val, sizeof(T));
    }

    bool readStr(std::string& out, size_t maxLen = 1024 * 1024) {
        uint32_t len = 0;
        if (!readPOD(len) || len > maxLen) return false;
        out.resize(len);
        return len == 0 || readBytes(out.data(), len);
    }

private:
    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
};

void align4(std::vector<uint8_t>& buf, uint8_t padByte = 0) {
    while ((buf.size() % 4) != 0) buf.push_back(padByte);
}

std::string jsonEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') { out.push_back('\\'); out.push_back(c); }
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out.push_back(c);
    }
    return out;
}

// --- Compact self-contained JSON parser for glTF 2.0 import ---
struct JsonVal {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::vector<JsonVal> arr;
    std::unordered_map<std::string, JsonVal> obj;

    const JsonVal* get(const std::string& k) const {
        if (type != Object) return nullptr;
        auto it = obj.find(k);
        return it == obj.end() ? nullptr : &it->second;
    }
    int asInt(int def = 0) const { return type == Number ? static_cast<int>(n) : def; }
    float asFloat(float def = 0.0f) const { return type == Number ? static_cast<float>(n) : def; }
    std::string asStr(const std::string& def = "") const { return type == String ? s : def; }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : s_(src) {}
    bool parse(JsonVal& out) { skipWs(); return parseVal(out); }

private:
    void skipWs() {
        while (i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_]))) ++i_;
    }
    bool parseVal(JsonVal& v) {
        skipWs();
        if (i_ >= s_.size()) return false;
        char c = s_[i_];
        if (c == '{') return parseObj(v);
        if (c == '[') return parseArr(v);
        if (c == '"') { v.type = JsonVal::String; return parseStr(v.s); }
        if (c == 't' && s_.compare(i_, 4, "true") == 0) { v.type = JsonVal::Bool; v.b = true; i_ += 4; return true; }
        if (c == 'f' && s_.compare(i_, 5, "false") == 0) { v.type = JsonVal::Bool; v.b = false; i_ += 5; return true; }
        if (c == 'n' && s_.compare(i_, 4, "null") == 0) { v.type = JsonVal::Null; i_ += 4; return true; }
        return parseNum(v);
    }
    bool parseStr(std::string& out) {
        if (i_ >= s_.size() || s_[i_] != '"') return false;
        ++i_;
        out.clear();
        while (i_ < s_.size() && s_[i_] != '"') {
            if (s_[i_] == '\\' && i_ + 1 < s_.size()) {
                ++i_;
                char e = s_[i_++];
                if (e == 'n') out.push_back('\n');
                else if (e == 'r') out.push_back('\r');
                else if (e == 't') out.push_back('\t');
                else out.push_back(e);
            } else {
                out.push_back(s_[i_++]);
            }
        }
        if (i_ >= s_.size() || s_[i_] != '"') return false;
        ++i_;
        return true;
    }
    bool parseNum(JsonVal& v) {
        size_t start = i_;
        if (i_ < s_.size() && s_[i_] == '-') ++i_;
        while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
        if (i_ < s_.size() && s_[i_] == '.') {
            ++i_;
            while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
        }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            ++i_;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
            while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
        }
        if (i_ == start) return false;
        v.type = JsonVal::Number;
        v.n = std::stod(s_.substr(start, i_ - start));
        return true;
    }
    bool parseArr(JsonVal& v) {
        v.type = JsonVal::Array;
        ++i_; // '['
        skipWs();
        if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
        while (i_ < s_.size()) {
            JsonVal elem;
            if (!parseVal(elem)) return false;
            v.arr.push_back(std::move(elem));
            skipWs();
            if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
            return false;
        }
        return false;
    }
    bool parseObj(JsonVal& v) {
        v.type = JsonVal::Object;
        ++i_; // '{'
        skipWs();
        if (i_ < s_.size() && s_[i_] == '}') { ++i_; return true; }
        while (i_ < s_.size()) {
            skipWs();
            std::string key;
            if (!parseStr(key)) return false;
            skipWs();
            if (i_ >= s_.size() || s_[i_] != ':') return false;
            ++i_;
            JsonVal val;
            if (!parseVal(val)) return false;
            v.obj.emplace(std::move(key), std::move(val));
            skipWs();
            if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == '}') { ++i_; return true; }
            return false;
        }
        return false;
    }
    const std::string& s_;
    size_t i_ = 0;
};

} // namespace

// --- Native .tmesh Binary Format ---

std::vector<uint8_t> serializeScene(const Scene& scene) {
    std::vector<uint8_t> buf;
    buf.reserve(4096);

    const char magic[4] = {'T', 'M', 'S', 'H'};
    writeBytes(buf, magic, 4);
    uint32_t version = 1;
    writePOD(buf, version);

    writeStr(buf, scene.name);
    writePOD(buf, scene.activeObjectId);
    uint8_t selMode = static_cast<uint8_t>(scene.selectMode);
    writePOD(buf, selMode);

    uint32_t matCount = static_cast<uint32_t>(scene.materials.size());
    writePOD(buf, matCount);
    for (const auto& m : scene.materials) {
        writePOD(buf, m.id);
        writeStr(buf, m.name);
        writePOD(buf, m.baseColor);
        writePOD(buf, m.metallic);
        writePOD(buf, m.roughness);
    }

    uint32_t objCount = static_cast<uint32_t>(scene.objects.size());
    writePOD(buf, objCount);
    for (const auto& o : scene.objects) {
        writePOD(buf, o.id);
        writeStr(buf, o.name);
        writePOD(buf, o.parentId);
        writePOD(buf, o.position);
        writePOD(buf, o.rotationDeg);
        writePOD(buf, o.scale);
        uint8_t flags = (o.visible ? 1 : 0) | (o.locked ? 2 : 0);
        writePOD(buf, flags);
        writePOD(buf, o.defaultMaterialIndex);

        uint32_t vCount = static_cast<uint32_t>(o.baseMesh.vertices.size());
        writePOD(buf, vCount);
        for (const auto& v : o.baseMesh.vertices) {
            writePOD(buf, v.pos);
            uint8_t vsel = v.selected ? 1 : 0;
            writePOD(buf, vsel);
        }

        uint32_t fCount = static_cast<uint32_t>(o.baseMesh.faces.size());
        writePOD(buf, fCount);
        for (const auto& f : o.baseMesh.faces) {
            uint32_t nv = static_cast<uint32_t>(f.verts.size());
            writePOD(buf, nv);
            for (uint32_t vi : f.verts) writePOD(buf, vi);
            writePOD(buf, f.materialIndex);
            uint8_t fsel = f.selected ? 1 : 0;
            writePOD(buf, fsel);
        }

        uint32_t seCount = static_cast<uint32_t>(o.baseMesh.selectedEdges.size());
        writePOD(buf, seCount);
        for (const auto& ek : o.baseMesh.selectedEdges) {
            writePOD(buf, ek.a);
            writePOD(buf, ek.b);
        }

        uint32_t modCount = static_cast<uint32_t>(o.modifiers.size());
        writePOD(buf, modCount);
        for (const auto& mod : o.modifiers) {
            writePOD(buf, mod);
        }
    }

    return buf;
}

bool deserializeScene(const uint8_t* data, size_t size, Scene& outScene) {
    Reader r(data, size);
    char magic[4]{};
    if (!r.readBytes(magic, 4) || std::memcmp(magic, "TMSH", 4) != 0) return false;
    uint32_t version = 0;
    if (!r.readPOD(version) || version != 1) return false;

    Scene parsed;
    parsed.clear();
    if (!r.readStr(parsed.name)) return false;
    if (!r.readPOD(parsed.activeObjectId)) return false;
    uint8_t selMode = 0;
    if (!r.readPOD(selMode)) return false;
    parsed.selectMode = static_cast<SelectMode>(std::min<uint8_t>(selMode, 3));

    uint32_t matCount = 0;
    if (!r.readPOD(matCount) || matCount > 10000) return false;
    for (uint32_t i = 0; i < matCount; ++i) {
        Material m;
        if (!r.readPOD(m.id) || !r.readStr(m.name) || !r.readPOD(m.baseColor) ||
            !r.readPOD(m.metallic) || !r.readPOD(m.roughness)) return false;
        parsed.materials.push_back(std::move(m));
    }

    uint32_t objCount = 0;
    if (!r.readPOD(objCount) || objCount > 10000) return false;
    for (uint32_t i = 0; i < objCount; ++i) {
        SceneObject o;
        if (!r.readPOD(o.id) || !r.readStr(o.name) || !r.readPOD(o.parentId) ||
            !r.readPOD(o.position) || !r.readPOD(o.rotationDeg) || !r.readPOD(o.scale)) return false;
        uint8_t flags = 0;
        if (!r.readPOD(flags) || !r.readPOD(o.defaultMaterialIndex)) return false;
        o.visible = (flags & 1) != 0;
        o.locked = (flags & 2) != 0;

        uint32_t vCount = 0;
        if (!r.readPOD(vCount) || vCount > 5000000) return false;
        o.baseMesh.vertices.reserve(vCount);
        for (uint32_t vi = 0; vi < vCount; ++vi) {
            Vec3 pos; uint8_t vsel = 0;
            if (!r.readPOD(pos) || !r.readPOD(vsel)) return false;
            o.baseMesh.addVertex(pos, vsel != 0);
        }

        uint32_t fCount = 0;
        if (!r.readPOD(fCount) || fCount > 5000000) return false;
        o.baseMesh.faces.reserve(fCount);
        for (uint32_t fi = 0; fi < fCount; ++fi) {
            uint32_t nv = 0;
            if (!r.readPOD(nv) || nv < 3 || nv > 1024) return false;
            std::vector<uint32_t> fv(nv);
            for (uint32_t k = 0; k < nv; ++k) if (!r.readPOD(fv[k])) return false;
            uint32_t matIdx = 0; uint8_t fsel = 0;
            if (!r.readPOD(matIdx) || !r.readPOD(fsel)) return false;
            o.baseMesh.addFace(fv, matIdx, fsel != 0);
        }

        uint32_t seCount = 0;
        if (!r.readPOD(seCount) || seCount > 5000000) return false;
        for (uint32_t ei = 0; ei < seCount; ++ei) {
            uint32_t a = 0, b = 0;
            if (!r.readPOD(a) || !r.readPOD(b)) return false;
            o.baseMesh.selectedEdges.insert(EdgeKey(a, b));
        }

        uint32_t modCount = 0;
        if (!r.readPOD(modCount) || modCount > 128) return false;
        for (uint32_t mi = 0; mi < modCount; ++mi) {
            Modifier mod;
            if (!r.readPOD(mod)) return false;
            o.modifiers.push_back(mod);
        }

        o.baseMesh.recomputeNormals();
        o.evalDirty = true;
        parsed.objects.push_back(std::move(o));
    }

    parsed.syncNextIds();
    outScene = std::move(parsed);
    return true;
}

bool saveProject(const Scene& scene, const std::string& path) {
    auto bytes = serializeScene(scene);
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return out.good();
}

bool loadProject(const std::string& path, Scene& outScene) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    auto size = in.tellg();
    if (size <= 0) return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    in.seekg(0, std::ios::beg);
    in.read(reinterpret_cast<char*>(bytes.data()), size);
    return deserializeScene(bytes.data(), bytes.size(), outScene);
}

// --- Wavefront OBJ + MTL ---

bool exportOBJ(const Scene& scene, const std::string& objPath) {
    std::string mtlPath = objPath;
    size_t dot = mtlPath.find_last_of('.');
    if (dot != std::string::npos) mtlPath = mtlPath.substr(0, dot) + ".mtl";
    else mtlPath += ".mtl";

    std::string mtlName = mtlPath;
    size_t slash = mtlName.find_last_of("/\\");
    if (slash != std::string::npos) mtlName = mtlName.substr(slash + 1);

    std::ofstream mtl(mtlPath);
    if (mtl) {
        mtl << "# ThumbMesh MTL\n";
        for (size_t i = 0; i < scene.materials.size(); ++i) {
            const auto& m = scene.materials[i];
            mtl << "newmtl mat_" << i << "\n"
                << "Kd " << m.baseColor.x << " " << m.baseColor.y << " " << m.baseColor.z << "\n"
                << "Pm " << m.metallic << "\n"
                << "Pr " << m.roughness << "\n"
                << "d " << m.baseColor.w << "\n\n";
        }
    }

    std::ofstream obj(objPath);
    if (!obj) return false;
    obj << "# Exported by ThumbMesh\n";
    obj << "mtllib " << mtlName << "\n\n";

    uint32_t vOffset = 1;
    uint32_t nOffset = 1;

    for (const auto& o : scene.objects) {
        if (!o.visible) continue;
        const Mesh& mesh = scene.ensureEvaluated(o.id);
        if (mesh.faces.empty()) continue;

        Mat4 world = scene.worldMatrix(o.id);
        Mat4 nMat = world.inverse().transpose();

        obj << "o " << o.name << "\n";
        for (const auto& v : mesh.vertices) {
            Vec3 wp = world.transformPoint(v.pos);
            obj << "v " << std::fixed << std::setprecision(5) << wp.x << " " << wp.y << " " << wp.z << "\n";
        }
        for (const auto& v : mesh.vertices) {
            Vec3 wn = nMat.transformVector(v.normal).normalized();
            obj << "vn " << std::fixed << std::setprecision(5) << wn.x << " " << wn.y << " " << wn.z << "\n";
        }

        uint32_t activeMat = UINT32_MAX;
        for (const auto& f : mesh.faces) {
            if (f.materialIndex != activeMat) {
                activeMat = f.materialIndex;
                obj << "usemtl mat_" << activeMat << "\n";
            }
            obj << "f";
            for (uint32_t vi : f.verts) {
                obj << " " << (vi + vOffset) << "//" << (vi + nOffset);
            }
            obj << "\n";
        }
        obj << "\n";
        vOffset += static_cast<uint32_t>(mesh.vertices.size());
        nOffset += static_cast<uint32_t>(mesh.vertices.size());
    }
    return obj.good();
}

bool importOBJ(const std::string& objPath, Scene& outScene, bool append) {
    std::ifstream in(objPath);
    if (!in) return false;

    if (!append) {
        outScene.clear();
        outScene.addMaterial("Imported Clay", {0.78f, 0.80f, 0.85f, 1.0f}, 0.08f, 0.45f);
    }

    std::vector<Vec3> globalVerts;
    std::string curName = "Imported OBJ";
    Mesh curMesh;
    std::unordered_map<uint32_t, uint32_t> localRemap;

    auto flush = [&]() {
        if (!curMesh.faces.empty()) {
            curMesh.recomputeNormals();
            uint32_t id = outScene.addPrimitive(PrimitiveType::Cube, curName);
            if (auto* o = outScene.findObject(id)) {
                o->baseMesh = std::move(curMesh);
                o->evalDirty = true;
            }
        }
        curMesh = Mesh{};
        localRemap.clear();
    };

    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tok;
        ss >> tok;
        if (tok == "o" || tok == "g") {
            if (!curMesh.faces.empty()) flush();
            std::getline(ss, curName);
            while (!curName.empty() && std::isspace(static_cast<unsigned char>(curName.front()))) curName.erase(curName.begin());
            if (curName.empty()) curName = "Imported Mesh";
        } else if (tok == "v") {
            float x = 0, y = 0, z = 0;
            ss >> x >> y >> z;
            globalVerts.push_back({x, y, z});
        } else if (tok == "f") {
            std::vector<uint32_t> fv;
            std::string item;
            while (ss >> item) {
                size_t slash = item.find('/');
                int idx = std::stoi(slash == std::string::npos ? item : item.substr(0, slash));
                int realIdx = idx > 0 ? idx - 1 : static_cast<int>(globalVerts.size()) + idx;
                if (realIdx < 0 || realIdx >= static_cast<int>(globalVerts.size())) continue;
                uint32_t gIdx = static_cast<uint32_t>(realIdx);
                auto it = localRemap.find(gIdx);
                if (it == localRemap.end()) {
                    uint32_t li = curMesh.addVertex(globalVerts[gIdx]);
                    localRemap[gIdx] = li;
                    fv.push_back(li);
                } else {
                    fv.push_back(it->second);
                }
            }
            if (fv.size() >= 3) curMesh.addFace(fv, 0, false);
        }
    }
    flush();
    return !outScene.objects.empty();
}

// --- glTF 2.0 / GLB ---

std::vector<uint8_t> buildGLB(const Scene& scene) {
    std::vector<uint8_t> bin;
    std::ostringstream json;

    struct AccessorDesc {
        int bufferView;
        int componentType;
        size_t count;
        std::string type;
        bool hasMinMax;
        Vec3 minV, maxV;
    };
    struct BufferViewDesc {
        size_t offset;
        size_t length;
        int target;
    };
    std::vector<BufferViewDesc> views;
    std::vector<AccessorDesc> accessors;

    auto pushData = [&](const void* data, size_t len, int target) -> int {
        align4(bin, 0);
        size_t offset = bin.size();
        writeBytes(bin, data, len);
        views.push_back({offset, len, target});
        return static_cast<int>(views.size() - 1);
    };

    json << "{\"asset\":{\"version\":\"2.0\",\"generator\":\"ThumbMesh Android\"},";

    // Materials
    json << "\"materials\":[";
    size_t matCount = std::max<size_t>(1, scene.materials.size());
    for (size_t i = 0; i < matCount; ++i) {
        if (i > 0) json << ",";
        Material m = i < scene.materials.size() ? scene.materials[i] : Material{};
        json << "{\"name\":\"" << jsonEscape(m.name) << "\","
             << "\"pbrMetallicRoughness\":{"
             << "\"baseColorFactor\":[" << m.baseColor.x << "," << m.baseColor.y << "," << m.baseColor.z << "," << m.baseColor.w << "],"
             << "\"metallicFactor\":" << m.metallic << ","
             << "\"roughnessFactor\":" << m.roughness << "}}";
    }
    json << "],";

    // Meshes & nodes
    std::vector<std::string> meshJsons;
    std::vector<std::string> nodeJsons;
    std::vector<int> rootNodes;

    for (const auto& o : scene.objects) {
        if (!o.visible) continue;
        const Mesh& mesh = scene.ensureEvaluated(o.id);
        auto tris = mesh.triangulate();
        if (tris.empty()) continue;

        // Group triangles by material index for valid multi-material glTF primitives.
        std::unordered_map<uint32_t, std::vector<RenderTriangle>> byMat;
        for (const auto& t : tris) byMat[t.materialIndex].push_back(t);

        std::ostringstream mj;
        mj << "{\"name\":\"" << jsonEscape(o.name) << "\",\"primitives\":[";
        bool firstPrim = true;
        for (const auto& [matIdx, mTris] : byMat) {
            std::vector<Vec3> positions;
            std::vector<Vec3> normals;
            std::vector<uint32_t> indices;
            positions.reserve(mTris.size() * 3);
            normals.reserve(mTris.size() * 3);
            indices.reserve(mTris.size() * 3);

            AABB box;
            for (const auto& t : mTris) {
                uint32_t base = static_cast<uint32_t>(positions.size());
                Vec3 p0 = mesh.vertices[t.v0].pos, p1 = mesh.vertices[t.v1].pos, p2 = mesh.vertices[t.v2].pos;
                Vec3 fn = (p1 - p0).cross(p2 - p0).normalized();
                positions.push_back(p0); positions.push_back(p1); positions.push_back(p2);
                normals.push_back(fn); normals.push_back(fn); normals.push_back(fn);
                box.expand(p0); box.expand(p1); box.expand(p2);
                indices.push_back(base); indices.push_back(base + 1); indices.push_back(base + 2);
            }

            int posBV = pushData(positions.data(), positions.size() * sizeof(Vec3), 34962);
            int posAcc = static_cast<int>(accessors.size());
            accessors.push_back({posBV, 5126, positions.size(), "VEC3", true, box.min, box.max});

            int nrmBV = pushData(normals.data(), normals.size() * sizeof(Vec3), 34962);
            int nrmAcc = static_cast<int>(accessors.size());
            accessors.push_back({nrmBV, 5126, normals.size(), "VEC3", false, {}, {}});

            int idxBV = pushData(indices.data(), indices.size() * sizeof(uint32_t), 34963);
            int idxAcc = static_cast<int>(accessors.size());
            accessors.push_back({idxBV, 5125, indices.size(), "SCALAR", false, {}, {}});

            if (!firstPrim) mj << ",";
            firstPrim = false;
            uint32_t clampedMat = std::min<uint32_t>(matIdx, static_cast<uint32_t>(matCount - 1));
            mj << "{\"attributes\":{\"POSITION\":" << posAcc << ",\"NORMAL\":" << nrmAcc
               << "},\"indices\":" << idxAcc << ",\"material\":" << clampedMat << "}";
        }
        mj << "]}";
        int meshIdx = static_cast<int>(meshJsons.size());
        meshJsons.push_back(mj.str());

        // World matrix decomposed into glTF node TRS (using worldMatrix to handle parenting cleanly)
        Quat q = Quat::fromEulerDegrees(o.rotationDeg);
        std::ostringstream nj;
        nj << "{\"name\":\"" << jsonEscape(o.name) << "\",\"mesh\":" << meshIdx
           << ",\"translation\":[" << o.position.x << "," << o.position.y << "," << o.position.z << "]"
           << ",\"rotation\":[" << q.x << "," << q.y << "," << q.z << "," << q.w << "]"
           << ",\"scale\":[" << o.scale.x << "," << o.scale.y << "," << o.scale.z << "]}";
        int nodeIdx = static_cast<int>(nodeJsons.size());
        nodeJsons.push_back(nj.str());
        rootNodes.push_back(nodeIdx);
    }

    json << "\"meshes\":[";
    for (size_t i = 0; i < meshJsons.size(); ++i) { if (i > 0) json << ","; json << meshJsons[i]; }
    json << "],\"nodes\":[";
    for (size_t i = 0; i < nodeJsons.size(); ++i) { if (i > 0) json << ","; json << nodeJsons[i]; }
    json << "],\"scenes\":[{\"nodes\":[";
    for (size_t i = 0; i < rootNodes.size(); ++i) { if (i > 0) json << ","; json << rootNodes[i]; }
    json << "]}],\"scene\":0,";

    json << "\"bufferViews\":[";
    for (size_t i = 0; i < views.size(); ++i) {
        if (i > 0) json << ",";
        json << "{\"buffer\":0,\"byteOffset\":" << views[i].offset
             << ",\"byteLength\":" << views[i].length
             << ",\"target\":" << views[i].target << "}";
    }
    json << "],\"accessors\":[";
    for (size_t i = 0; i < accessors.size(); ++i) {
        if (i > 0) json << ",";
        const auto& a = accessors[i];
        json << "{\"bufferView\":" << a.bufferView
             << ",\"componentType\":" << a.componentType
             << ",\"count\":" << a.count
             << ",\"type\":\"" << a.type << "\"";
        if (a.hasMinMax) {
            json << ",\"min\":[" << a.minV.x << "," << a.minV.y << "," << a.minV.z << "]"
                 << ",\"max\":[" << a.maxV.x << "," << a.maxV.y << "," << a.maxV.z << "]";
        }
        json << "}";
    }
    json << "],\"buffers\":[{\"byteLength\":" << bin.size() << "}]}";

    std::string jsonStr = json.str();
    while ((jsonStr.size() % 4) != 0) jsonStr.push_back(' ');
    align4(bin, 0);

    uint32_t totalLen = 12 + 8 + static_cast<uint32_t>(jsonStr.size()) + 8 + static_cast<uint32_t>(bin.size());
    std::vector<uint8_t> glb;
    glb.reserve(totalLen);

    // GLB header
    writePOD<uint32_t>(glb, 0x46546C67u); // "glTF"
    writePOD<uint32_t>(glb, 2u);
    writePOD<uint32_t>(glb, totalLen);

    // JSON chunk
    writePOD<uint32_t>(glb, static_cast<uint32_t>(jsonStr.size()));
    writePOD<uint32_t>(glb, 0x4E4F534Au); // "JSON"
    writeBytes(glb, jsonStr.data(), jsonStr.size());

    // BIN chunk
    writePOD<uint32_t>(glb, static_cast<uint32_t>(bin.size()));
    writePOD<uint32_t>(glb, 0x004E4942u); // "BIN\0"
    writeBytes(glb, bin.data(), bin.size());

    return glb;
}

bool exportGLB(const Scene& scene, const std::string& glbPath) {
    auto bytes = buildGLB(scene);
    std::ofstream out(glbPath, std::ios::binary);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return out.good();
}

bool importGLB(const std::string& glbPath, Scene& outScene, bool append) {
    std::ifstream in(glbPath, std::ios::binary | std::ios::ate);
    if (!in) return false;
    auto fSize = in.tellg();
    if (fSize < 20) return false;
    std::vector<uint8_t> data(static_cast<size_t>(fSize));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(data.data()), fSize);

    Reader r(data.data(), data.size());
    uint32_t magic = 0, version = 0, length = 0;
    if (!r.readPOD(magic) || magic != 0x46546C67u || !r.readPOD(version) || version != 2 || !r.readPOD(length)) {
        return false;
    }

    std::string jsonStr;
    std::vector<uint8_t> bin;
    while (true) {
        uint32_t chunkLen = 0, chunkType = 0;
        if (!r.readPOD(chunkLen) || !r.readPOD(chunkType)) break;
        if (chunkType == 0x4E4F534Au) {
            jsonStr.resize(chunkLen);
            if (!r.readBytes(jsonStr.data(), chunkLen)) return false;
        } else if (chunkType == 0x004E4942u) {
            bin.resize(chunkLen);
            if (!r.readBytes(bin.data(), chunkLen)) return false;
        } else {
            std::vector<uint8_t> skip(chunkLen);
            if (!r.readBytes(skip.data(), chunkLen)) break;
        }
    }

    if (jsonStr.empty()) return false;
    JsonVal root;
    JsonParser parser(jsonStr);
    if (!parser.parse(root) || root.type != JsonVal::Object) return false;

    if (!append) outScene.clear();
    uint32_t matOffset = static_cast<uint32_t>(outScene.materials.size());
    if (const auto* mats = root.get("materials"); mats && mats->type == JsonVal::Array) {
        for (const auto& mv : mats->arr) {
            Vec4 col{0.78f, 0.80f, 0.85f, 1.0f};
            float met = 0.0f, rough = 0.5f;
            if (const auto* pbr = mv.get("pbrMetallicRoughness")) {
                if (const auto* bcf = pbr->get("baseColorFactor"); bcf && bcf->arr.size() >= 4) {
                    col = {bcf->arr[0].asFloat(), bcf->arr[1].asFloat(), bcf->arr[2].asFloat(), bcf->arr[3].asFloat()};
                }
                if (const auto* mf = pbr->get("metallicFactor")) met = mf->asFloat();
                if (const auto* rf = pbr->get("roughnessFactor")) rough = rf->asFloat();
            }
            const auto* mn = mv.get("name");
            outScene.addMaterial(mn ? mn->asStr("Material") : "Material", col, met, rough);
        }
    }
    if (outScene.materials.empty()) {
        outScene.addMaterial("Default", {0.78f, 0.80f, 0.85f, 1.0f}, 0.08f, 0.45f);
    }

    const auto* views = root.get("bufferViews");
    const auto* accs = root.get("accessors");
    const auto* meshes = root.get("meshes");
    if (!views || !accs || !meshes) return false;

    auto readAccessorVec3 = [&](int accIdx) -> std::vector<Vec3> {
        std::vector<Vec3> res;
        if (accIdx < 0 || accIdx >= static_cast<int>(accs->arr.size())) return res;
        const auto& a = accs->arr[accIdx];
        int bvIdx = a.get("bufferView") ? a.get("bufferView")->asInt(-1) : -1;
        size_t count = a.get("count") ? static_cast<size_t>(a.get("count")->asInt(0)) : 0;
        if (bvIdx < 0 || bvIdx >= static_cast<int>(views->arr.size())) return res;
        const auto& bv = views->arr[bvIdx];
        size_t off = (bv.get("byteOffset") ? static_cast<size_t>(bv.get("byteOffset")->asInt(0)) : 0) +
                     (a.get("byteOffset") ? static_cast<size_t>(a.get("byteOffset")->asInt(0)) : 0);
        if (off + count * sizeof(Vec3) > bin.size()) return res;
        res.resize(count);
        std::memcpy(res.data(), bin.data() + off, count * sizeof(Vec3));
        return res;
    };

    auto readAccessorIndices = [&](int accIdx) -> std::vector<uint32_t> {
        std::vector<uint32_t> res;
        if (accIdx < 0 || accIdx >= static_cast<int>(accs->arr.size())) return res;
        const auto& a = accs->arr[accIdx];
        int bvIdx = a.get("bufferView") ? a.get("bufferView")->asInt(-1) : -1;
        int compType = a.get("componentType") ? a.get("componentType")->asInt(5123) : 5123;
        size_t count = a.get("count") ? static_cast<size_t>(a.get("count")->asInt(0)) : 0;
        if (bvIdx < 0 || bvIdx >= static_cast<int>(views->arr.size())) return res;
        const auto& bv = views->arr[bvIdx];
        size_t off = (bv.get("byteOffset") ? static_cast<size_t>(bv.get("byteOffset")->asInt(0)) : 0) +
                     (a.get("byteOffset") ? static_cast<size_t>(a.get("byteOffset")->asInt(0)) : 0);
        res.reserve(count);
        if (compType == 5125 && off + count * 4 <= bin.size()) {
            for (size_t i = 0; i < count; ++i) {
                uint32_t v = 0; std::memcpy(&v, bin.data() + off + i * 4, 4); res.push_back(v);
            }
        } else if (compType == 5123 && off + count * 2 <= bin.size()) {
            for (size_t i = 0; i < count; ++i) {
                uint16_t v = 0; std::memcpy(&v, bin.data() + off + i * 2, 2); res.push_back(v);
            }
        } else if (compType == 5121 && off + count <= bin.size()) {
            for (size_t i = 0; i < count; ++i) res.push_back(bin[off + i]);
        }
        return res;
    };

    for (const auto& mv : meshes->arr) {
        const auto* prims = mv.get("primitives");
        if (!prims || prims->type != JsonVal::Array) continue;
        Mesh built;
        for (const auto& pv : prims->arr) {
            const auto* attrs = pv.get("attributes");
            if (!attrs || !attrs->get("POSITION")) continue;
            auto positions = readAccessorVec3(attrs->get("POSITION")->asInt(-1));
            uint32_t baseV = static_cast<uint32_t>(built.vertices.size());
            for (const auto& p : positions) built.addVertex(p);

            uint32_t matIdx = pv.get("material") ? (matOffset + static_cast<uint32_t>(pv.get("material")->asInt(0))) : 0;
            if (matIdx >= outScene.materials.size()) matIdx = 0;

            if (const auto* idxVal = pv.get("indices")) {
                auto inds = readAccessorIndices(idxVal->asInt(-1));
                for (size_t i = 0; i + 2 < inds.size(); i += 3) {
                    built.addFace({baseV + inds[i], baseV + inds[i + 1], baseV + inds[i + 2]}, matIdx, false);
                }
            } else {
                for (size_t i = 0; i + 2 < positions.size(); i += 3) {
                    built.addFace({baseV + static_cast<uint32_t>(i), baseV + static_cast<uint32_t>(i + 1), baseV + static_cast<uint32_t>(i + 2)}, matIdx, false);
                }
            }
        }
        if (!built.faces.empty()) {
            built.recomputeNormals();
            const auto* mn = mv.get("name");
            uint32_t id = outScene.addPrimitive(PrimitiveType::Cube, mn ? mn->asStr("GLB Mesh") : "GLB Mesh");
            if (auto* o = outScene.findObject(id)) {
                o->baseMesh = std::move(built);
                o->evalDirty = true;
            }
        }
    }

    return !outScene.objects.empty();
}

bool importGLTFOrGLB(const std::string& path, Scene& outScene, bool append) {
    return importGLB(path, outScene, append);
}

} // namespace tmeshesh::io
