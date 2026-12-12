#include "gltf_loader.h"
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <algorithm>

namespace {

struct JsonSpan {
    const char* s = nullptr;
    size_t len = 0;
};

// Minimal, zero-dependency JSON scanner for glTF 2.0 JSON chunk
std::string extractJsonStringField(const std::string& obj, const std::string& key) {
    std::string pat = "\"" + key + "\"";
    size_t p = obj.find(pat);
    if (p == std::string::npos) return "";
    p = obj.find(':', p + pat.size());
    if (p == std::string::npos) return "";
    p = obj.find('"', p + 1);
    if (p == std::string::npos) return "";
    size_t q = obj.find('"', p + 1);
    if (q == std::string::npos) return "";
    return obj.substr(p + 1, q - p - 1);
}

int extractJsonIntField(const std::string& obj, const std::string& key, int defVal = -1) {
    std::string pat = "\"" + key + "\"";
    size_t p = obj.find(pat);
    if (p == std::string::npos) return defVal;
    p = obj.find(':', p + pat.size());
    if (p == std::string::npos) return defVal;
    ++p;
    while (p < obj.size() && std::isspace(static_cast<unsigned char>(obj[p]))) ++p;
    if (p >= obj.size() || (!std::isdigit(static_cast<unsigned char>(obj[p])) && obj[p] != '-')) return defVal;
    return std::atoi(obj.c_str() + p);
}

float extractJsonFloatField(const std::string& obj, const std::string& key, float defVal = 0.0f) {
    std::string pat = "\"" + key + "\"";
    size_t p = obj.find(pat);
    if (p == std::string::npos) return defVal;
    p = obj.find(':', p + pat.size());
    if (p == std::string::npos) return defVal;
    ++p;
    while (p < obj.size() && std::isspace(static_cast<unsigned char>(obj[p]))) ++p;
    if (p >= obj.size()) return defVal;
    return static_cast<float>(std::atof(obj.c_str() + p));
}

std::vector<std::string> splitJsonArrayObjects(const std::string& json, const std::string& arrayKey) {
    std::vector<std::string> out;
    std::string pat = "\"" + arrayKey + "\"";
    size_t p = json.find(pat);
    if (p == std::string::npos) return out;
    p = json.find('[', p + pat.size());
    if (p == std::string::npos) return out;

    int depth = 0;
    size_t objStart = std::string::npos;
    bool inStr = false;
    for (size_t i = p + 1; i < json.size(); ++i) {
        char c = json[i];
        if (c == '"' && (i == 0 || json[i - 1] != '\\')) inStr = !inStr;
        if (inStr) continue;
        if (c == '{') {
            if (depth == 0) objStart = i;
            ++depth;
        } else if (c == '}') {
            --depth;
            if (depth == 0 && objStart != std::string::npos) {
                out.push_back(json.substr(objStart, i - objStart + 1));
                objStart = std::string::npos;
            }
        } else if (c == ']' && depth == 0) {
            break;
        }
    }
    return out;
}

struct AccessorInfo {
    int bufferView = -1;
    int byteOffset = 0;
    int componentType = 5126; // 5126=FLOAT, 5123=USHORT, 5125=UINT
    int count = 0;
};

struct BufferViewInfo {
    int byteOffset = 0;
    int byteLength = 0;
    int byteStride = 0;
};

} // namespace

GltfModel GltfLoader::loadGLBFromAsset(AAssetManager* mgr, const std::string& assetPath) {
    GltfModel model;
    if (!mgr) return model;
    AAsset* asset = AAssetManager_open(mgr, assetPath.c_str(), AASSET_MODE_BUFFER);
    if (!asset) return model;

    size_t len = static_cast<size_t>(AAsset_getLength(asset));
    std::vector<uint8_t> buf(len);
    AAsset_read(asset, buf.data(), len);
    AAsset_close(asset);

    return loadGLBFromMemory(buf.data(), buf.size());
}

