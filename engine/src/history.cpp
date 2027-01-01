#include "thumbmesh/history.hpp"
#include "thumbmesh/io.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>

namespace tmesh {

History::History(size_t maxSteps, size_t maxMemoryBytes)
    : maxSteps_(maxSteps > 0 ? maxSteps : 64),
      maxMemoryBytes_(maxMemoryBytes) {}

void History::clear() {
    detached_ = false;
    entries_.clear();
    cursor_ = -1;
}

size_t History::memoryUsageBytes() const {
    size_t total = 0;
    for (const auto& e : entries_) {
        total += e.label.size() + e.compressedSnapshot->size();
    }
    return total;
}

void History::enforceBudget() {
    while (entries_.size() > maxSteps_) {
        entries_.erase(entries_.begin());
        if (cursor_ > 0) --cursor_;
    }
    while (!entries_.empty() && memoryUsageBytes() > maxMemoryBytes_) {
        if (cursor_ == 0 && entries_.size() > 1) {
            entries_.pop_back();
            continue;
        }
        entries_.erase(entries_.begin());
        if (cursor_ > 0) --cursor_;
    }
    if (entries_.empty()) cursor_ = -1;
    else cursor_ = std::clamp(cursor_, 0, static_cast<int>(entries_.size()) - 1);
}

void History::push(const Scene& scene, const std::string& label) {
    if (scene.session.active) return;
    if (cursor_ + 1 < static_cast<int>(entries_.size())) {
        entries_.erase(entries_.begin() + cursor_ + 1, entries_.end());
    }

    auto raw = io::serializeScene(scene);
    HistoryEntry entry;
    if (raw.size() > io::maxSceneBytes) {
        clear();
        return;
    }
    entry.label = label.size() <= 1024 ? label : "Edit";
    entry.compressedSnapshot = std::make_shared<const std::vector<uint8_t>>(io::compressBytes(raw.data(), raw.size()));
    entries_.push_back(std::move(entry));
    cursor_ = static_cast<int>(entries_.size()) - 1;
    enforceBudget();
}

// The displayed stack and its transform are one edit. Keep the authored mesh
// by move and share existing immutable history entries until both snapshots fit.
bool History::bakeAndTransform(Scene& scene, std::optional<OriginMode> origin) {
    auto* obj = scene.activeObject();
    if (!obj || obj->locked || scene.session.active || obj->modifiers.empty()) return false;
    for (const auto& step : obj->modifiers) if (!step.enabled) return false;
    const auto& result = scene.ensureEvaluated(obj->id);
    if (result.evaluationFailed || result.vertices.empty()) return false;

    History next = *this;
    {
        const auto before = io::serializeScene(scene);
        if (before.empty() || before.size() > io::maxSceneBytes) return false;
        next.synchronize(before);
        if (next.cursor_ < 0) return false;
        next.detached_ = false;
    }
    struct Transform {
        SceneObject* node;
        Vec3 position, rotation, scale;
    };
    std::vector<Transform> saved;
    for (auto& node : scene.objects) {
        if (node.id == obj->id || node.parentId == obj->id)
            saved.push_back({&node, node.position, node.rotationDeg, node.scale});
    }
    Mesh base = std::move(obj->baseMesh);
    auto modifiers = std::move(obj->modifiers);
    obj->modifiers.clear();
    obj->baseMesh = std::move(obj->evaluatedMesh);
    obj->baseMesh.tagSourceFaces();
    obj->markDirty();

    const bool applied = origin ? scene.setOrigin(obj->id, *origin) : scene.applyTransforms(obj->id);
    if (applied) {
        next.push(scene, origin ? "Bake and Set Origin" : "Bake and Freeze");
        if (next.canUndo()) {
            *this = std::move(next);
            return true;
        }
    }
    obj->baseMesh = std::move(base);
    obj->modifiers = std::move(modifiers);
    for (const auto& entry : saved) {
        entry.node->position = entry.position;
        entry.node->rotationDeg = entry.rotation;
        entry.node->scale = entry.scale;
    }
    scene.markObjectAndDependentsDirty(obj->id);
    return false;
}

bool History::canUndo() const {
    return cursor_ > 0 && cursor_ < static_cast<int>(entries_.size());
}

bool History::canRedo() const {
    return cursor_ >= 0 && cursor_ + 1 < static_cast<int>(entries_.size());
}

bool History::verifyCursor(const Scene& scene) {
    if (!detached_) return true;
    detached_ = false;
    if (matches(io::serializeScene(scene))) return true;
    clear();
    push(scene, "Recovered");
    return false;
}

bool History::undo(Scene& scene) {
    if (!verifyCursor(scene) || !canUndo()) return false;
    int prevCursor = cursor_;
    --cursor_;
    const auto& comp = *entries_[static_cast<size_t>(cursor_)].compressedSnapshot;
    std::vector<uint8_t> raw;
    if (!io::decompressBytes(comp.data(), comp.size(), raw) ||
        !io::deserializeScene(raw.data(), raw.size(), scene)) {
        cursor_ = prevCursor;
        return false;
    }
    return true;
}

bool History::redo(Scene& scene) {
    if (!verifyCursor(scene) || !canRedo()) return false;
    int prevCursor = cursor_;
    ++cursor_;
    const auto& comp = *entries_[static_cast<size_t>(cursor_)].compressedSnapshot;
    std::vector<uint8_t> raw;
    if (!io::decompressBytes(comp.data(), comp.size(), raw) ||
        !io::deserializeScene(raw.data(), raw.size(), scene)) {
        cursor_ = prevCursor;
        return false;
    }
    return true;
}

std::string History::currentLabel() const {
    if (cursor_ >= 0 && cursor_ < static_cast<int>(entries_.size())) {
        return entries_[static_cast<size_t>(cursor_)].label;
    }
    return "";
}

std::string History::undoLabel() const {
    return canUndo() ? entries_[static_cast<size_t>(cursor_)].label : "";
}

std::string History::redoLabel() const {
    return canRedo() ? entries_[static_cast<size_t>(cursor_ + 1)].label : "";
}

bool History::readCurrent(std::vector<uint8_t>& scene) const {
    if (cursor_ < 0 || cursor_ >= static_cast<int>(entries_.size())) return false;
    const auto& compressed = *entries_[cursor_].compressedSnapshot;
    return io::decompressBytes(compressed.data(), compressed.size(), scene);
}

bool History::matches(const std::vector<uint8_t>& scene) const {
    std::vector<uint8_t> bytes;
    return readCurrent(bytes) && bytes == scene;
}

bool History::attachToSnapshot(const std::vector<uint8_t>& snapshot) {
    if (!matches(snapshot)) return false;
    // Re-encoding a migrated scene uses the current format. Comparing that
    // encoding to the legacy cursor on first undo would discard a valid stack.
    detached_ = false;
    return true;
}

void History::synchronize(const std::vector<uint8_t>& scene) {
    if (cursor_ < 0) {
        entries_.push_back({"Opened", {}});
        cursor_ = 0;
    }
    entries_[cursor_].compressedSnapshot = std::make_shared<const std::vector<uint8_t>>(io::compressBytes(scene.data(), scene.size()));
    enforceBudget();
}

bool History::saveToFile(const std::string& path) const {
    const auto buf = encode();
    return io::writeFileAtomic(path, buf.data(), buf.size());
}

std::vector<uint8_t> History::encode() const {
    std::vector<uint8_t> buf;
    buf.reserve(4096);
    auto append = [&](const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        buf.insert(buf.end(), b, b + n);
    };

    const char magic[4] = {'T', 'H', 'S', '2'}; // v2 compressed + CRC32
    append(magic, 4);
    uint32_t count = static_cast<uint32_t>(entries_.size());
    int32_t cur = static_cast<int32_t>(cursor_);
    append(&count, sizeof(count));
    append(&cur, sizeof(cur));
    for (const auto& e : entries_) {
        uint32_t lLen = static_cast<uint32_t>(e.label.size());
        uint32_t sLen = static_cast<uint32_t>(e.compressedSnapshot->size());
        append(&lLen, sizeof(lLen));
        if (lLen > 0) append(e.label.data(), lLen);
        append(&sLen, sizeof(sLen));
        if (sLen > 0) append(e.compressedSnapshot->data(), sLen);
    }
    uint32_t checksum = io::crc32(buf.data(), buf.size());
    append(&checksum, sizeof(checksum));
    return buf;
}

bool History::loadFromFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    auto fSize = in.tellg();
    if (fSize < 12 || fSize > 256 * 1024 * 1024) return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(fSize));
    in.seekg(0, std::ios::beg);
    in.read(reinterpret_cast<char*>(bytes.data()), fSize);
    if (!in.good()) return false;

    if (!decode(bytes)) return false;
    detached_ = true;
    return true;
}

