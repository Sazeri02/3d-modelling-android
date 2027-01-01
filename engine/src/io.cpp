#include <map>
#include <numeric>
#include "thumbmesh/io.hpp"
#include "thumbmesh/history.hpp"
#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#endif
#include "thumbmesh/ops.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <unordered_map>

namespace tmesh::io {

namespace {

// --- Deterministic Little-Endian Binary Writer/Reader ---

void writeBytes(std::vector<uint8_t>& buf, const void* ptr, size_t len) {
    const auto* p = static_cast<const uint8_t*>(ptr);
    buf.insert(buf.end(), p, p + len);
}

void writeU8(std::vector<uint8_t>& buf, uint8_t v) { buf.push_back(v); }

void writeU32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void writeI32(std::vector<uint8_t>& buf, int32_t v) {
    writeU32(buf, static_cast<uint32_t>(v));
}

void writeF32(std::vector<uint8_t>& buf, float v) {
    uint32_t bits = 0;
    float clean = std::isfinite(v) ? v : 0.0f;
    std::memcpy(&bits, &clean, 4);
    writeU32(buf, bits);
}

void writeVec2(std::vector<uint8_t>& buf, const Vec2& v) {
    writeF32(buf, v.x); writeF32(buf, v.y);
}

void writeVec3(std::vector<uint8_t>& buf, const Vec3& v) {
    writeF32(buf, v.x); writeF32(buf, v.y); writeF32(buf, v.z);
}

void writeVec4(std::vector<uint8_t>& buf, const Vec4& v) {
    writeF32(buf, v.x); writeF32(buf, v.y); writeF32(buf, v.z); writeF32(buf, v.w);
}

void writeStr(std::vector<uint8_t>& buf, const std::string& s) {
    uint32_t len = static_cast<uint32_t>(s.size());
    writeU32(buf, len);
    if (len > 0) writeBytes(buf, s.data(), len);
}

class Reader {
public:
    Reader(const uint8_t* d, size_t s) : data_(d), size_(s) {}

    bool readBytes(void* dst, size_t len) {
        if (len > size_ || pos_ > size_ - len) return false;
        std::memcpy(dst, data_ + pos_, len);
        pos_ += len;
        return true;
    }

    bool readU8(uint8_t& v) { return readBytes(&v, 1); }

    bool readU32(uint32_t& v) {
        uint8_t b[4]{};
        if (!readBytes(b, 4)) return false;
        v = static_cast<uint32_t>(b[0]) |
            (static_cast<uint32_t>(b[1]) << 8) |
            (static_cast<uint32_t>(b[2]) << 16) |
            (static_cast<uint32_t>(b[3]) << 24);
        return true;
    }

    bool readI32(int32_t& v) {
        uint32_t u = 0;
        if (!readU32(u)) return false;
        v = static_cast<int32_t>(u);
        return true;
    }

    bool readF32(float& v) {
        uint32_t bits = 0;
        if (!readU32(bits)) return false;
        std::memcpy(&v, &bits, 4);
        if (!std::isfinite(v)) v = 0.0f;
        return true;
    }

    bool readVec2(Vec2& v) { return readF32(v.x) && readF32(v.y); }
    bool readVec3(Vec3& v) { return readF32(v.x) && readF32(v.y) && readF32(v.z); }
    bool readVec4(Vec4& v) { return readF32(v.x) && readF32(v.y) && readF32(v.z) && readF32(v.w); }

    bool readStr(std::string& out, size_t maxLen = 1024 * 1024) {
        uint32_t len = 0;
        if (!readU32(len) || len > maxLen) return false;
        out.resize(len);
        return len == 0 || readBytes(out.data(), len);
    }

    size_t pos() const { return pos_; }
    size_t remaining() const { return size_ - pos_; }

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
    out.reserve(s.size() + 4);
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out.push_back('\\'); out.push_back(static_cast<char>(c)); }
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20) out.push_back(' ');
        else out.push_back(static_cast<char>(c));
    }
    return out;
}

float safeFloat(float v) { return std::isfinite(v) ? v : 0.0f; }

bool parseIntSafe(const std::string& s, int& out) {
    if (s.empty()) return false;
    const char* begin = s.data();
    const char* end = begin + s.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(*begin))) ++begin;
    auto res = std::from_chars(begin, end, out);
    return res.ec == std::errc{};
}

bool parseFloatSafe(const std::string& s, float& out) {
    if (s.empty()) return false;
    char* endPtr = nullptr;
    float v = std::strtof(s.c_str(), &endPtr);
    if (endPtr == s.c_str() || !std::isfinite(v)) return false;
    out = v;
    return true;
}

std::string trimStr(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// Base64 decoder for embedded glTF data URIs
std::vector<uint8_t> decodeBase64(const std::string& b64) {
    static const int8_t kTable[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
    };
    std::vector<uint8_t> out;
    out.reserve(b64.size() * 3 / 4);
    uint32_t val = 0;
    int valb = -8;
    for (unsigned char c : b64) {
        if (c == '=') break;
        int8_t d = kTable[c];
        if (d < 0) continue;
        val = (val << 6) + static_cast<uint32_t>(d);
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<uint8_t>((val >> valb) & 0xFFu));
            valb -= 8;
        }
    }
    return out;
}

// --- Self-contained JSON parser with recursion depth limit for glTF 2.0 ---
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
    bool parse(JsonVal& out) { skipWs(); return parseVal(out, 0); }

