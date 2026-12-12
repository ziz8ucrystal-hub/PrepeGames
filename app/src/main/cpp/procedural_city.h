#pragma once
#include "ecs.h"
#include <vector>
#include <cstdint>

enum class SignalState : uint8_t {
    GREEN = 0,
    YELLOW = 1,
    RED = 2
};

struct RoadIntersection {
    float x = 0.0f;
    float z = 0.0f;
    float cycleTimer = 0.0f;
    SignalState highwaySignal = SignalState::GREEN;
    SignalState crossSignal = SignalState::RED;
};

struct BuildingSpec {
    float x = 0.0f;
    float z = 0.0f;
    float width = 14.0f;
    float depth = 14.0f;
    float height = 24.0f;
    float groundY = 0.05f;
    ZoneType zone = ZoneType::COMMERCIAL;
    float age = 0.3f;
    uint32_t styleSeed = 0;
};

class ProceduralCity {
public:
    void init(uint32_t worldSeed = 20261211u);
    void updateSignals(float dt);

    // Stage 1: Terrain & River Simulation
    float sampleTerrainHeight(float x, float z) const;
    float getRiverCenterX(float z) const;
    bool isRiverAt(float x, float z) const;

    // Stage 2: Zoning & Road Graph
    ZoneType evaluateZone(int cx, int cz, float wx, float wz) const;
    SignalState getHighwaySignalNear(float z) const;
    const std::vector<RoadIntersection>& getIntersections() const { return intersections; }

    // Stage 3: Facade & Building Grammar -> Populates ECS WorldDatabase & GPU Instances
    void generateBuildingGrammar(const BuildingSpec& spec, WorldDatabase& db,
                                 std::vector<InstanceDataGPU>& opaqueOut,
                                 std::vector<BuildingAABB>& collidersOut) const;

    // Stage 4: Chunk Population (Arterials, Riverfront, Zoning Parcels, Parks)
    void populateCityChunk(int cx, int cz, float chunkSize, WorldDatabase& db,
                           std::vector<InstanceDataGPU>& opaqueOut,
                           std::vector<InstanceDataGPU>& aoOut,
                           std::vector<BuildingAABB>& collidersOut) const;

    uint32_t getSeed() const { return seed; }

private:
    uint32_t seed = 20261211u;
    std::vector<RoadIntersection> intersections;
};