bool History::decode(const std::vector<uint8_t>& bytes) {
    if (bytes.size() < 12) return false;
    bool isV2 = (std::memcmp(bytes.data(), "THS2", 4) == 0);
    bool isV1 = (std::memcmp(bytes.data(), "THST", 4) == 0);
    if (!isV2 && !isV1) return false;

    size_t payloadSize = bytes.size();
    if (isV2) {
        if (bytes.size() < 16) return false;
        uint32_t storedCrc = 0;
        std::memcpy(&storedCrc, bytes.data() + bytes.size() - 4, 4);
        payloadSize = bytes.size() - 4;
        if (io::crc32(bytes.data(), payloadSize) != storedCrc) return false;
    }

    size_t pos = 4;
    auto readBytes = [&](void* dst, size_t n) -> bool {
        if (pos + n > payloadSize) return false;
        std::memcpy(dst, bytes.data() + pos, n);
        pos += n;
        return true;
    };

    uint32_t count = 0;
    int32_t cur = -1;
    if (!readBytes(&count, 4) || !readBytes(&cur, 4)) return false;
    if (count > 512) return false;
    if (count == 0) {
        detached_ = false;
        entries_.clear();
        cursor_ = -1;
        return true;
    }
    if (cur < -1 || cur >= static_cast<int32_t>(count)) return false;

    std::vector<HistoryEntry> loaded;
    loaded.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t lLen = 0, sLen = 0;
        if (!readBytes(&lLen, 4) || lLen > 1024) return false;
        HistoryEntry e;
        e.label.resize(lLen);
        if (lLen > 0 && !readBytes(e.label.data(), lLen)) return false;
        if (!readBytes(&sLen, 4) || sLen > 64 * 1024 * 1024) return false;
        std::vector<uint8_t> snap(sLen);
        if (sLen > 0 && !readBytes(snap.data(), sLen)) return false;
        if (isV2) {
            e.compressedSnapshot = std::make_shared<const std::vector<uint8_t>>(std::move(snap));
        } else {
            // Upgrade v1 uncompressed snapshot cleanly
            e.compressedSnapshot = std::make_shared<const std::vector<uint8_t>>(io::compressBytes(snap.data(), snap.size()));
        }
        loaded.push_back(std::move(e));
    }

    if (pos != payloadSize) return false;
    entries_ = std::move(loaded);
    cursor_ = std::clamp<int>(cur, 0, static_cast<int>(entries_.size()) - 1);
    enforceBudget();
    return true;
}

} // namespace tmesh