private:
    static constexpr int kMaxDepth = 64;
    void skipWs() {
        while (i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_]))) ++i_;
    }
    bool parseVal(JsonVal& v, int depth) {
        if (depth > kMaxDepth) return false;
        skipWs();
        if (i_ >= s_.size()) return false;
        char c = s_[i_];
        if (c == '{') return parseObj(v, depth + 1);
        if (c == '[') return parseArr(v, depth + 1);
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
                else if (e == 'u' && i_ + 4 <= s_.size()) { i_ += 4; out.push_back('?'); }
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
        std::string sub = s_.substr(start, i_ - start);
        char* endPtr = nullptr;
        double val = std::strtod(sub.c_str(), &endPtr);
        if (endPtr == sub.c_str() || !std::isfinite(val)) return false;
        v.type = JsonVal::Number;
        v.n = val;
        return true;
    }
    bool parseArr(JsonVal& v, int depth) {
        v.type = JsonVal::Array;
        ++i_;
        skipWs();
        if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
        while (i_ < s_.size()) {
            JsonVal elem;
            if (!parseVal(elem, depth)) return false;
            v.arr.push_back(std::move(elem));
            skipWs();
            if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
            return false;
        }
        return false;
    }
    bool parseObj(JsonVal& v, int depth) {
        v.type = JsonVal::Object;
        ++i_;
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
            if (!parseVal(val, depth)) return false;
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

// Explicit field-by-field Modifier serialization (100% ABI/padding independent!)
void writeModifierV2(std::vector<uint8_t>& buf, const Modifier& m) {
    writeU32(buf, m.id);
    writeU8(buf, static_cast<uint8_t>(m.type));
    writeU8(buf, m.enabled ? 1 : 0);
    // Mirror
    uint8_t mirFlags = (m.mirrorX ? 1 : 0) | (m.mirrorY ? 2 : 0) | (m.mirrorZ ? 4 : 0) |
                       (m.mirrorClip ? 8 : 0) | (m.mirrorBisect ? 16 : 0);
    writeU8(buf, mirFlags);
    writeF32(buf, m.mirrorMergeThreshold);
    // Array
    writeI32(buf, m.arrayCount);
    writeVec3(buf, m.arrayOffset);
    writeVec3(buf, m.arrayRotationDeg);
    writeVec3(buf, m.arrayScale);
    // Bevel
    writeF32(buf, m.bevelWidth);
    writeI32(buf, m.bevelSegments);
    writeF32(buf, m.bevelAngleDeg);
    writeF32(buf, m.bevelProfile);
    // Boolean
    writeU8(buf, static_cast<uint8_t>(m.booleanOp));
    writeU32(buf, m.booleanTargetObjectId);
    // Subdiv
    writeI32(buf, m.subdivLevels);
    // Solidify
    writeF32(buf, m.solidifyThickness);
    writeF32(buf, m.solidifyOffset);
    writeU8(buf, m.solidifyRim ? 1 : 0);
    // Deform
    writeU8(buf, static_cast<uint8_t>(m.deformMode));
    writeI32(buf, m.deformAxis);
    writeF32(buf, m.deformAngleDeg);
    writeF32(buf, m.deformFactor);
    // Wireframe
    writeF32(buf, m.wireThickness);
    writeU8(buf, m.wireReplaceOriginal ? 1 : 0);
    // Displace
    writeF32(buf, m.displaceStrength);
    writeF32(buf, m.displaceScale);
    writeI32(buf, m.displaceSeed);
}

bool readModifierV2(Reader& r, Modifier& m) {
    uint8_t typeB = 0, enB = 0, mirFlags = 0, boolOpB = 0, solRim = 1, defMode = 0, wireRep = 1;
    if (!r.readU32(m.id) || !r.readU8(typeB) || !r.readU8(enB)) return false;
    m.type = static_cast<ModifierType>(std::min<uint8_t>(typeB, 8));
    m.enabled = (enB != 0);

    if (!r.readU8(mirFlags) || !r.readF32(m.mirrorMergeThreshold)) return false;
    m.mirrorX = (mirFlags & 1) != 0;
    m.mirrorY = (mirFlags & 2) != 0;
    m.mirrorZ = (mirFlags & 4) != 0;
    m.mirrorClip = (mirFlags & 8) != 0;
    m.mirrorBisect = (mirFlags & 16) != 0;

    if (!r.readI32(m.arrayCount) || !r.readVec3(m.arrayOffset) ||
        !r.readVec3(m.arrayRotationDeg) || !r.readVec3(m.arrayScale)) return false;

    if (!r.readF32(m.bevelWidth) || !r.readI32(m.bevelSegments) ||
        !r.readF32(m.bevelAngleDeg) || !r.readF32(m.bevelProfile)) return false;

    if (!r.readU8(boolOpB) || !r.readU32(m.booleanTargetObjectId)) return false;
    m.booleanOp = static_cast<BooleanOp>(std::min<uint8_t>(boolOpB, 2));

    if (!r.readI32(m.subdivLevels)) return false;

    if (!r.readF32(m.solidifyThickness) || !r.readF32(m.solidifyOffset) || !r.readU8(solRim)) return false;
    m.solidifyRim = (solRim != 0);

    if (!r.readU8(defMode) || !r.readI32(m.deformAxis) ||
        !r.readF32(m.deformAngleDeg) || !r.readF32(m.deformFactor)) return false;
    m.deformMode = static_cast<DeformMode>(std::min<uint8_t>(defMode, 2));

    if (!r.readF32(m.wireThickness) || !r.readU8(wireRep)) return false;
    m.wireReplaceOriginal = (wireRep != 0);

    if (!r.readF32(m.displaceStrength) || !r.readF32(m.displaceScale) || !r.readI32(m.displaceSeed)) return false;
    return true;
}

// Legacy v1 struct layout for reading old .tmesh v1 files safely
struct LegacyModifierV1 {
    uint32_t id;
    ModifierType type;
    bool enabled;
    bool mirrorX, mirrorY, mirrorZ, mirrorClip;
    float mirrorMergeThreshold;
    int arrayCount;
    Vec3 arrayOffset;
    Vec3 arrayRotationDeg;
    float bevelWidth;
    int bevelSegments;
    float bevelAngleDeg;
    BooleanOp booleanOp;
    uint32_t booleanTargetObjectId;
    int subdivLevels;
};

// Shared glTF 2.0 scene graph importer (used by both .glb and .gltf!)
bool importGLTFJsonAndBuffers(
    const JsonVal& root,
    const std::vector<std::vector<uint8_t>>& buffers,
    Scene& outScene,
    bool append
) {
    if (!append) outScene.clear();
    uint32_t matOffset = static_cast<uint32_t>(outScene.materials.size());
    if (const auto* mats = root.get("materials"); mats && mats->type == JsonVal::Array) {
        for (const auto& mv : mats->arr) {
            Vec4 col{1,1,1,1};
            float met = 1, rough = 1;
            if (const auto* pbr = mv.get("pbrMetallicRoughness")) {
                if (const auto* bcf = pbr->get("baseColorFactor"); bcf && bcf->arr.size() >= 4) {
                    col = {bcf->arr[0].asFloat(0.8f), bcf->arr[1].asFloat(0.8f), bcf->arr[2].asFloat(0.8f), bcf->arr[3].asFloat(1.0f)};
                }
                if (const auto* mf = pbr->get("metallicFactor")) met = mf->asFloat(0.0f);
                if (const auto* rf = pbr->get("roughnessFactor")) rough = rf->asFloat(0.5f);
            }
            const auto* mn = mv.get("name");
            uint32_t idx = outScene.addMaterial(mn ? mn->asStr("Material") : "Material", col, met, rough);
            const auto* pbr = mv.get("pbrMetallicRoughness");
            if (const auto* binding = pbr ? pbr->get("baseColorTexture") : nullptr) {
                auto entry = [&](const char* key, const JsonVal* index) -> const JsonVal* {
                    auto list = root.get(key);
                    int i = index ? index->asInt(-1) : -1;
                    return list && i>=0 && size_t(i)<list->arr.size() ? &list->arr[i] : nullptr;
                };
                auto texture = entry("textures", binding->get("index"));
                auto image = texture ? entry("images", texture->get("source")) : nullptr;
                if (!image || (binding->get("texCoord") && binding->get("texCoord")->asInt()!=0)) return false;
                auto data = std::make_shared<ImageData>();
                if (auto view = entry("bufferViews", image->get("bufferView"))) {
                    int b = view->get("buffer") ? view->get("buffer")->asInt() : 0;
                    size_t off = view->get("byteOffset") ? view->get("byteOffset")->asInt() : 0;
                    size_t len = view->get("byteLength") ? view->get("byteLength")->asInt() : 0;
                    if (b<0 || size_t(b)>=buffers.size() || off>buffers[b].size() || len>buffers[b].size()-off ||
                        len>32*1024*1024 || !image->get("mimeType")) return false;
                    data->mime = image->get("mimeType")->asStr();
                    data->bytes.assign(buffers[b].begin()+off,buffers[b].begin()+off+len);
                } else if (auto uri = image->get("uri")) {
                    auto sep = uri->s.find(";base64,");
                    if (!uri->s.starts_with("data:") || sep==std::string::npos) return false;
                    data->mime = uri->s.substr(5,sep-5);
                    data->bytes = decodeBase64(uri->s.substr(sep+8));
                }
                if ((data->mime!="image/png" && data->mime!="image/jpeg") ||
                    data->bytes.empty() || data->bytes.size()>32*1024*1024) return false;
                outScene.materials[idx].baseColorImage = data;
            }
            if (const auto* ef = mv.get("emissiveFactor"); ef && ef->arr.size() >= 3) {
                outScene.materials[idx].emissive = {ef->arr[0].asFloat(), ef->arr[1].asFloat(), ef->arr[2].asFloat()};
            }
        }
    }
    uint32_t defaultMaterial = UINT32_MAX;

    const auto* views = root.get("bufferViews");
    const auto* accs = root.get("accessors");
    const auto* meshes = root.get("meshes");
    if (!views || !accs || !meshes || meshes->type != JsonVal::Array) return false;

    auto readAccessorVec3 = [&](int accIdx) -> std::vector<Vec3> {
        std::vector<Vec3> res;
        if (accIdx < 0 || accIdx >= static_cast<int>(accs->arr.size())) return res;
        const auto& a = accs->arr[static_cast<size_t>(accIdx)];
        int bvIdx = a.get("bufferView") ? a.get("bufferView")->asInt(-1) : -1;
        size_t count = a.get("count") ? static_cast<size_t>(std::max(0, a.get("count")->asInt(0))) : 0;
        if (bvIdx < 0 || bvIdx >= static_cast<int>(views->arr.size()) || count == 0 || count > 5000000) return res;
        const auto& bv = views->arr[static_cast<size_t>(bvIdx)];
        int bufIdx = bv.get("buffer") ? bv.get("buffer")->asInt(0) : 0;
        if (bufIdx < 0 || bufIdx >= static_cast<int>(buffers.size())) return res;
        const auto& bin = buffers[static_cast<size_t>(bufIdx)];
        size_t off = (bv.get("byteOffset") ? static_cast<size_t>(std::max(0, bv.get("byteOffset")->asInt(0))) : 0) +
                     (a.get("byteOffset") ? static_cast<size_t>(std::max(0, a.get("byteOffset")->asInt(0))) : 0);
        size_t stride = bv.get("byteStride") ? static_cast<size_t>(std::max(0, bv.get("byteStride")->asInt(0))) : 0;
        if (stride < sizeof(Vec3)) stride = sizeof(Vec3);
        if (off + (count - 1) * stride + sizeof(Vec3) > bin.size()) return res;
        res.resize(count);
        for (size_t i = 0; i < count; ++i) {
            std::memcpy(&res[i], bin.data() + off + i * stride, sizeof(Vec3));
            if (!res[i].isFinite()) res[i] = {};
        }
        return res;
    };

    auto readAccessorVec4 = [&](int accIdx) -> std::vector<Vec4> {
        std::vector<Vec4> res;
        if (accIdx < 0 || accIdx >= static_cast<int>(accs->arr.size())) return res;
        const auto& a = accs->arr[static_cast<size_t>(accIdx)];
        int bvIdx = a.get("bufferView") ? a.get("bufferView")->asInt(-1) : -1;
        size_t count = a.get("count") ? static_cast<size_t>(std::max(0, a.get("count")->asInt(0))) : 0;
        if (bvIdx < 0 || bvIdx >= static_cast<int>(views->arr.size()) || count == 0 || count > 5000000) return res;
        const auto& bv = views->arr[static_cast<size_t>(bvIdx)];
        int bufIdx = bv.get("buffer") ? bv.get("buffer")->asInt(0) : 0;
        if (bufIdx < 0 || bufIdx >= static_cast<int>(buffers.size())) return res;
        const auto& bin = buffers[static_cast<size_t>(bufIdx)];
        size_t off = (bv.get("byteOffset") ? static_cast<size_t>(std::max(0, bv.get("byteOffset")->asInt(0))) : 0) +
                     (a.get("byteOffset") ? static_cast<size_t>(std::max(0, a.get("byteOffset")->asInt(0))) : 0);
        size_t stride = bv.get("byteStride") ? static_cast<size_t>(std::max(0, bv.get("byteStride")->asInt(0))) : 0;
        if (stride < sizeof(Vec4)) stride = sizeof(Vec4);
        if (off + (count - 1) * stride + sizeof(Vec4) > bin.size()) return res;
        res.resize(count);
        for (size_t i = 0; i < count; ++i) {
            std::memcpy(&res[i], bin.data() + off + i * stride, sizeof(Vec4));
            if (!res[i].isFinite()) res[i] = {};
        }
        return res;
    };

    auto readAccessorVec2 = [&](int accIdx) -> std::vector<Vec2> {
        std::vector<Vec2> res;
        if (accIdx < 0 || accIdx >= static_cast<int>(accs->arr.size())) return res;
        const auto& a = accs->arr[static_cast<size_t>(accIdx)];
        int bvIdx = a.get("bufferView") ? a.get("bufferView")->asInt(-1) : -1;
        size_t count = a.get("count") ? static_cast<size_t>(std::max(0, a.get("count")->asInt(0))) : 0;
        if (bvIdx < 0 || bvIdx >= static_cast<int>(views->arr.size()) || count == 0 || count > 5000000) return res;
        const auto& bv = views->arr[static_cast<size_t>(bvIdx)];
        int bufIdx = bv.get("buffer") ? bv.get("buffer")->asInt(0) : 0;
        if (bufIdx < 0 || bufIdx >= static_cast<int>(buffers.size())) return res;
        const auto& bin = buffers[static_cast<size_t>(bufIdx)];
        size_t off = (bv.get("byteOffset") ? static_cast<size_t>(std::max(0, bv.get("byteOffset")->asInt(0))) : 0) +
                     (a.get("byteOffset") ? static_cast<size_t>(std::max(0, a.get("byteOffset")->asInt(0))) : 0);
        size_t stride = bv.get("byteStride") ? static_cast<size_t>(std::max(0, bv.get("byteStride")->asInt(0))) : 0;
        int type = a.get("componentType") ? a.get("componentType")->asInt() : 0;
        if (type!=5126 && ((type!=5121 && type!=5123) || !a.get("normalized") || !a.get("normalized")->b)) return {};
        size_t step = type==5126 ? 8 : type==5123 ? 4 : 2;
        if (!stride) stride = step;
        if (stride < step || off + (count - 1) * stride + step > bin.size()) return {};
        for (size_t i = 0; i < count; ++i) {
            auto bytes = bin.data()+off+i*stride;
            Vec2 uv;
            if (type==5126) std::memcpy(&uv,bytes,8);
            else if (type==5121) uv = {bytes[0]/255.f,bytes[1]/255.f};
            else {
                uint16_t v[2];
                std::memcpy(v,bytes,4);
                uv = {v[0]/65535.f,v[1]/65535.f};
            }
            if (!uv.isFinite()) return {};
            res.push_back(uv);
        }
        return res;
    };

    auto readAccessorIndices = [&](int accIdx) -> std::vector<uint32_t> {
        std::vector<uint32_t> res;
        if (accIdx < 0 || accIdx >= static_cast<int>(accs->arr.size())) return res;
        const auto& a = accs->arr[static_cast<size_t>(accIdx)];
        int bvIdx = a.get("bufferView") ? a.get("bufferView")->asInt(-1) : -1;
        int compType = a.get("componentType") ? a.get("componentType")->asInt(5123) : 5123;
        size_t count = a.get("count") ? static_cast<size_t>(std::max(0, a.get("count")->asInt(0))) : 0;
        if (bvIdx < 0 || bvIdx >= static_cast<int>(views->arr.size()) || count == 0 || count > 15000000) return res;
        const auto& bv = views->arr[static_cast<size_t>(bvIdx)];
        int bufIdx = bv.get("buffer") ? bv.get("buffer")->asInt(0) : 0;
        if (bufIdx < 0 || bufIdx >= static_cast<int>(buffers.size())) return res;
        const auto& bin = buffers[static_cast<size_t>(bufIdx)];
        size_t off = (bv.get("byteOffset") ? static_cast<size_t>(std::max(0, bv.get("byteOffset")->asInt(0))) : 0) +
                     (a.get("byteOffset") ? static_cast<size_t>(std::max(0, a.get("byteOffset")->asInt(0))) : 0);
        size_t elemSize = (compType == 5125) ? 4 : (compType == 5123 ? 2 : 1);
        size_t stride = bv.get("byteStride") ? static_cast<size_t>(std::max(0, bv.get("byteStride")->asInt(0))) : 0;
        if (stride < elemSize) stride = elemSize;
        if (off + (count - 1) * stride + elemSize > bin.size()) return res;
        res.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            const uint8_t* ptr = bin.data() + off + i * stride;
            if (compType == 5125) {
                uint32_t v = 0; std::memcpy(&v, ptr, 4); res.push_back(v);
            } else if (compType == 5123) {
                uint16_t v = 0; std::memcpy(&v, ptr, 2); res.push_back(v);
            } else if (compType == 5121) {
                res.push_back(*ptr);
            }
        }
        return res;
    };

    const auto* nodes = root.get("nodes");
    std::unordered_set<int> reachable, usedMeshes;
    const auto* scenes = root.get("scenes");
    if (scenes && !scenes->arr.empty()) {
        int selected = root.get("scene") ? root.get("scene")->asInt(0) : 0;
        if (selected<0 || size_t(selected)>=scenes->arr.size() || !nodes) return false;
        auto roots = scenes->arr[selected].get("nodes");
        if (!roots) return false;
        std::vector<int> stack;
        for (auto& r : roots->arr) stack.push_back(r.asInt(-1));
        while (!stack.empty()) {
            int i = stack.back();
            stack.pop_back();
            if (i<0 || size_t(i)>=nodes->arr.size() || !reachable.insert(i).second) return false;
            const auto& node = nodes->arr[i];
            if (auto m = node.get("mesh")) usedMeshes.insert(m->asInt(-1));
            if (auto ch = node.get("children"))
                for (const auto& c : ch->arr) stack.push_back(c.asInt(-1));
        }
        if (usedMeshes.empty()) return false;
    }
    // Build all glTF meshes first
    std::vector<Mesh> parsedMeshes(meshes->arr.size());
    std::vector<std::string> meshNames(meshes->arr.size());
    for (size_t mi = 0; mi < meshes->arr.size(); ++mi) {
        if (!reachable.empty() && !usedMeshes.count(mi)) continue;
        const auto& mv = meshes->arr[mi];
        meshNames[mi] = mv.get("name") ? mv.get("name")->asStr("GLB Mesh") : ("Mesh " + std::to_string(mi + 1));
        const auto* prims = mv.get("primitives");
        if (!prims || prims->type != JsonVal::Array) continue;
        Mesh built;
        std::map<std::array<float,3>,uint32_t> welded;
        built.smoothShading = true;
        built.autoSmoothAngleDeg = 42.0f;
        for (const auto& pv : prims->arr) {
            const auto* attrs = pv.get("attributes");
            if (!attrs || !attrs->get("POSITION")) continue;
            auto positions = readAccessorVec3(attrs->get("POSITION")->asInt(-1));
            std::vector<Vec2> uvs;
            if (const auto* uvAcc = attrs->get("TEXCOORD_0")) {
                uvs = readAccessorVec2(uvAcc->asInt(-1));
            }
            std::vector<Vec3> normals;
            std::vector<Vec4> tangents;
            if (auto t = attrs->get("TANGENT")) {
                tangents = readAccessorVec4(t->asInt(-1));
                if (tangents.size()!=positions.size()) return false;
            }
            if (auto n = attrs->get("NORMAL")) normals = readAccessorVec3(n->asInt(-1));
            if (positions.empty() || (attrs->get("NORMAL") && normals.size()!=positions.size()) ||
                (attrs->get("TEXCOORD_0") && uvs.size()!=positions.size())) return false;
            std::vector<uint32_t> local;
            for (size_t i=0; i<positions.size(); ++i) {
                auto p = positions[i];
                auto [it, added] = welded.try_emplace({p.x,p.y,p.z},0);
                if (added) it->second = built.addVertex(p,false,uvs.empty()?Vec2{}:uvs[i]);
                local.push_back(it->second);
            }
            uint32_t matIdx;
            if (auto ref = pv.get("material")) {
                matIdx = matOffset + ref->asInt(-1);
                if (matIdx<matOffset || matIdx>=outScene.materials.size()) return false;
            } else {
                if (defaultMaterial==UINT32_MAX) defaultMaterial = outScene.addMaterial("Default",{1,1,1,1},1,1);
                matIdx = defaultMaterial;
            }
            std::vector<uint32_t> indices;
            if (auto ref = pv.get("indices")) indices = readAccessorIndices(ref->asInt(-1));
            else {
                indices.resize(positions.size());
                std::iota(indices.begin(),indices.end(),0u);
            }
            int mode = pv.get("mode") ? pv.get("mode")->asInt() : 4;
            if (mode<4 || mode>6 || indices.size()<3 || (mode==4 && indices.size()%3)) return false;
            for (size_t i=2; i<indices.size(); i+=mode==4 ? 3 : 1) {
                uint32_t a=indices[mode==6 ? 0 : i-2], b=indices[i-1], c=indices[i];
                if (mode==5 && (i&1)) std::swap(a,b);
                if (std::max({a,b,c})>=local.size()) return false;
                if (local[a]==local[b] || local[b]==local[c] || local[c]==local[a]) continue;
                auto fi = built.addFace({local[a],local[b],local[c]},matIdx,false);
                if (!uvs.empty() || !normals.empty()) for (auto v : {a,b,c})
                    built.faces[fi].corners.push_back({uvs.empty()?Vec2{}:uvs[v],normals.empty()?Vec3{}:normals[v],tangents.empty()?Vec4{0,0,0,0}:tangents[v]});
            }
        }
        if (!built.faces.empty()) {
            built.recomputeNormals();
            parsedMeshes[mi] = std::move(built);
        }
    }

    // Reconstruct glTF node hierarchy & transforms!
    size_t addedCount = 0;
    if (nodes && nodes->type == JsonVal::Array && !nodes->arr.empty()) {
        std::vector<int> parentNodeIdx(nodes->arr.size(), -1);
        for (size_t ni = 0; ni < nodes->arr.size(); ++ni) {
            if (const auto* ch = nodes->arr[ni].get("children"); ch && ch->type == JsonVal::Array) {
                for (const auto& cv : ch->arr) {
                    int ci = cv.asInt(-1);
                    if (ci >= 0 && ci < static_cast<int>(nodes->arr.size())) {
                        parentNodeIdx[static_cast<size_t>(ci)] = static_cast<int>(ni);
                    }
                }
            }
        }

        // Compute local matrix of each glTF node
        std::vector<Mat4> nodeLocal(nodes->arr.size(), Mat4::identity());
        for (size_t ni = 0; ni < nodes->arr.size(); ++ni) {
            const auto& nv = nodes->arr[ni];
            if (const auto* matArr = nv.get("matrix"); matArr && matArr->arr.size() == 16) {
                Mat4 m;
                for (int k = 0; k < 16; ++k) m.m[k] = matArr->arr[static_cast<size_t>(k)].asFloat();
                nodeLocal[ni] = m;
            } else {
                Vec3 t{0, 0, 0};
                Quat r = Quat::identity();
                Vec3 s{1, 1, 1};
                if (const auto* tv = nv.get("translation"); tv && tv->arr.size() >= 3) {
                    t = {tv->arr[0].asFloat(), tv->arr[1].asFloat(), tv->arr[2].asFloat()};
                }
                if (const auto* rv = nv.get("rotation"); rv && rv->arr.size() >= 4) {
                    r = Quat{rv->arr[0].asFloat(), rv->arr[1].asFloat(), rv->arr[2].asFloat(), rv->arr[3].asFloat(1.0f)}.normalized();
                }
                if (const auto* sv = nv.get("scale"); sv && sv->arr.size() >= 3) {
                    s = {sv->arr[0].asFloat(1.0f), sv->arr[1].asFloat(1.0f), sv->arr[2].asFloat(1.0f)};
                }
                nodeLocal[ni] = Mat4::trs(t, r, s);
            }
        }

        std::unordered_map<int,uint32_t> ids;
        uint32_t lastMesh = 0;
        for (size_t ni=0; ni<nodes->arr.size(); ++ni) {
            if (!reachable.empty() && !reachable.count(ni)) continue;
            const auto& node = nodes->arr[ni];
            auto ref = node.get("mesh");
            int mi = ref ? ref->asInt(-1) : -1;
            if (ref && (mi<0 || size_t(mi)>=parsedMeshes.size() || parsedMeshes[mi].faces.empty())) return false;
            auto name = node.get("name") ? node.get("name")->asStr() : ref ? meshNames[mi] : "Group";
            uint32_t id = outScene.addPrimitive(PrimitiveType::Cube,name);
            auto* obj = outScene.findObject(id);
            obj->baseMesh = ref ? parsedMeshes[mi] : Mesh{};
            Quat q;
            nodeLocal[ni].decomposeTRS(obj->position,q,obj->scale);
            obj->rotationDeg = q.toEulerDegrees();
            obj->markDirty();
            ids[ni] = id;
            if (ref) { ++addedCount; lastMesh = id; }
        }
        for (const auto& [ni, id] : ids) {
            int parent = parentNodeIdx[ni];
            if (ids.count(parent) && !outScene.setParent(id,ids[parent],false)) return false;
        }
        if (lastMesh) outScene.activeObjectId = lastMesh;
    } else {
        for (size_t mi = 0; mi < parsedMeshes.size(); ++mi) {
            if (parsedMeshes[mi].faces.empty()) continue;
            uint32_t id = outScene.addPrimitive(PrimitiveType::Cube, meshNames[mi]);
            if (auto* o = outScene.findObject(id)) {
                o->baseMesh = std::move(parsedMeshes[mi]);
                o->markDirty();
                ++addedCount;
            }
        }
    }

    return addedCount > 0;
}

} // namespace

