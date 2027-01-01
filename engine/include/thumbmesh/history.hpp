#pragma once

#include "thumbmesh/scene.hpp"

#include <cstdint>
#include <string>
#include <memory>
#include <optional>
#include <vector>

namespace tmesh {

struct HistoryEntry {
    std::string label;
    // Save workers retain an immutable version while editing continues.
    std::shared_ptr<const std::vector<uint8_t>> compressedSnapshot;
};

// Compressed, memory-budgeted Undo/Redo history stack supporting 128+ steps and crash-safe persistence.
class History {
public:
    explicit History(size_t maxSteps = 128, size_t maxMemoryBytes = 32 * 1024 * 1024);

    void clear();
    void push(const Scene& scene, const std::string& label);

    // Pass nullopt to freeze rotation and scale, or an origin mode to move the origin.
    bool bakeAndTransform(Scene& scene, std::optional<OriginMode> origin);

    bool canUndo() const;
    bool canRedo() const;

    bool undo(Scene& scene);
    bool redo(Scene& scene);

    size_t count() const { return entries_.size(); }
    int cursor() const { return cursor_; }
    size_t memoryUsageBytes() const;
    std::string currentLabel() const;
    std::string undoLabel() const;
    std::string redoLabel() const;

    // Embed the undo cursor with exactly the scene that will be published.
    bool readCurrent(std::vector<uint8_t>& scene) const;
    bool matches(const std::vector<uint8_t>& scene) const;
    // Bind a separately read history to its original on-disk scene.
    bool attachToSnapshot(const std::vector<uint8_t>& snapshot);
    void synchronize(const std::vector<uint8_t>& scene);
    std::vector<uint8_t> encode() const;
    bool decode(const std::vector<uint8_t>& bytes);
    bool saveToFile(const std::string& path) const;
    bool loadFromFile(const std::string& path);

private:
    void enforceBudget();
    bool verifyCursor(const Scene& scene);
    bool detached_ = false;

    size_t maxSteps_ = 128;
    size_t maxMemoryBytes_ = 32 * 1024 * 1024;
    std::vector<HistoryEntry> entries_;
    int cursor_ = -1;
};

} // namespace tmesh
