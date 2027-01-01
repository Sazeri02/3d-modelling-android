#pragma once

#include "thumbmesh/scene.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace tmesh::io {

// Native .tmesh binary serialization (also used for compact history snapshots).
std::vector<uint8_t> serializeScene(const Scene& scene);
bool deserializeScene(const uint8_t* data, size_t size, Scene& outScene);
bool saveProject(const Scene& scene, const std::string& path);
bool loadProject(const std::string& path, Scene& outScene);

// Wavefront OBJ + MTL export & import (preserves quads/n-gons!).
bool exportOBJ(const Scene& scene, const std::string& objPath);
bool importOBJ(const std::string& objPath, Scene& outScene, bool append = false);

// glTF 2.0 binary (.glb) export & import (PBR metallic-roughness swatches, multi-node TRS).
std::vector<uint8_t> buildGLB(const Scene& scene);
bool exportGLB(const Scene& scene, const std::string& glbPath);
bool importGLB(const std::string& glbPath, Scene& outScene, bool append = false);
bool importGLTFOrGLB(const std::string& path, Scene& outScene, bool append = false);

} // namespace tmeshesh::io