// --- CRC32 & Fast LZ/RLE Byte Codec ---

uint32_t crc32(const uint8_t* data, size_t size) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        init = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; ++i) {
        c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

// Lightweight LZSS-like byte compressor: magic "TLZ1" + uncompressed size + token stream.
// Token header byte:
//   0xxxxxxx (0..127): literal run of (token + 1) bytes
//   1xxxxxxx: back-reference match; len = (token & 0x3F) + 3 (3..66),
//             if (token & 0x40) -> 2-byte distance (1..65535), else 1-byte distance (1..255).
std::vector<uint8_t> compressBytes(const uint8_t* data, size_t size) {
    std::vector<uint8_t> out;
    out.reserve(size / 2 + 16);
    const char magic[4] = {'T', 'L', 'Z', '1'};
    writeBytes(out, magic, 4);
    writeU32(out, static_cast<uint32_t>(size));

    constexpr size_t kHashBits = 13;
    constexpr size_t kHashSize = 1u << kHashBits;
    std::vector<int32_t> head(kHashSize, -1);

    auto hash3 = [&](size_t p) -> uint32_t {
        uint32_t v = static_cast<uint32_t>(data[p]) |
                     (static_cast<uint32_t>(data[p + 1]) << 8) |
                     (static_cast<uint32_t>(data[p + 2]) << 16);
        return ((v * 2654435761u) >> (32 - kHashBits)) & (kHashSize - 1);
    };

    size_t i = 0;
    size_t litStart = 0;

    auto flushLiterals = [&](size_t upTo) {
        while (litStart < upTo) {
            size_t chunk = std::min<size_t>(128, upTo - litStart);
            out.push_back(static_cast<uint8_t>(chunk - 1));
            out.insert(out.end(), data + litStart, data + litStart + chunk);
            litStart += chunk;
        }
    };

    while (i + 3 <= size) {
        uint32_t h = hash3(i);
        int32_t ref = head[h];
        head[h] = static_cast<int32_t>(i);

        size_t bestLen = 0;
        size_t bestDist = 0;
        if (ref >= 0) {
            size_t dist = i - static_cast<size_t>(ref);
            if (dist >= 1 && dist <= 65535) {
                size_t maxLen = std::min<size_t>(66, size - i);
                size_t len = 0;
                while (len < maxLen && data[static_cast<size_t>(ref) + len] == data[i + len]) ++len;
                if (len >= 4 || (len == 3 && dist <= 255)) {
                    bestLen = len;
                    bestDist = dist;
                }
            }
        }

        if (bestLen >= 3) {
            flushLiterals(i);
            uint8_t lenCode = static_cast<uint8_t>(bestLen - 3);
            if (bestDist <= 255) {
                out.push_back(static_cast<uint8_t>(0x80u | lenCode));
                out.push_back(static_cast<uint8_t>(bestDist));
            } else {
                out.push_back(static_cast<uint8_t>(0xC0u | lenCode));
                out.push_back(static_cast<uint8_t>(bestDist & 0xFFu));
                out.push_back(static_cast<uint8_t>((bestDist >> 8) & 0xFFu));
            }
            // Populate hash table sparsely for skipped bytes
            size_t endMatch = i + bestLen;
            for (size_t k = i + 1; k < endMatch && k + 3 <= size; ++k) {
                head[hash3(k)] = static_cast<int32_t>(k);
            }
            i = endMatch;
            litStart = i;
        } else {
            ++i;
        }
    }
    flushLiterals(size);
    return out;
}

bool decompressBytes(const uint8_t* data, size_t size, std::vector<uint8_t>& out, size_t maxOutBytes) {
    if (!data || size < 8) return false;
    if (std::memcmp(data, "TLZ1", 4) != 0) return false;
    Reader r(data + 4, size - 4);
    uint32_t expectedSize = 0;
    if (!r.readU32(expectedSize) || expectedSize > maxOutBytes) return false;

    out.clear();
    out.reserve(expectedSize);
    while (r.remaining() > 0) {
        uint8_t tok = 0;
        if (!r.readU8(tok)) return false;
        if ((tok & 0x80u) == 0) {
            size_t len = static_cast<size_t>(tok) + 1;
            if (out.size() + len > expectedSize) return false;
            size_t oldSz = out.size();
            out.resize(oldSz + len);
            if (!r.readBytes(out.data() + oldSz, len)) return false;
        } else {
            size_t len = static_cast<size_t>(tok & 0x3Fu) + 3;
            size_t dist = 0;
            if (tok & 0x40u) {
                uint8_t lo = 0, hi = 0;
                if (!r.readU8(lo) || !r.readU8(hi)) return false;
                dist = static_cast<size_t>(lo) | (static_cast<size_t>(hi) << 8);
            } else {
                uint8_t d8 = 0;
                if (!r.readU8(d8)) return false;
                dist = static_cast<size_t>(d8);
            }
            if (dist == 0 || dist > out.size() || out.size() + len > expectedSize) return false;
            for (size_t k = 0; k < len; ++k) {
                out.push_back(out[out.size() - dist]);
            }
        }
    }
    return out.size() == expectedSize;
}

bool writeFileAtomic(const std::string& path, const void* data, size_t size) {
    // Never fall back to overwriting the destination in place.
#if defined(__unix__) || defined(__APPLE__)
    std::string tmp = path + ".XXXXXX";
    int fd = mkstemp(tmp.data());
    if (fd < 0) return false;
    const auto* bytes = static_cast<const uint8_t*>(data);
    size_t written = 0;
    while (written < size) {
        ssize_t n = ::write(fd, bytes + written, size - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        written += static_cast<size_t>(n);
    }
    bool ok = written == size && fsync(fd) == 0;
    if (close(fd) != 0 || !ok || ::rename(tmp.c_str(), path.c_str()) != 0) {
        unlink(tmp.c_str());
        return false;
    }
    auto parent = std::filesystem::path(path).parent_path();
    int dir = open(parent.empty() ? "." : parent.c_str(), O_RDONLY | O_DIRECTORY);
    if (dir < 0) return false;
    ok = fsync(dir) == 0;
    close(dir);
    return ok;
#else
    std::ofstream out(path + ".tmp", std::ios::binary | std::ios::trunc);
    out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    out.close();
    if (!out) return false;
    std::error_code ec;
    std::filesystem::rename(path + ".tmp", path, ec);
    return !ec;
#endif
}

// --- Native .tmesh Binary Format (v2 portable + CRC32, backward-compatible with v1) ---

std::vector<uint8_t> serializeScene(const Scene& scene) {
    if (scene.session.active) {
        Scene committed = scene;
        committed.cancelSession();
        return serializeScene(committed);
    }
    std::vector<uint8_t> buf;
    buf.reserve(4096);

    const char magic[4] = {'T', 'M', 'S', 'H'};
    writeBytes(buf, magic, 4);
    writeU32(buf, 4u); // corner attributes and embedded base colour images

    writeStr(buf, scene.name);
    writeU32(buf, scene.activeObjectId);
    writeU8(buf, static_cast<uint8_t>(scene.selectMode));
    writeU8(buf, static_cast<uint8_t>(scene.pivotMode));
    writeU8(buf, static_cast<uint8_t>(scene.transformOrientation));
    writeVec3(buf, scene.cursor3D);

    writeU32(buf, static_cast<uint32_t>(scene.materials.size()));
    for (const auto& m : scene.materials) {
        writeU32(buf, m.id);
        writeStr(buf, m.name);
        writeVec4(buf, m.baseColor);
        writeF32(buf, m.metallic);
        writeF32(buf, m.roughness);
        writeVec3(buf, m.emissive);
        writeU32(buf, m.baseColorImage ? static_cast<uint32_t>(m.baseColorImage->bytes.size()) : 0);
        if (m.baseColorImage) {
            writeStr(buf, m.baseColorImage->mime);
            writeBytes(buf, m.baseColorImage->bytes.data(), m.baseColorImage->bytes.size());
        }
    }

    writeU32(buf, static_cast<uint32_t>(scene.objects.size()));
    for (const auto& o : scene.objects) {
        writeU32(buf, o.id);
        writeStr(buf, o.name);
        writeU32(buf, o.parentId);
        writeVec3(buf, o.position);
        writeVec3(buf, o.rotationDeg);
        writeVec3(buf, o.scale);
        uint8_t flags = (o.visible ? 1 : 0) | (o.locked ? 2 : 0) | (o.baseMesh.smoothShading ? 4 : 0);
        writeU8(buf, flags);
        writeU32(buf, o.defaultMaterialIndex);
        writeF32(buf, o.baseMesh.autoSmoothAngleDeg);

        writeU32(buf, static_cast<uint32_t>(o.baseMesh.vertices.size()));
        for (const auto& v : o.baseMesh.vertices) {
            writeVec3(buf, v.pos);
            writeVec2(buf, v.uv);
            writeU8(buf, v.selected ? 1 : 0);
        }

        writeU32(buf, static_cast<uint32_t>(o.baseMesh.faces.size()));
        for (const auto& f : o.baseMesh.faces) {
            writeU32(buf, static_cast<uint32_t>(f.verts.size()));
            for (uint32_t vi : f.verts) writeU32(buf, vi);
            writeU32(buf, f.materialIndex);
            uint8_t fFlags = (f.selected ? 1 : 0) | (f.smooth ? 2 : 0);
            const bool corners = f.corners.size() == f.verts.size();
            writeU8(buf, fFlags | (corners ? 4 : 0));
            if (corners) for (const auto& c : f.corners) {
                writeVec2(buf,c.uv);
                writeVec3(buf,c.normal);
                writeVec4(buf,c.tangent);
            }
        }

        // History matches exact snapshot bytes. Hash iteration order can
        // change after reading the same edges back, including after Redo.
        std::vector<EdgeKey> edges;
        auto writeEdges = [&](bool withCreases) {
            std::sort(edges.begin(), edges.end(), [](const EdgeKey& a, const EdgeKey& b) {
                return a.a != b.a ? a.a < b.a : a.b < b.b;
            });
            writeU32(buf, static_cast<uint32_t>(edges.size()));
            for (const auto& key : edges) {
                writeU32(buf, key.a);
                writeU32(buf, key.b);
                if (withCreases) writeF32(buf, o.baseMesh.edgeCreases.at(key));
            }
        };
        edges.assign(o.baseMesh.selectedEdges.begin(), o.baseMesh.selectedEdges.end());
        writeEdges(false);
        edges.assign(o.baseMesh.sharpEdges.begin(), o.baseMesh.sharpEdges.end());
        writeEdges(false);
        edges.clear();
        for (const auto& entry : o.baseMesh.edgeCreases) edges.push_back(entry.first);
        writeEdges(true);

        writeU32(buf, static_cast<uint32_t>(o.modifiers.size()));
        for (const auto& mod : o.modifiers) {
            writeModifierV2(buf, mod);
        }
    }

    uint32_t checksum = crc32(buf.data(), buf.size());
    writeU32(buf, checksum);
    return buf;
}

bool deserializeScene(const uint8_t* data, size_t size, Scene& outScene) {
    if (!data || size < 12) return false;
    Reader r(data, size);
    char magic[4]{};
    if (!r.readBytes(magic, 4) || std::memcmp(magic, "TMSH", 4) != 0) return false;
    uint32_t version = 0;
    if (!r.readU32(version) || (version != 1 && version != 2 && version != 4)) return false;

    if (version >= 2) {
        if (size < 16) return false;
        uint32_t storedCrc = 0;
        std::memcpy(&storedCrc, data + size - 4, 4);
        if (crc32(data, size - 4) != storedCrc) return false;
    }

    Scene parsed;
    parsed.evaluationBudgetBytes = outScene.evaluationBudgetBytes;
    parsed.clear();
    if (!r.readStr(parsed.name)) return false;
    if (!r.readU32(parsed.activeObjectId)) return false;
    uint8_t selMode = 0;
    if (!r.readU8(selMode)) return false;
    parsed.selectMode = static_cast<SelectMode>(std::min<uint8_t>(selMode, 3));

    if (version >= 2) {
        uint8_t piv = 0, ori = 0;
        if (!r.readU8(piv) || !r.readU8(ori) || !r.readVec3(parsed.cursor3D)) return false;
        parsed.pivotMode = static_cast<PivotMode>(std::min<uint8_t>(piv, 3));
        parsed.transformOrientation = static_cast<TransformOrientation>(std::min<uint8_t>(ori, 2));
    }

    uint32_t matCount = 0;
    if (!r.readU32(matCount) || matCount > 10000) return false;
    for (uint32_t i = 0; i < matCount; ++i) {
        Material m;
        if (!r.readU32(m.id) || !r.readStr(m.name) || !r.readVec4(m.baseColor) ||
            !r.readF32(m.metallic) || !r.readF32(m.roughness)) return false;
        if (version >= 2) {
            if (!r.readVec3(m.emissive)) return false;
        }
        if (version >= 4) {
            uint32_t length;
            if (!r.readU32(length) || length > 32*1024*1024 || length > size) return false;
            if (length) {
                auto img = std::make_shared<ImageData>();
                img->bytes.resize(length);
                if (!r.readStr(img->mime) || !r.readBytes(img->bytes.data(),length)) return false;
                m.baseColorImage = img;
            }
        }
        parsed.materials.push_back(std::move(m));
    }

    uint32_t objCount = 0;
    if (!r.readU32(objCount) || objCount > 10000) return false;
    for (uint32_t i = 0; i < objCount; ++i) {
        SceneObject o;
        if (!r.readU32(o.id) || !r.readStr(o.name) || !r.readU32(o.parentId) ||
            !r.readVec3(o.position) || !r.readVec3(o.rotationDeg) || !r.readVec3(o.scale)) return false;
        uint8_t flags = 0;
        if (!r.readU8(flags) || !r.readU32(o.defaultMaterialIndex)) return false;
        o.visible = (flags & 1) != 0;
        o.locked = (flags & 2) != 0;
        o.baseMesh.smoothShading = (flags & 4) != 0;
        if (version >= 2) {
            if (!r.readF32(o.baseMesh.autoSmoothAngleDeg)) return false;
        }

        uint32_t vCount = 0;
        if (!r.readU32(vCount) || vCount > 5000000) return false;
        o.baseMesh.vertices.reserve(vCount);
        for (uint32_t vi = 0; vi < vCount; ++vi) {
            Vec3 pos; Vec2 uv{0, 0}; uint8_t vsel = 0;
            if (!r.readVec3(pos)) return false;
            if (version >= 2 && !r.readVec2(uv)) return false;
            if (!r.readU8(vsel)) return false;
            o.baseMesh.addVertex(pos, vsel != 0, uv);
        }

        uint32_t fCount = 0;
        if (!r.readU32(fCount) || fCount > 5000000) return false;
        o.baseMesh.faces.reserve(fCount);
        for (uint32_t fi = 0; fi < fCount; ++fi) {
            uint32_t nv = 0;
            if (!r.readU32(nv) || nv < 3 || nv > 65536) return false;
            std::vector<uint32_t> fv(nv);
            for (uint32_t k = 0; k < nv; ++k) {
                if (!r.readU32(fv[k]) || fv[k] >= vCount) return false;
            }
            uint32_t matIdx = 0; uint8_t fFlags = 0;
            if (!r.readU32(matIdx) || !r.readU8(fFlags)) return false;
            uint32_t nfi = o.baseMesh.addFace(fv, matIdx, (fFlags & 1) != 0);
            auto& face = o.baseMesh.faces[nfi];
            face.smooth = (fFlags & 2) != 0;
            if (version >= 4 && (fFlags & 4)) {
                face.corners.resize(nv);
                for (auto& c : face.corners) if (!r.readVec2(c.uv) || !r.readVec3(c.normal) || !r.readVec4(c.tangent)) return false;
            }
        }

        uint32_t seCount = 0;
        if (!r.readU32(seCount) || seCount > 5000000) return false;
        for (uint32_t ei = 0; ei < seCount; ++ei) {
            uint32_t a = 0, b = 0;
            if (!r.readU32(a) || !r.readU32(b)) return false;
            if (a < vCount && b < vCount) o.baseMesh.selectedEdges.insert(EdgeKey(a, b));
        }

        if (version >= 2) {
            uint32_t shCount = 0;
            if (!r.readU32(shCount) || shCount > 5000000) return false;
            for (uint32_t ei = 0; ei < shCount; ++ei) {
                uint32_t a = 0, b = 0;
                if (!r.readU32(a) || !r.readU32(b)) return false;
                if (a < vCount && b < vCount) o.baseMesh.sharpEdges.insert(EdgeKey(a, b));
            }
            uint32_t crCount = 0;
            if (!r.readU32(crCount) || crCount > 5000000) return false;
            for (uint32_t ei = 0; ei < crCount; ++ei) {
                uint32_t a = 0, b = 0; float c = 0;
                if (!r.readU32(a) || !r.readU32(b) || !r.readF32(c)) return false;
                if (a < vCount && b < vCount) o.baseMesh.edgeCreases[EdgeKey(a, b)] = std::clamp(c, 0.0f, 1.0f);
            }
        }

        uint32_t modCount = 0;
        if (!r.readU32(modCount) || modCount > 1024) return false;
        for (uint32_t mi = 0; mi < modCount; ++mi) {
            Modifier mod;
            if (version >= 2) {
                if (!readModifierV2(r, mod)) return false;
            } else {
                LegacyModifierV1 lm{};
                if (!r.readBytes(&lm, sizeof(LegacyModifierV1))) return false;
                mod.id = lm.id; mod.type = lm.type; mod.enabled = lm.enabled;
                mod.mirrorX = lm.mirrorX; mod.mirrorY = lm.mirrorY; mod.mirrorZ = lm.mirrorZ;
                mod.mirrorClip = lm.mirrorClip; mod.mirrorMergeThreshold = lm.mirrorMergeThreshold;
                mod.arrayCount = lm.arrayCount; mod.arrayOffset = lm.arrayOffset; mod.arrayRotationDeg = lm.arrayRotationDeg;
                mod.bevelWidth = lm.bevelWidth; mod.bevelSegments = lm.bevelSegments; mod.bevelAngleDeg = lm.bevelAngleDeg;
                mod.booleanOp = lm.booleanOp; mod.booleanTargetObjectId = lm.booleanTargetObjectId;
                mod.subdivLevels = lm.subdivLevels;
            }
            o.modifiers.push_back(mod);
        }

        o.baseMesh.recomputeNormals();
        o.markDirty();
        parsed.objects.push_back(std::move(o));
    }

    // Check the entire parent forest before publishing a document.
    std::unordered_map<uint32_t,uint32_t> parents;
    for (const auto& obj : parsed.objects)
        if (!obj.id || !parents.emplace(obj.id, obj.parentId).second) return false;
    std::unordered_set<uint32_t> verified;
    for (const auto& obj : parsed.objects) {
        std::unordered_set<uint32_t> path;
        for (uint32_t id = obj.id; id && !verified.count(id); id = parents.at(id))
            if (!parents.count(id) || !path.insert(id).second) return false;
        verified.insert(path.begin(), path.end());
    }
    parsed.syncNextIds();
    outScene = std::move(parsed);
    return true;
}

static bool reopenable(const std::vector<uint8_t>& bytes) {
    Scene check;
    return bytes.size() <= maxSceneBytes && deserializeScene(bytes.data(), bytes.size(), check);
}

bool saveProject(const Scene& scene, const std::string& path) {
    auto bytes = serializeScene(scene);
    return reopenable(bytes) && writeFileAtomic(path, bytes.data(), bytes.size());
}

bool saveDocument(const std::vector<uint8_t>& scene, History history, const std::string& path) {
    if (!reopenable(scene)) return false;
    history.synchronize(scene);
    auto undo = history.encode();
    if (scene.size() + undo.size() + 16 > maxDocumentBytes) return false;
    std::vector<uint8_t> doc;
    doc.reserve(scene.size() + undo.size() + 16);
    writeBytes(doc, "TMSH", 4);
    writeU32(doc, 3u);
    writeU32(doc, static_cast<uint32_t>(scene.size()));
    writeBytes(doc, scene.data(), scene.size());
    writeBytes(doc, undo.data(), undo.size());
    writeU32(doc, crc32(doc.data(), doc.size()));
    return writeFileAtomic(path, doc.data(), doc.size());
}

bool loadProject(const std::string& path, Scene& outScene, History* history, bool* historyDiscarded) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    auto size = in.tellg();
    if (size < 12 || size > static_cast<std::streamoff>(maxDocumentBytes)) return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    in.seekg(0, std::ios::beg);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) return false;
    History restored;
    bool paired = false;
    bool hadHistory = false;
    Reader r(bytes.data(), bytes.size());
    char magic[4];
    uint32_t version;
    if (!r.readBytes(magic, 4) || std::memcmp(magic,"TMSH",4) || !r.readU32(version)) return false;
    if (version == 3) {
        uint32_t n = 0, sum = 0;
        if (bytes.size() < 32 || !r.readU32(n) || n > maxSceneBytes || n > bytes.size()-32) return false;
        std::memcpy(&sum, bytes.data()+bytes.size()-4, 4);
        if (crc32(bytes.data(), bytes.size()-4) != sum) return false;
        if (history) {
            paired = restored.decode({bytes.begin()+12+n, bytes.end()-4});
            hadHistory = true;
        }
        bytes.erase(bytes.begin(), bytes.begin()+12);
        bytes.resize(n);
    } else if (history) {
        std::error_code ec;
        hadHistory = std::filesystem::exists(path + ".hist", ec);
        if (hadHistory) paired = restored.loadFromFile(path + ".hist");
    }
    if (!deserializeScene(bytes.data(), bytes.size(), outScene)) return false;
    if (history) {
        if (historyDiscarded) *historyDiscarded = false;
        if (!paired || !restored.attachToSnapshot(bytes)) {
            restored.clear();
            restored.push(outScene, "Opened");
            if (historyDiscarded) *historyDiscarded = hadHistory;
        }
        *history = std::move(restored);
    }
    return true;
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

    std::ostringstream mtl;
    mtl.imbue(std::locale::classic());
    mtl << "# ThumbMesh Studio MTL\n";
    for (size_t i = 0; i < scene.materials.size(); ++i) {
        const auto& m = scene.materials[i];
        mtl << "newmtl mat_" << i << "\n"
            << "Kd " << safeFloat(m.baseColor.x) << " " << safeFloat(m.baseColor.y) << " " << safeFloat(m.baseColor.z) << "\n"
            << "Ke " << safeFloat(m.emissive.x) << " " << safeFloat(m.emissive.y) << " " << safeFloat(m.emissive.z) << "\n"
            << "Pm " << safeFloat(m.metallic) << "\n"
            << "Pr " << safeFloat(m.roughness) << "\n"
            << "d " << safeFloat(m.baseColor.w) << "\n"
            << "illum 2\n\n";
    }
    std::string mtlStr = mtl.str();


    std::ostringstream obj;
    obj.imbue(std::locale::classic());
    obj << "# Exported by ThumbMesh Studio\n";
    obj << "mtllib " << mtlName << "\n\n";

    uint32_t vOffset = 1;
    uint32_t vtOffset = 1;
    uint32_t nOffset = 1;

    for (const auto& o : scene.objects) {
        if (!o.visible) continue;
        const Mesh& mesh = scene.ensureEvaluated(o.id);
        if (mesh.evaluationFailed) return false;
        if (mesh.faces.empty()) continue;
        auto split = mesh.buildSplitRenderMesh();
        std::vector<std::unordered_map<uint32_t,uint32_t>> corners(mesh.faces.size());
        for (size_t i=0; i<split.indices.size(); ++i) {
            uint32_t vi = split.indices[i];
            corners[split.triFaceIndex[i/3]][split.vertices[vi].sourceVertex] = vi;
        }

        Mat4 world = scene.worldMatrix(o.id);
        Mat4 nMat = world.inverse().transpose();

        obj << "o " << o.name << "\n";
        for (const auto& v : mesh.vertices) {
            Vec3 wp = world.transformPoint(v.pos);
            obj << "v " << std::defaultfloat << std::setprecision(9)
                << safeFloat(wp.x) << " " << safeFloat(wp.y) << " " << safeFloat(wp.z) << "\n";
        }
        for (const auto& v : split.vertices) {
            obj << "vt " << std::defaultfloat << std::setprecision(9)
                << safeFloat(v.uv.x) << " " << safeFloat(v.uv.y) << "\n";
        }
        for (const auto& v : split.vertices) {
            Vec3 wn = nMat.transformVector(v.normal).normalized();
            obj << "vn " << std::defaultfloat << std::setprecision(9)
                << safeFloat(wn.x) << " " << safeFloat(wn.y) << " " << safeFloat(wn.z) << "\n";
        }

        uint32_t activeMat = UINT32_MAX;
        int activeSmooth = -1;
        for (const auto& f : mesh.faces) {
            int sm = (mesh.smoothShading || f.smooth) ? 1 : 0;
            if (sm != activeSmooth) {
                activeSmooth = sm;
                obj << "s " << (sm ? "1" : "off") << "\n";
            }
            if (f.materialIndex != activeMat) {
                activeMat = f.materialIndex;
                obj << "usemtl mat_" << activeMat << "\n";
            }
            obj << "f";
            const auto& attrs = corners[&f-mesh.faces.data()];
            for (size_t k=0; k<f.verts.size(); ++k) {
                auto vi = f.verts[world.determinant3x3()<0 ? f.verts.size()-1-k : k];
                auto it = attrs.find(vi);
                if (it==attrs.end()) return false;
                obj << " " << (vi + vOffset) << "/" << (it->second + vtOffset) << "/" << (it->second + nOffset);
            }
            obj << "\n";
        }
        obj << "\n";
        uint32_t vCnt = static_cast<uint32_t>(mesh.vertices.size());
        vOffset += vCnt;
        vtOffset += split.vertices.size();
        nOffset += split.vertices.size();
    }

    if (vtOffset==1 || !writeFileAtomic(mtlPath, mtlStr.data(), mtlStr.size())) return false;
    std::string objStr = obj.str();
    return writeFileAtomic(objPath, objStr.data(), objStr.size());
}

