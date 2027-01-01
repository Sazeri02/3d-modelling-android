#include "thumbmesh/history.hpp"
#include "thumbmesh/io.hpp"

#include <cstring>
#include <fstream>

namespace tmesh {

History::History(size_t maxSteps) : maxSteps_(maxSteps > 0 ? maxSteps : 64) {}

void History::clear() {
    entries_.clear();
    cursor_ = -1;
}

void History::push(const Scene& scene, const std::string& label) {
    // Discard redo tail if branching.
    if (cursor_ + 1 < static_cast<int>(entries_.size())) {
        entries_.erase(entries_.begin() + cursor_ + 1, entries_.end());
    }

    HistoryEntry entry;
    entry.label = label;
    entry.snapshot = io::serializeScene(scene);
    entries_.push_back(std::move(entry));

    if (entries_.size() > maxSteps_) {
        entries_.erase(entries_.begin());
    }
    cursor_ = static_cast<int>(entries_.size()) - 1;
}

bool History::canUndo() const {
    return cursor_ > 0;
}

bool History::canRedo() const {
    return cursor_ >= 0 && cursor_ + 1 < static_cast<int>(entries_.size());
}

bool History::undo(Scene& scene) {
    if (!canUndo()) return false;
    --cursor_;
    const auto& snap = entries_[cursor_].snapshot;
    return io::deserializeScene(snap.data(), snap.size(), scene);
}

bool History::redo(Scene& scene) {
    if (!canRedo()) return false;
    ++cursor_;
    const auto& snap = entries_[cursor_].snapshot;
    return io::deserializeScene(snap.data(), snap.size(), scene);
}

std::string History::currentLabel() const {
    if (cursor_ >= 0 && cursor_ < static_cast<int>(entries_.size())) {
        return entries_[cursor_].label;
    }
    return "";
}

bool History::saveToFile(const std::string& path) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    const char magic[4] = {'T', 'H', 'S', 'T'};
    out.write(magic, 4);
    uint32_t count = static_cast<uint32_t>(entries_.size());
    int32_t cur = static_cast<int32_t>(cursor_);
    out.write(reinterpret_cast<const char*>(&count), sizeof(count));
    out.write(reinterpret_cast<const char*>(&cur), sizeof(cur));
    for (const auto& e : entries_) {
        uint32_t lLen = static_cast<uint32_t>(e.label.size());
        uint32_t sLen = static_cast<uint32_t>(e.snapshot.size());
        out.write(reinterpret_cast<const char*>(&lLen), sizeof(lLen));
        out.write(e.label.data(), lLen);
        out.write(reinterpret_cast<const char*>(&sLen), sizeof(sLen));
        out.write(reinterpret_cast<const char*>(e.snapshot.data()), sLen);
    }
    return out.good();
}

bool History::loadFromFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char magic[4]{};
    in.read(magic, 4);
    if (std::memcmp(magic, "THST", 4) != 0) return false;
    uint32_t count = 0;
    int32_t cur = -1;
    in.read(reinterpret_cast<char*>(&count), sizeof(count));
    in.read(reinterpret_cast<char*>(&cur), sizeof(cur));
    if (count > 512) return false;

    std::vector<HistoryEntry> loaded;
    loaded.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t lLen = 0, sLen = 0;
        in.read(reinterpret_cast<char*>(&lLen), sizeof(lLen));
        if (lLen > 1024) return false;
        HistoryEntry e;
        e.label.resize(lLen);
        in.read(e.label.data(), lLen);
        in.read(reinterpret_cast<char*>(&sLen), sizeof(sLen));
        if (sLen > 64 * 1024 * 1024) return false;
        e.snapshot.resize(sLen);
        in.read(reinterpret_cast<char*>(e.snapshot.data()), sLen);
        if (!in.good()) return false;
        loaded.push_back(std::move(e));
    }
    entries_ = std::move(loaded);
    cursor_ = std::min(cur, static_cast<int>(entries_.size()) - 1);
    return true;
}

} // namespace tmesh