GltfModel GltfLoader::loadGLBFromMemory(const uint8_t* data, size_t size) {
    GltfModel out;
    if (!data || size < 20) return out;

    uint32_t magic = 0, version = 0, totalLen = 0;
    std::memcpy(&magic, data, 4);
    std::memcpy(&version, data + 4, 4);
    std::memcpy(&totalLen, data + 8, 4);
    if (magic != 0x46546C67u || version != 2u || totalLen > size) return out;

    std::string jsonStr;
    const uint8_t* binPtr = nullptr;
    size_t binSize = 0;

    size_t offset = 12;
    while (offset + 8 <= totalLen) {
        uint32_t chunkLen = 0, chunkType = 0;
        std::memcpy(&chunkLen, data + offset, 4);
        std::memcpy(&chunkType, data + offset + 4, 4);
        offset += 8;
        if (offset + chunkLen > totalLen) break;

        if (chunkType == 0x4E4F534Au) { // JSON
            jsonStr.assign(reinterpret_cast<const char*>(data + offset), chunkLen);
        } else if (chunkType == 0x004E4942u) { // BIN
            binPtr = data + offset;
            binSize = chunkLen;
        }
        offset += chunkLen;
    }

    if (jsonStr.empty() || !binPtr) return out;

    auto bvObjs = splitJsonArrayObjects(jsonStr, "bufferViews");
    std::vector<BufferViewInfo> bufferViews;
    for (const auto& o : bvObjs) {
        BufferViewInfo bv{};
        bv.byteOffset = extractJsonIntField(o, "byteOffset", 0);
        bv.byteLength = extractJsonIntField(o, "byteLength", 0);
        bv.byteStride = extractJsonIntField(o, "byteStride", 0);
        bufferViews.push_back(bv);
    }

    auto accObjs = splitJsonArrayObjects(jsonStr, "accessors");
    std::vector<AccessorInfo> accessors;
    for (const auto& o : accObjs) {
        AccessorInfo a{};
        a.bufferView = extractJsonIntField(o, "bufferView", -1);
        a.byteOffset = extractJsonIntField(o, "byteOffset", 0);
        a.componentType = extractJsonIntField(o, "componentType", 5126);
        a.count = extractJsonIntField(o, "count", 0);
        accessors.push_back(a);
    }

    auto matObjs = splitJsonArrayObjects(jsonStr, "materials");
    for (const auto& o : matObjs) {
        GltfMaterial gm{};
        gm.metallicFactor = extractJsonFloatField(o, "metallicFactor", 0.0f);
        gm.roughnessFactor = extractJsonFloatField(o, "roughnessFactor", 0.5f);
        out.materials.push_back(gm);
    }

    auto meshObjs = splitJsonArrayObjects(jsonStr, "meshes");
    for (const auto& mObj : meshObjs) {
        auto prims = splitJsonArrayObjects(mObj, "primitives");
        for (const auto& pObj : prims) {
            int posAcc = extractJsonIntField(pObj, "POSITION", -1);
            int nrmAcc = extractJsonIntField(pObj, "NORMAL", -1);
            int uvAcc  = extractJsonIntField(pObj, "TEXCOORD_0", -1);
            int idxAcc = extractJsonIntField(pObj, "indices", -1);
            if (posAcc < 0 || posAcc >= static_cast<int>(accessors.size())) continue;

            const auto& pA = accessors[posAcc];
            if (pA.bufferView < 0 || pA.bufferView >= static_cast<int>(bufferViews.size())) continue;
            const auto& pBV = bufferViews[pA.bufferView];

            MeshData md;
            md.vertices.resize(static_cast<size_t>(pA.count));
            size_t pStride = (pBV.byteStride > 0) ? static_cast<size_t>(pBV.byteStride) : sizeof(Vec3);
            size_t pBase = static_cast<size_t>(pBV.byteOffset + pA.byteOffset);
            for (int i = 0; i < pA.count; ++i) {
                size_t addr = pBase + static_cast<size_t>(i) * pStride;
                if (addr + sizeof(Vec3) <= binSize) {
                    std::memcpy(&md.vertices[i].pos, binPtr + addr, sizeof(Vec3));
                }
                md.vertices[i].normal = {0, 1, 0};
            }

            if (nrmAcc >= 0 && nrmAcc < static_cast<int>(accessors.size())) {
                const auto& nA = accessors[nrmAcc];
                if (nA.bufferView >= 0 && nA.bufferView < static_cast<int>(bufferViews.size())) {
                    const auto& nBV = bufferViews[nA.bufferView];
                    size_t nStride = (nBV.byteStride > 0) ? static_cast<size_t>(nBV.byteStride) : sizeof(Vec3);
                    size_t nBase = static_cast<size_t>(nBV.byteOffset + nA.byteOffset);
                    for (int i = 0; i < std::min(pA.count, nA.count); ++i) {
                        size_t addr = nBase + static_cast<size_t>(i) * nStride;
                        if (addr + sizeof(Vec3) <= binSize) {
                            std::memcpy(&md.vertices[i].normal, binPtr + addr, sizeof(Vec3));
                        }
                    }
                }
            }

            if (uvAcc >= 0 && uvAcc < static_cast<int>(accessors.size())) {
                const auto& uA = accessors[uvAcc];
                if (uA.bufferView >= 0 && uA.bufferView < static_cast<int>(bufferViews.size())) {
                    const auto& uBV = bufferViews[uA.bufferView];
                    size_t uStride = (uBV.byteStride > 0) ? static_cast<size_t>(uBV.byteStride) : sizeof(Vec2);
                    size_t uBase = static_cast<size_t>(uBV.byteOffset + uA.byteOffset);
                    for (int i = 0; i < std::min(pA.count, uA.count); ++i) {
                        size_t addr = uBase + static_cast<size_t>(i) * uStride;
                        if (addr + sizeof(Vec2) <= binSize) {
                            std::memcpy(&md.vertices[i].uv, binPtr + addr, sizeof(Vec2));
                        }
                    }
                }
            }

            if (idxAcc >= 0 && idxAcc < static_cast<int>(accessors.size())) {
                const auto& iA = accessors[idxAcc];
                if (iA.bufferView >= 0 && iA.bufferView < static_cast<int>(bufferViews.size())) {
                    const auto& iBV = bufferViews[iA.bufferView];
                    size_t iBase = static_cast<size_t>(iBV.byteOffset + iA.byteOffset);
                    md.indices.resize(static_cast<size_t>(iA.count));
                    for (int i = 0; i < iA.count; ++i) {
                        if (iA.componentType == 5123) { // UNSIGNED_SHORT
                            uint16_t v = 0;
                            size_t addr = iBase + static_cast<size_t>(i) * 2;
                            if (addr + 2 <= binSize) std::memcpy(&v, binPtr + addr, 2);
                            md.indices[i] = v;
                        } else if (iA.componentType == 5125) { // UNSIGNED_INT
                            uint32_t v = 0;
                            size_t addr = iBase + static_cast<size_t>(i) * 4;
                            if (addr + 4 <= binSize) std::memcpy(&v, binPtr + addr, 4);
                            md.indices[i] = v;
                        }
                    }
                }
            }
            if (!md.vertices.empty() && !md.indices.empty()) {
                out.meshes.push_back(std::move(md));
            }
        }
    }

    out.loaded = !out.meshes.empty();
    return out;
}