bool importOBJ(const std::string& objPath, Scene& outScene, bool append) {
    std::ifstream in(objPath);
    if (!in) return false;

    if (!append) {
        outScene.clear();
        outScene.addMaterial("Imported Clay", {0.78f, 0.80f, 0.85f, 1.0f}, 0.08f, 0.45f);
    }

    std::unordered_map<std::string, uint32_t> mtlNameToIdx;
    auto parseMTL = [&](const std::string& mtlFileName) {
        std::filesystem::path baseDir = std::filesystem::path(objPath).parent_path();
        std::ifstream min(baseDir / mtlFileName);
        if (!min) return false;
        std::string line, curMtl;
        Vec4 col{0.78f, 0.80f, 0.85f, 1.0f};
        float met = 0.08f, rough = 0.45f;
        Vec3 em{0, 0, 0};
        auto commitMtl = [&]() {
            if (!curMtl.empty()) {
                uint32_t idx = outScene.addMaterial(curMtl, col, met, rough);
                outScene.materials[idx].emissive = em;
                mtlNameToIdx[curMtl] = idx;
            }
        };
        while (std::getline(min, line)) {
            std::istringstream ss(line);
            std::string tok;
            ss >> tok;
            if (tok == "newmtl") {
                commitMtl();
                std::getline(ss, curMtl);
                curMtl = trimStr(curMtl);
                col = {0.78f, 0.80f, 0.85f, 1.0f}; met = 0.08f; rough = 0.45f; em = {0, 0, 0};
            } else if (tok == "Kd") {
                std::string sx, sy, sz; ss >> sx >> sy >> sz;
                parseFloatSafe(sx, col.x); parseFloatSafe(sy, col.y); parseFloatSafe(sz, col.z);
            } else if (tok == "Ke") {
                std::string sx, sy, sz; ss >> sx >> sy >> sz;
                parseFloatSafe(sx, em.x); parseFloatSafe(sy, em.y); parseFloatSafe(sz, em.z);
            } else if (tok == "Pm") {
                std::string s; ss >> s; parseFloatSafe(s, met);
            } else if (tok == "Pr") {
                std::string s; ss >> s; parseFloatSafe(s, rough);
            } else if (tok == "d") {
                std::string s; ss >> s; parseFloatSafe(s, col.w);
            }
        }
        commitMtl();
        return true;
    };

    std::vector<Vec3> globalVerts;
    std::vector<Vec2> globalUVs;
    std::vector<Vec3> globalNormals;
    std::string curName = "Imported OBJ";
    Mesh curMesh;
    std::unordered_map<uint32_t, uint32_t> localRemap;
    uint32_t curMatIdx = 0;
    bool curSmooth = false;
    size_t addedObjects = 0;

    auto flush = [&]() {
        if (!curMesh.faces.empty()) {
            curMesh.recomputeNormals();
            uint32_t id = outScene.addPrimitive(PrimitiveType::Cube, curName);
            if (auto* o = outScene.findObject(id)) {
                o->baseMesh = std::move(curMesh);
                o->markDirty();
                ++addedObjects;
            }
        }
        curMesh = Mesh{};
        localRemap.clear();
    };

    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tok;
        if (!(ss >> tok) || tok.empty() || tok[0] == '#') continue;

        if (tok == "mtllib") {
            std::string rest; std::getline(ss, rest);
            rest = trimStr(rest);
            if (!rest.empty() && !parseMTL(rest)) return false;
        } else if (tok == "usemtl") {
            std::string rest; std::getline(ss, rest);
            rest = trimStr(rest);
            auto it = mtlNameToIdx.find(rest);
            curMatIdx = (it != mtlNameToIdx.end()) ? it->second : 0;
        } else if (tok == "s") {
            std::string val; ss >> val;
            curSmooth = !(val == "off" || val == "0");
            if (curSmooth) curMesh.smoothShading = true;
        } else if (tok == "o" || tok == "g") {
            if (!curMesh.faces.empty()) flush();
            std::getline(ss, curName);
            curName = trimStr(curName);
            if (curName.empty()) curName = "Imported Mesh";
        } else if (tok == "v") {
            std::string sx, sy, sz;
            ss >> sx >> sy >> sz;
            float x = 0, y = 0, z = 0;
            if (parseFloatSafe(sx, x) && parseFloatSafe(sy, y) && parseFloatSafe(sz, z)) {
                globalVerts.push_back({x, y, z});
            }
        } else if (tok == "vt") {
            std::string su, sv;
            ss >> su >> sv;
            float u = 0, v = 0;
            if (parseFloatSafe(su, u) && parseFloatSafe(sv, v)) {
                globalUVs.push_back({u, v});
            }
        } else if (tok == "vn") {
            Vec3 n;
            if (!(ss >> n.x >> n.y >> n.z) || !n.isFinite()) return false;
            globalNormals.push_back(n);
        } else if (tok == "f") {
            std::vector<uint32_t> fv;
            std::vector<Corner> corners;
            bool explicitAttributes = false;
            std::string item;
            while (ss >> item) {
                size_t s1 = item.find('/');
                std::string vStr = (s1 == std::string::npos) ? item : item.substr(0, s1);
                int idx = 0;
                if (!parseIntSafe(vStr, idx) || idx == 0) continue;
                int realIdx = idx > 0 ? idx - 1 : static_cast<int>(globalVerts.size()) + idx;
                if (realIdx < 0 || realIdx >= static_cast<int>(globalVerts.size())) continue;

                Vec2 uv{0, 0};
                Vec3 normal{};
                if (s1 != std::string::npos) {
                    size_t s2 = item.find('/', s1 + 1);
                    explicitAttributes = true;
                    if (s2!=std::string::npos && s2+1<item.size()) {
                        int id;
                        if (!parseIntSafe(item.substr(s2+1),id) || id==0) return false;
                        int ni = id>0 ? id-1 : static_cast<int>(globalNormals.size())+id;
                        if (ni>=0 && size_t(ni)<globalNormals.size())
                            normal = globalNormals[ni];
                    }
                    std::string tStr = (s2 == std::string::npos) ? item.substr(s1 + 1) : item.substr(s1 + 1, s2 - s1 - 1);
                    int tIdx = 0;
                    if (parseIntSafe(tStr, tIdx) && tIdx != 0) {
                        int realT = tIdx > 0 ? tIdx - 1 : static_cast<int>(globalUVs.size()) + tIdx;
                        if (realT >= 0 && realT < static_cast<int>(globalUVs.size())) uv = globalUVs[static_cast<size_t>(realT)];
                    }
                }

                corners.push_back({uv,normal});
                uint32_t gIdx = static_cast<uint32_t>(realIdx);
                auto it = localRemap.find(gIdx);
                if (it == localRemap.end()) {
                    uint32_t li = curMesh.addVertex(globalVerts[gIdx], false, uv);
                    localRemap[gIdx] = li;
                    fv.push_back(li);
                } else {
                    fv.push_back(it->second);
                }
            }
            if (fv.size() >= 3) {
                uint32_t nfi = curMesh.addFace(fv, curMatIdx, false);
                curMesh.faces[nfi].smooth = curSmooth;
                if (explicitAttributes) curMesh.faces[nfi].corners = std::move(corners);
            }
        }
    }
    flush();
    return addedObjects > 0;
}

