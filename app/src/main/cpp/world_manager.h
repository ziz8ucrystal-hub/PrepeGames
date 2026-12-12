#pragma once
#include "math_utils.h"
#include <vector>
#include <unordered_map>
#include <cstdint>

class ProceduralCity;
class WorldDatabase;

enum CityMeshId : uint32_t {
    MESH_RAIL_BEAM = 0,
    MESH_RAIL_MID,
    MESH_POST,
    MESH_SPACER,
    MESH_PEDESTAL,
    MESH_FLANGE,
    MESH_POLE,
    MESH_CAP,
    MESH_ARM,
    MESH_HEAD,
    MESH_FINS,
    MESH_BULB,
    MESH_GANTRY_PILLAR,
    MESH_GANTRY_CROSS,
    MESH_SIGN_BOARD,
    MESH_BUILDING_BOX,
    MESH_TREE_TRUNK,
    MESH_TREE_CANOPY_LOD0,
    MESH_TREE_CANOPY_LOD1,
    MESH_CAR_BODY,
    MESH_CAR_WHEEL,
    MESH_CONTACT_AO,
    NUM_CITY_MESHES
};

// Material IDs matching city.frag
enum CityMaterialId : int {
    MAT_CONCRETE = 0,
    MAT_GLASS = 1,
    MAT_METAL = 2,
    MAT_VEGETATION = 3,
    MAT_CAR_PAINT = 4,
    MAT_EMISSIVE = 5,
    MAT_CONTACT_AO = 6
};

struct alignas(16) InstanceDataGPU {
    Mat4 model;
    Vec4 colorRough;   // rgb = linear color, a = roughness
    Vec4 metalMode;    // r = metalness, g = materialId (0..6), b = envIntensity, a = animPhase
    Vec4 sphereBound;  // xyz = world center, w = radius
    uint32_t batchInfo[4]; // x = meshId, y = lodGroup (0=always, 1=near<75m, 2=far>=75m), z = castShadow, w = flags
};

struct BuildingAABB {
    float minX, maxX, minY, maxY, minZ, maxZ;
};

struct CityChunk {
    int cx = 0;
    int cz = 0;
    std::vector<InstanceDataGPU> opaqueInstances;
    std::vector<InstanceDataGPU> aoInstances;
    std::vector<BuildingAABB> colliders;
};

struct TrafficVehicle {
    int lane = 0;          // 0,1 = +Z dir (x=-2.6,-0.9); 2,3 = -Z dir (x=1.1,2.7)
    float x = 0.0f;
    float z = 0.0f;
    float speed = 14.0f;
    float baseSpeed = 16.0f;
    float length = 4.2f;
    float width = 1.85f;
    float height = 1.35f;
    float pitch = 0.0f;
    float wheelAngle = 0.0f;
    Vec3 color{0.7f, 0.1f, 0.1f};
    bool braking = false;
    bool isTruck = false;
};

class WorldManager {
public:
    static constexpr float CHUNK_SIZE = 48.0f;
    static constexpr uint32_t MAX_GPU_INSTANCES = 8192;

    void init();
    void update(const Vec3& camTarget, const Vec3& playerPos, float dt, float trafficDensity, float trafficSpeedMul);
    void clampCamera(Vec3& camPos, Vec3& camTarget) const;

    const std::vector<InstanceDataGPU>& getOpaqueInstances() const { return frameOpaque; }
    const std::vector<TrafficVehicle>& getVehicles() const { return vehicles; }
    const std::vector<InstanceDataGPU>& getTransparentInstances() const { return frameTransparent; }
    const std::vector<BuildingAABB>& getActiveColliders() const { return frameColliders; }

    int getActiveChunkCount() const { return static_cast<int>(chunks.size()); }
    int getTotalInstanceCount() const { return static_cast<int>(frameOpaque.size() + frameTransparent.size()); }
    int getVehicleCount() const { return activeVehicleCount; }
    float getNearestTrafficDist(const Vec3& p) const;
    size_t getECSEntityCount() const;
    uint32_t getCitySeed() const;
    void regenerateCity(uint32_t newSeed);
    void setStreamRadius(int r) { streamRadius = std::max(1, std::min(4, r)); }
    int getStreamRadius() const { return streamRadius; }

private:
    uint64_t chunkKey(int cx, int cz) const;
    void generateChunk(int cx, int cz, CityChunk& out);
    void updateTraffic(const Vec3& focusPos, const Vec3& playerPos, float dt, float density, float speedMul);
    void appendTrafficInstances();

    std::unordered_map<uint64_t, CityChunk> chunks;
    std::vector<TrafficVehicle> vehicles;
    std::vector<InstanceDataGPU> frameOpaque;
    std::vector<InstanceDataGPU> frameTransparent;
    std::vector<BuildingAABB> frameColliders;
    int streamRadius = 2;
    int activeVehicleCount = 0;
    ProceduralCity* cityBrain = nullptr;
    WorldDatabase* worldDB = nullptr;
};
