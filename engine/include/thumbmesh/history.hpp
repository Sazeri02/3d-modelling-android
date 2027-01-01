#pragma once

#include "thumbmesh/scene.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace tmesh {

struct HistoryEntry {
    std::string label;
    std::vector<uint8_t> snapshot; // compact binary .tmesh state
};

// Undo/Redo history stack supporting 128+ steps and disk persistence.
class History {
public:
    explicit History(size_t maxSteps = 128);

    void clear();
    void push(const Scene& scene, const std::string& label);

    bool canUndo() const;
    bool canRedo() const;

    bool undo(Scene& scene);
    bool redo(Scene& scene);

    size_t count() const { return entries_.size(); }
    int cursor() const { return cursor_; }
    std::string currentLabel() const;

    bool saveToFile(const std::string& path) const;
    bool loadFromFile(const std::string& path);

private:
    size_t maxSteps_ = 128;
    std::vector<HistoryEntry> entries_;
    int cursor_ = -1;
};

} // namespace tmesh