// --- glTF 2.0 / GLB ---

std::vector<uint8_t> buildGLB(const Scene& scene) {
    std::vector<uint8_t> bin;
    std::ostringstream json;
    json.imbue(std::locale::classic());
    json << std::setprecision(std::numeric_limits<float>::max_digits10);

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

    json << "{\"asset\":{\"version\":\"2.0\",\"generator\":\"ThumbMesh Studio 2.1.0\"},";

    std::vector<int> textures(scene.materials.size(), -1);
    int imageCount = 0;
    for (size_t i=0; i<scene.materials.size(); ++i) {
        auto image = scene.materials[i].baseColorImage;
        if (!image) continue;
        textures[i] = imageCount++;
        json << (imageCount==1 ? "\"images\":[" : ",");
        int view = pushData(image->bytes.data(), image->bytes.size(),0);
        json << "{\"bufferView\":" << view << ",\"mimeType\":\"" << jsonEscape(image->mime) << "\"}";
    }
    if (imageCount) {
        json << "],\"textures\":[";
        for (int i=0; i<imageCount; ++i) json << (i ? "," : "") << "{\"source\":" << i << "}";
        json << "],";
    }
    // Materials
    json << "\"materials\":[";
    size_t matCount = std::max<size_t>(1, scene.materials.size());
    for (size_t i = 0; i < matCount; ++i) {
        if (i > 0) json << ",";
        Material m = i < scene.materials.size() ? scene.materials[i] : Material{};
        json << "{\"name\":\"" << jsonEscape(m.name) << "\","
             << "\"pbrMetallicRoughness\":{"
             << "\"baseColorFactor\":[" << safeFloat(m.baseColor.x) << "," << safeFloat(m.baseColor.y) << ","
             << safeFloat(m.baseColor.z) << "," << safeFloat(m.baseColor.w) << "],"
             << "\"metallicFactor\":" << safeFloat(m.metallic) << ","
             << "\"roughnessFactor\":" << safeFloat(m.roughness);
        if (i<textures.size() && textures[i]>=0) json << ",\"baseColorTexture\":{\"index\":" << textures[i] << "}";
        json << "}";
        if (m.emissive.lengthSq() > 1e-6f) {
            json << ",\"emissiveFactor\":[" << safeFloat(m.emissive.x) << ","
                 << safeFloat(m.emissive.y) << "," << safeFloat(m.emissive.z) << "]";
        }
        json << "}";
    }
    json << "],";

    // Build indexed deduplicated split-normal meshes for all visible objects
    std::vector<std::string> meshJsons;
    std::unordered_map<uint32_t, int> objIdToNodeIdx;
    struct NodeRecord {
        uint32_t objId;
        std::string name;
        int meshIdx;
        Vec3 t;
        Quat r;
        Vec3 s;
        std::vector<int> children;
    };
    std::vector<NodeRecord> nodes;

    for (const auto& o : scene.objects) {
        if (!o.visible) continue;
        const Mesh& mesh = scene.ensureEvaluated(o.id);
        if (mesh.evaluationFailed) return {};
        SplitRenderMesh split = mesh.buildSplitRenderMesh();
        if (split.indices.empty()) continue;

        // Partition triangles by material index while sharing deduplicated vertices per material primitive
        std::unordered_map<uint32_t, std::vector<size_t>> triByMat;
        for (size_t ti = 0; ti < split.triMaterialIndex.size(); ++ti) {
            triByMat[split.triMaterialIndex[ti]].push_back(ti);
        }

        std::ostringstream mj;
        mj.imbue(std::locale::classic());
        mj << "{\"name\":\"" << jsonEscape(o.name) << "\",\"primitives\":[";
        bool firstPrim = true;

        for (const auto& [matIdx, triList] : triByMat) {
            std::vector<Vec3> positions;
            std::vector<Vec3> normals;
            std::vector<Vec4> tangents;
            std::vector<Vec2> uvs;
            std::vector<uint32_t> indices;
            std::unordered_map<uint32_t, uint32_t> localVertMap;
            AABB box;

            indices.reserve(triList.size() * 3);
            for (size_t ti : triList) {
                for (int k = 0; k < 3; ++k) {
                    uint32_t gvi = split.indices[ti * 3 + static_cast<size_t>(k)];
                    auto it = localVertMap.find(gvi);
                    if (it == localVertMap.end()) {
                        uint32_t lvi = static_cast<uint32_t>(positions.size());
                        const auto& sv = split.vertices[gvi];
                        positions.push_back(sv.pos);
                        normals.push_back(sv.normal);
                        if (std::abs(sv.tangent.w)==1.f) tangents.push_back(sv.tangent);
                        uvs.push_back(sv.uv);
                        box.expand(sv.pos);
                        localVertMap.emplace(gvi, lvi);
                        indices.push_back(lvi);
                    } else {
                        indices.push_back(it->second);
                    }
                }
            }

            int posBV = pushData(positions.data(), positions.size() * sizeof(Vec3), 34962);
            int posAcc = static_cast<int>(accessors.size());
            accessors.push_back({posBV, 5126, positions.size(), "VEC3", true, box.min, box.max});

            int nrmBV = pushData(normals.data(), normals.size() * sizeof(Vec3), 34962);
            int nrmAcc = static_cast<int>(accessors.size());
            accessors.push_back({nrmBV, 5126, normals.size(), "VEC3", false, {}, {}});

            int tanAcc = -1;
            if (tangents.size()==positions.size()) {
                auto bv = pushData(tangents.data(),tangents.size()*sizeof(Vec4),34962);
                tanAcc = static_cast<int>(accessors.size());
                accessors.push_back({bv,5126,tangents.size(),"VEC4",false,{},{}});
            }
            int uvBV = pushData(uvs.data(), uvs.size() * sizeof(Vec2), 34962);
            int uvAcc = static_cast<int>(accessors.size());
            accessors.push_back({uvBV, 5126, uvs.size(), "VEC2", false, {}, {}});

            int idxBV = pushData(indices.data(), indices.size() * sizeof(uint32_t), 34963);
            int idxAcc = static_cast<int>(accessors.size());
            accessors.push_back({idxBV, 5125, indices.size(), "SCALAR", false, {}, {}});

            if (!firstPrim) mj << ",";
            firstPrim = false;
            uint32_t clampedMat = std::min<uint32_t>(matIdx, static_cast<uint32_t>(matCount - 1));
            mj << "{\"attributes\":{\"POSITION\":" << posAcc << ",\"NORMAL\":" << nrmAcc;
            if (tanAcc>=0) mj << ",\"TANGENT\":" << tanAcc;
            mj << ",\"TEXCOORD_0\":" << uvAcc << "},\"indices\":" << idxAcc
               << ",\"material\":" << clampedMat << "}";
        }
        mj << "]}";
        int meshIdx = static_cast<int>(meshJsons.size());
        meshJsons.push_back(mj.str());

        int nodeIdx = static_cast<int>(nodes.size());
        objIdToNodeIdx[o.id] = nodeIdx;
        nodes.push_back({o.id, o.name, meshIdx, o.position, Quat::fromEulerDegrees(o.rotationDeg), o.scale, {}});
    }

    if (nodes.empty()) return {};
    // Keep transform-only ancestors to preserve nonuniform scale followed by rotation.
    for (size_t i=0; i<nodes.size(); ++i) {
        const auto* child = scene.findObject(nodes[i].objId);
        if (!child || !child->parentId || objIdToNodeIdx.count(child->parentId)) continue;
        auto parent = scene.findObject(child->parentId);
        if (!parent) return {};
        objIdToNodeIdx[parent->id] = static_cast<int>(nodes.size());
        nodes.push_back({parent->id,parent->name,-1,parent->position,Quat::fromEulerDegrees(parent->rotationDeg),parent->scale,{}});
    }
    std::vector<int> rootNodes;
    for (size_t ni = 0; ni < nodes.size(); ++ni) {
        const SceneObject* o = scene.findObject(nodes[ni].objId);
        if (o && o->parentId != 0 && objIdToNodeIdx.count(o->parentId)) {
            int pNode = objIdToNodeIdx[o->parentId];
            nodes[static_cast<size_t>(pNode)].children.push_back(static_cast<int>(ni));
        } else {
            if (o && o->parentId != 0) {
                // Parent wasn't exported -> promote to root with exact world TRS!
                scene.worldMatrix(o->id).decomposeTRS(nodes[ni].t, nodes[ni].r, nodes[ni].s);
            }
            rootNodes.push_back(static_cast<int>(ni));
        }
    }

    json << "\"meshes\":[";
    for (size_t i = 0; i < meshJsons.size(); ++i) { if (i > 0) json << ","; json << meshJsons[i]; }
    json << "],\"nodes\":[";
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (i > 0) json << ",";
        const auto& n = nodes[i];
        json << "{\"name\":\"" << jsonEscape(n.name) << "\"";
        if (n.meshIdx>=0) json << ",\"mesh\":" << n.meshIdx;
        json << ",\"translation\":[" << safeFloat(n.t.x) << "," << safeFloat(n.t.y) << "," << safeFloat(n.t.z) << "]"
             << ",\"rotation\":[" << safeFloat(n.r.x) << "," << safeFloat(n.r.y) << "," << safeFloat(n.r.z) << "," << safeFloat(n.r.w) << "]"
             << ",\"scale\":[" << safeFloat(n.s.x) << "," << safeFloat(n.s.y) << "," << safeFloat(n.s.z) << "]";
        if (!n.children.empty()) {
            json << ",\"children\":[";
            for (size_t c = 0; c < n.children.size(); ++c) {
                if (c > 0) json << ",";
                json << n.children[c];
            }
            json << "]";
        }
        json << "}";
    }
    json << "],\"scenes\":[{\"nodes\":[";
    for (size_t i = 0; i < rootNodes.size(); ++i) { if (i > 0) json << ","; json << rootNodes[i]; }
    json << "]}],\"scene\":0,";

    json << "\"bufferViews\":[";
    for (size_t i = 0; i < views.size(); ++i) {
        if (i > 0) json << ",";
        json << "{\"buffer\":0,\"byteOffset\":" << views[i].offset
             << ",\"byteLength\":" << views[i].length;
        if (views[i].target) json << ",\"target\":" << views[i].target;
        json << "}";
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
            json << ",\"min\":[" << safeFloat(a.minV.x) << "," << safeFloat(a.minV.y) << "," << safeFloat(a.minV.z) << "]"
                 << ",\"max\":[" << safeFloat(a.maxV.x) << "," << safeFloat(a.maxV.y) << "," << safeFloat(a.maxV.z) << "]";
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

    writeU32(glb, 0x46546C67u); // "glTF"
    writeU32(glb, 2u);
    writeU32(glb, totalLen);

    writeU32(glb, static_cast<uint32_t>(jsonStr.size()));
    writeU32(glb, 0x4E4F534Au); // "JSON"
    writeBytes(glb, jsonStr.data(), jsonStr.size());

    writeU32(glb, static_cast<uint32_t>(bin.size()));
    writeU32(glb, 0x004E4942u); // "BIN\0"
    writeBytes(glb, bin.data(), bin.size());

    return glb;
}

