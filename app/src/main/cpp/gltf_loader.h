#pragma once
#include "mesh_gen.h"
#include <android/asset_manager.h>
#include <string>
#include <vector>
#include <cstdint>

struct GltfMaterial {
    Vec4 baseColorFactor{0.8f, 0.8f, 0.8f, 1.0f};
    float metallicFactor = 0.0f;
    float roughnessFactor = 0.5f;
};

struct GltfModel {
    std::vector<MeshData> meshes;
    std::vector<GltfMaterial> materials;
    bool loaded = false;
};

class GltfLoader {
public:
    static GltfModel loadGLBFromAsset(AAssetManager* mgr, const std::string& assetPath);
    static GltfModel loadGLBFromMemory(const uint8_t* data, size_t size);
};
