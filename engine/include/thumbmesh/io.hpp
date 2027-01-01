#pragma once

#include "thumbmesh/scene.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace tmesh { class History; }
namespace tmesh::io {
inline constexpr size_t maxSceneBytes = 256u * 1024 * 1024;
inline constexpr size_t maxDocumentBytes = maxSceneBytes + 34u * 1024 * 1024;

// CRC32 (IEEE 802.3) utility & fast lossless byte compression for snapshots.
uint32_t crc32(const uint8_t* data, size_t size);
std::vector<uint8_t> compressBytes(const uint8_t* data, size_t size);
bool decompressBytes(const uint8_t* data, size_t size, std::vector<uint8_t>& out, size_t maxOutBytes = maxSceneBytes);

// Atomic file write helper (unique sibling, file sync, rename and directory sync on POSIX).
bool writeFileAtomic(const std::string& path, const void* data, size_t size);

// Native .tmesh binary serialization (v4 little-endian + CRC32, also reads v1 and v2).
std::vector<uint8_t> serializeScene(const Scene& scene);
bool deserializeScene(const uint8_t* data, size_t size, Scene& outScene);
bool saveProject(const Scene& scene, const std::string& path);
// The application stores a v4 scene and a checked history in one atomic v3 file.
bool saveDocument(const std::vector<uint8_t>& scene, History history, const std::string& path);
bool loadProject(const std::string& path, Scene& outScene, History* history = nullptr,
                 bool* historyDiscarded = nullptr);

// Wavefront OBJ + MTL export & import (preserves quads/n-gons, UVs, smooth groups, MTL materials).
bool exportOBJ(const Scene& scene, const std::string& objPath);
bool importOBJ(const std::string& objPath, Scene& outScene, bool append = false);

// glTF 2.0 (.glb & .gltf) export & import (indexed split normals, UVs, PBR, full node hierarchy & transforms).
std::vector<uint8_t> buildGLB(const Scene& scene);
bool exportGLB(const Scene& scene, const std::string& glbPath);
bool importGLB(const std::string& glbPath, Scene& outScene, bool append = false);
bool importGLTF(const std::string& gltfPath, Scene& outScene, bool append = false);
bool importGLTFOrGLB(const std::string& path, Scene& outScene, bool append = false);

// Binary & ASCII STL export & import (3D-printing ready).
bool exportSTL(const Scene& scene, const std::string& stlPath, bool binary = true);
bool importSTL(const std::string& stlPath, Scene& outScene, bool append = false);

// Unified auto-detecting importer (sniffs magic bytes first, then extension).
bool importModel(const std::string& path, Scene& outScene, bool append = false);

} // namespace tmesh::io