bool exportGLB(const Scene& scene, const std::string& glbPath) {
    auto bytes = buildGLB(scene);
    return !bytes.empty() && writeFileAtomic(glbPath, bytes.data(), bytes.size());
}

bool importGLB(const std::string& glbPath, Scene& outScene, bool append) {
    std::ifstream in(glbPath, std::ios::binary | std::ios::ate);
    if (!in) return false;
    auto fSize = in.tellg();
    if (fSize < 20 || fSize > 256 * 1024 * 1024) return false;
    std::vector<uint8_t> data(static_cast<size_t>(fSize));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(data.data()), fSize);
    if (!in.good()) return false;

    Reader r(data.data(), data.size());
    uint32_t magic = 0, version = 0, length = 0;
    if (!r.readU32(magic) || magic != 0x46546C67u || !r.readU32(version) || version != 2 || !r.readU32(length)) {
        return false;
    }

    std::string jsonStr;
    std::vector<uint8_t> bin;
    while (r.remaining() >= 8) {
        uint32_t chunkLen = 0, chunkType = 0;
        if (!r.readU32(chunkLen) || !r.readU32(chunkType)) break;
        if (chunkLen > r.remaining()) return false;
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

    std::vector<std::vector<uint8_t>> buffers;
    buffers.push_back(std::move(bin));
    return importGLTFJsonAndBuffers(root, buffers, outScene, append);
}

