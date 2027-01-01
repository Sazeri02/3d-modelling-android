#pragma once
#include "thumbmesh/mesh.hpp"

namespace tmesh {

// A separate, bounded inspection of the actual triangles. "Clear" is local to
// these tests on one object, not a statement of manufacturing suitability.
enum class SurfaceStatus : int {
    Incomplete = 0, Clear = 1, Open = 2, BadEdge = 3, SplitFan = 4,
    Degenerate = 5, Contact = 6, Winding = 7, Limit = 8, Changed = 9
};
struct SurfaceReport {
    SurfaceStatus status = SurfaceStatus::Incomplete;
    // 1-based evaluated face numbers, or zero if not applicable.
    uint32_t first = 0, second = 0, shells = 0;
};

bool withinSurfaceLimits(const Mesh& mesh);
SurfaceReport inspectSurface(const Mesh& mesh);
// For connected components whose faces are already consistently directed.
// Collect corrections first so an incomplete check cannot partly flip a mesh.
bool orientClosedShells(Mesh& mesh, uint32_t& flippedCount);

} // namespace tmesh
