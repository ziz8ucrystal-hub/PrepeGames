#pragma once
#include "math_utils.h"
#include "world_manager.h"
#include <vector>
#include <cstdint>
#include <unordered_map>

using EntityId = uint32_t;
static constexpr EntityId INVALID_ENTITY = 0u;

enum class ZoneType : uint8_t {
    HIGHWAY_CORRIDOR = 0,
    DOWNTOWN,
    COMMERCIAL,
    RESIDENTIAL,
    INDUSTRIAL,
    PARK_WATERFRONT
};

struct TransformComp {
    Vec3 pos{0, 0, 0};
    Vec3 rot{0, 0, 0};
    Vec3 scale{1, 1, 1};
    Mat4 worldMatrix = Mat4::identity();
};

struct RenderComp {
    CityMeshId meshId = MESH_BUILDING_BOX;
    CityMaterialId matId = MAT_CONCRETE;
    Vec3 color{0.5f, 0.5f, 0.5f};
    float roughness = 0.7f;
    float metalness = 0.05f;
    float envIntensity = 0.3f;
    float animPhase = 0.0f;
    float boundRadius = 1.0f;
    uint32_t lodGroup = 0;
    bool castShadow = true;
    bool isTransparent = false;
};

struct ZoneComp {
    ZoneType zone = ZoneType::COMMERCIAL;
    float age = 0.3f;       // 0 = brand new, 1 = weathered
    int floors = 4;
};

// Data-Oriented World Database separating Procedural Brain from GPU Renderer
class WorldDatabase {
public:
    EntityId createEntity() {
        EntityId id = nextId++;
        entities.push_back(id);
        return id;
    }

    void clear() {
        entities.clear();
        transforms.clear();
        renders.clear();
        zones.clear();
        colliders.clear();
        nextId = 1;
    }

    std::vector<EntityId> entities;
    std::unordered_map<EntityId, TransformComp> transforms;
    std::unordered_map<EntityId, RenderComp> renders;
    std::unordered_map<EntityId, ZoneComp> zones;
    std::vector<BuildingAABB> colliders;

    size_t entityCount() const { return entities.size(); }

private:
    EntityId nextId = 1;
};