bool importGLTF(const std::string& gltfPath, Scene& outScene, bool append) {
    std::ifstream in(gltfPath, std::ios::binary | std::ios::ate);
    if (!in) return false;
    auto fSize = in.tellg();
    if (fSize <= 2 || fSize > 64 * 1024 * 1024) return false;
    std::string jsonStr(static_cast<size_t>(fSize), '\0');
    in.seekg(0);
    in.read(jsonStr.data(), fSize);
    if (!in.good()) return false;

    JsonVal root;
    JsonParser parser(jsonStr);
    if (!parser.parse(root) || root.type != JsonVal::Object) return false;

    std::vector<std::vector<uint8_t>> buffers;
    std::filesystem::path baseDir = std::filesystem::path(gltfPath).parent_path();
    if (const auto* bufs = root.get("buffers"); bufs && bufs->type == JsonVal::Array) {
        for (const auto& bv : bufs->arr) {
            std::vector<uint8_t> bytes;
            std::string uri = bv.get("uri") ? bv.get("uri")->asStr() : "";
            if (uri.rfind("data:", 0) == 0) {
                size_t comma = uri.find(',');
                if (comma != std::string::npos) {
                    bytes = decodeBase64(uri.substr(comma + 1));
                }
            } else if (!uri.empty()) {
                std::ifstream binIn(baseDir / uri, std::ios::binary | std::ios::ate);
                if (binIn) {
                    auto bSize = binIn.tellg();
                    if (bSize > 0 && bSize < 256 * 1024 * 1024) {
                        bytes.resize(static_cast<size_t>(bSize));
                        binIn.seekg(0);
                        binIn.read(reinterpret_cast<char*>(bytes.data()), bSize);
                    }
                }
            }
            buffers.push_back(std::move(bytes));
        }
    }
    return importGLTFJsonAndBuffers(root, buffers, outScene, append);
}

