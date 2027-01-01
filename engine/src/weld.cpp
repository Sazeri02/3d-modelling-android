#include "thumbmesh/ops.hpp"
#include <cmath>
#include <numeric>

namespace tmesh::ops {
namespace {
struct Cell {
    int64_t x, y, z;
    bool operator==(const Cell&) const = default;
};
struct Hash {
    size_t operator()(const Cell& key) const {
        return (static_cast<size_t>(key.x) * 73856093u) ^
               (static_cast<size_t>(key.y) * 19349663u) ^
               (static_cast<size_t>(key.z) * 83492791u);
    }
};
struct Point {
    double x, y, z;
    double squaredDistance(Point other) const {
        double dx=x-other.x, dy=y-other.y, dz=z-other.z;
        return dx*dx + dy*dy + dz*dz;
    }
};
Point transformed(const Mat4& world, Vec3 v) {
    // Translation cancels in differences. Avoid losing a small local offset on
    // objects far from the origin, and never round-trip the stored positions.
    auto component = [&](int i) {
        return double(world.m[i])*v.x + double(world.m[i+4])*v.y + double(world.m[i+8])*v.z;
    };
    return {component(0), component(1), component(2)};
}
}

OpResult weldByDistance(Mesh& mesh, float distance, bool all, const Mat4& world, WeldReport& report) {
    report = {};
    if (!std::isfinite(distance) || distance <= 0) return {false, 0, "Invalid distance"};
    const auto n = mesh.vertices.size();
    if ((all ? n : mesh.selectedVertexCount()) < 2) return {false, 0, "Select 2+ vertices to weld"};
    std::vector<uint32_t> target(n);
    std::iota(target.begin(), target.end(), 0u);
    {
        std::unordered_map<Cell, std::vector<uint32_t>, Hash> grid;
        double radius2 = double(distance)*distance;
        for (uint32_t i = 0; i < n; ++i) {
            auto& v = mesh.vertices[i];
            if (!all && !v.selected) continue;
            Point p = transformed(world, v.pos);
            auto cell = [&](double x) { return std::floor(x / distance); };
            double x=cell(p.x), y=cell(p.y), z=cell(p.z);
            if (!(std::abs(x)<0x1p52 && std::abs(y)<0x1p52 && std::abs(z)<0x1p52))
                return {false, 0, "Unsupported grid precision"};
            Cell key{int64_t(x),int64_t(y),int64_t(z)};
            // Only survivors are indexed. Pick the lowest eligible original
            // index across all cells, matching the old selected-pair ordering.
            for (int dx=-1; dx<=1; ++dx) for (int dy=-1; dy<=1; ++dy) for (int dz=-1; dz<=1; ++dz) {
                auto found = grid.find({key.x+dx,key.y+dy,key.z+dz});
                if (found == grid.end()) continue;
                for (auto j : found->second) {
                    if (j >= target[i]) break;
                    if (p.squaredDistance(transformed(world, mesh.vertices[j].pos)) <= radius2) {
                        target[i] = j;
                        break;
                    }
                }
            }
            if (target[i] == i) grid[key].push_back(i);
            else {
                ++report.merged;
                if (report.examples.size() < 3) report.examples.emplace_back(i, target[i]);
            }
        }
    }
    if (!report.merged) return {false, 0, "No vertices within weld distance"};
    Mesh work = mesh;
    for (uint32_t i=0; i<n; ++i) if (mesh.vertices[i].selected) work.vertices[target[i]].selected = true;
    for (auto& f : work.faces) {
        report.lostCorners += f.verts.size();
        // Preserve UV seams when two vertices have different primary UVs.
        if (f.corners.empty()) {
            for (auto i : f.verts) {
                auto a=mesh.vertices[i].uv, b=mesh.vertices[target[i]].uv;
                if (a.x==b.x && a.y==b.y) continue;
                for (auto j : f.verts) f.corners.push_back(Corner{mesh.vertices[j].uv});
                break;
            }
        }
        for (auto& i : f.verts) i = target[i];
    }
    auto mapped = [&](EdgeKey edge) { return EdgeKey(target[edge.a], target[edge.b]); };
    auto valid = [&](EdgeKey edge) { return edge.a<n && edge.b<n && target[edge.a]!=target[edge.b]; };
    work.sharpEdges.clear();
    work.selectedEdges.clear();
    work.edgeCreases.clear();
    for (auto e : mesh.sharpEdges) if (valid(e)) work.sharpEdges.insert(mapped(e));
    for (auto e : mesh.selectedEdges) if (valid(e)) work.selectedEdges.insert(mapped(e));
    for (auto [e, weight] : mesh.edgeCreases) if (valid(e)) {
        auto& value = work.edgeCreases[mapped(e)];
        value = std::max(value, weight);
    }
    work.compact();
    report.lostVertices = mesh.vertices.size() - work.vertices.size();
    report.lostFaces = mesh.faces.size() - work.faces.size();
    for (const auto& f : work.faces) report.lostCorners -= f.verts.size();
    auto missing = [&](EdgeKey e) { return work.findEdgeIndex(e.a,e.b)<0; };
    std::erase_if(work.selectedEdges, missing);
    std::erase_if(work.sharpEdges, missing);
    std::erase_if(work.edgeCreases, [&](const auto& item) { return missing(item.first); });
    report.lostSharp = mesh.sharpEdges.size() - work.sharpEdges.size();
    report.lostCreases = mesh.edgeCreases.size() - work.edgeCreases.size();
    if (work.faces.empty()) return {false, 0, "Weld would remove the whole mesh"};
    mesh = std::move(work);
    return {true, report.merged, "Welded vertices"};
}

OpResult weldAllByDistance(Mesh& mesh, float distance) {
    WeldReport report;
    return weldByDistance(mesh, distance, true, Mat4::identity(), report);
}
}