bool importGLTFOrGLB(const std::string& path, Scene& outScene, bool append) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char hdr[4]{};
    in.read(hdr, 4);
    in.close();
    if (std::memcmp(hdr, "glTF", 4) == 0) return importGLB(path, outScene, append);
    return importGLTF(path, outScene, append);
}

// --- Binary & ASCII STL ---

bool exportSTL(const Scene& scene, const std::string& stlPath, bool binary) {
    struct WorldTri { Vec3 n, a, b, c; };
    std::vector<WorldTri> allTris;

    for (const auto& o : scene.objects) {
        if (!o.visible) continue;
        const Mesh& mesh = scene.ensureEvaluated(o.id);
        if (mesh.evaluationFailed) return false;
        auto tris = mesh.triangulate();
        Mat4 w = Mat4::scale({1000,1000,1000}) * scene.worldMatrix(o.id);
        bool flip = (w.determinant3x3() < 0.0f);
        for (const auto& t : tris) {
            Vec3 p0 = w.transformPoint(mesh.vertices[t.v0].pos);
            Vec3 p1 = w.transformPoint(mesh.vertices[t.v1].pos);
            Vec3 p2 = w.transformPoint(mesh.vertices[t.v2].pos);
            if (flip) std::swap(p1, p2);
            Vec3 n = (p1 - p0).cross(p2 - p0).normalized({0, 1, 0});
            allTris.push_back({n, p0, p1, p2});
        }
    }

    if (allTris.empty()) return false;
    if (binary) {
        std::vector<uint8_t> buf;
        buf.reserve(84 + allTris.size() * 50);
        char header[80]{};
        std::string hdrTxt = "ThumbMesh Studio Binary STL (mm)";
        std::memcpy(header, hdrTxt.data(), std::min<size_t>(hdrTxt.size(), 80));
        writeBytes(buf, header, 80);
        writeU32(buf, static_cast<uint32_t>(allTris.size()));
        for (const auto& t : allTris) {
            writeVec3(buf, t.n);
            writeVec3(buf, t.a);
            writeVec3(buf, t.b);
            writeVec3(buf, t.c);
            uint16_t attr = 0;
            writeBytes(buf, &attr, 2);
        }
        return writeFileAtomic(stlPath, buf.data(), buf.size());
    } else {
        std::ostringstream ss;
        ss.imbue(std::locale::classic());
        ss << "solid " << scene.name << "\n";
        for (const auto& t : allTris) {
            ss << "  facet normal " << safeFloat(t.n.x) << " " << safeFloat(t.n.y) << " " << safeFloat(t.n.z) << "\n"
               << "    outer loop\n"
               << "      vertex " << safeFloat(t.a.x) << " " << safeFloat(t.a.y) << " " << safeFloat(t.a.z) << "\n"
               << "      vertex " << safeFloat(t.b.x) << " " << safeFloat(t.b.y) << " " << safeFloat(t.b.z) << "\n"
               << "      vertex " << safeFloat(t.c.x) << " " << safeFloat(t.c.y) << " " << safeFloat(t.c.z) << "\n"
               << "    endloop\n"
               << "  endfacet\n";
        }
        ss << "endsolid " << scene.name << "\n";
        std::string txt = ss.str();
        return writeFileAtomic(stlPath, txt.data(), txt.size());
    }
}

bool importSTL(const std::string& stlPath, Scene& outScene, bool append) {
    std::ifstream in(stlPath, std::ios::binary | std::ios::ate);
    if (!in) return false;
    auto fSize = in.tellg();
    if (fSize < 15 || fSize > 256 * 1024 * 1024) return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(fSize));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(bytes.data()), fSize);
    if (!in.good()) return false;

    Mesh built;
    bool isBinary = false;
    if (bytes.size() >= 84) {
        uint32_t triCount = 0;
        std::memcpy(&triCount, bytes.data() + 80, 4);
        if (static_cast<size_t>(triCount) * 50 + 84 == bytes.size()) {
            isBinary = true;
            built.vertices.reserve(triCount * 3);
            built.faces.reserve(triCount);
            Reader r(bytes.data() + 84, bytes.size() - 84);
            for (uint32_t i = 0; i < triCount; ++i) {
                Vec3 n, a, b, c;
                uint16_t attr = 0;
                if (!r.readVec3(n) || !r.readVec3(a) || !r.readVec3(b) || !r.readVec3(c) || !r.readBytes(&attr, 2)) {
                    break;
                }
                uint32_t i0 = built.addVertex(a);
                uint32_t i1 = built.addVertex(b);
                uint32_t i2 = built.addVertex(c);
                built.addFace({i0, i1, i2}, 0, false);
            }
        }
    }

    if (!isBinary) {
        // ASCII STL
        std::string txt(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        std::istringstream ss(txt);
        std::string tok;
        std::vector<Vec3> loopVerts;
        while (ss >> tok) {
            if (tok == "vertex") {
                std::string sx, sy, sz;
                ss >> sx >> sy >> sz;
                float x = 0, y = 0, z = 0;
                if (parseFloatSafe(sx, x) && parseFloatSafe(sy, y) && parseFloatSafe(sz, z)) {
                    loopVerts.push_back({x, y, z});
                }
            } else if (tok == "endloop") {
                if (loopVerts.size() >= 3) {
                    std::vector<uint32_t> fv;
                    for (const auto& p : loopVerts) fv.push_back(built.addVertex(p));
                    built.addFace(fv, 0, false);
                }
                loopVerts.clear();
            }
        }
    }

    if (built.faces.empty()) return false;
    for (auto& vertex : built.vertices) vertex.pos = vertex.pos * 0.001f;
    ops::weldAllByDistance(built, 1e-7f);
    ops::quadrangulateSelection(built, 1.5f);
    built.projectUVs(UVProjection::Box, 1.0f);
    built.recomputeNormals();

    if (!append) {
        outScene.clear();
        outScene.addMaterial("Imported STL", {0.78f, 0.80f, 0.85f, 1.0f}, 0.10f, 0.42f);
    }
    std::string stem = std::filesystem::path(stlPath).stem().string();
    uint32_t id = outScene.addPrimitive(PrimitiveType::Cube, stem.empty() ? "STL Model" : stem);
    if (auto* o = outScene.findObject(id)) {
        o->baseMesh = std::move(built);
        o->markDirty();
    }
    return true;
}

static bool importCandidate(const std::string& path, Scene& outScene, bool append) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    auto fSize = in.tellg();
    if (fSize < 8) return false;
    size_t sniffLen = std::min<size_t>(static_cast<size_t>(fSize), 128);
    std::vector<uint8_t> head(sniffLen);
    in.seekg(0);
    in.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(sniffLen));
    in.close();

    // 1. Binary GLB magic ("glTF")
    if (sniffLen >= 4 && std::memcmp(head.data(), "glTF", 4) == 0) {
        return importGLB(path, outScene, append);
    }

    // 2. JSON glTF (starts with '{' after optional whitespace/BOM)
    size_t p = 0;
    if (sniffLen >= 3 && head[0] == 0xEF && head[1] == 0xBB && head[2] == 0xBF) p = 3;
    while (p < sniffLen && std::isspace(head[p])) ++p;
    if (p < sniffLen && head[p] == '{') {
        return importGLTF(path, outScene, append);
    }

    // 3. Binary STL exact byte size check
    if (fSize >= 84 && sniffLen >= 84) {
        uint32_t triCount = 0;
        std::memcpy(&triCount, head.data() + 80, 4);
        if (static_cast<size_t>(triCount) * 50 + 84 == static_cast<size_t>(fSize)) {
            return importSTL(path, outScene, append);
        }
    }

    // 4. ASCII STL ("solid" + "facet" or ".stl" extension)
    std::string lower = path;
    for (auto& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lower.ends_with(".stl")) {
        return importSTL(path, outScene, append);
    }
    if (p + 5 <= sniffLen && std::memcmp(head.data() + p, "solid", 5) == 0) {
        if (importSTL(path, outScene, append)) return true;
    }

    // 5. OBJ fallback
    return importOBJ(path, outScene, append);
}

bool importModel(const std::string& path, Scene& outScene, bool append) {
    Scene candidate;
    candidate.evaluationBudgetBytes = outScene.evaluationBudgetBytes;
    if (append) candidate = outScene;
    if (!importCandidate(path, candidate, append)) return false;
    outScene = std::move(candidate);
    return true;
}

} // namespace tmesh::io
