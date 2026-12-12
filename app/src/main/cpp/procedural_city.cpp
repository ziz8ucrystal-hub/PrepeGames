#include "procedural_city.h"
#include <cmath>
#include <algorithm>

namespace {
uint32_t hashU32(uint32_t x) {
    x = (x ^ (x >> 16)) * 0x45d9f3bu;
    x = (x ^ (x >> 16)) * 0x45d9f3bu;
    return x ^ (x >> 16);
}

float randF(uint32_t& s) {
    s = s * 1664525u + 1013904223u;
    return static_cast<float>(s & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

void pushECSInstance(WorldDatabase& db, CityMeshId meshId, const Vec3& pos, const Vec3& rot, const Vec3& scale,
                     const Vec3& color, float rough, float metal, CityMaterialId matId, float envInt,
                     float animPhase, float boundRadius, uint32_t lodGroup, bool castShadow,
                     ZoneType zone, float age, std::vector<InstanceDataGPU>& out) {
    EntityId id = db.createEntity();
    Mat4 rMat = Mat4::multiply(Mat4::rotateY(rot.y), Mat4::multiply(Mat4::rotateX(rot.x), Mat4::rotateZ(rot.z)));
    Mat4 model = Mat4::multiply(Mat4::translate(pos.x, pos.y, pos.z), Mat4::multiply(rMat, Mat4::scale(scale.x, scale.y, scale.z)));

    TransformComp tc{pos, rot, scale, model};
    RenderComp rc{meshId, matId, color, rough, metal, envInt, animPhase, boundRadius, lodGroup, castShadow, false};
    ZoneComp zc{zone, age, static_cast<int>(scale.y / 3.2f)};

    db.transforms[id] = tc;
    db.renders[id] = rc;
    db.zones[id] = zc;

    InstanceDataGPU inst{};
    inst.model = model;
    inst.colorRough = {color.x, color.y, color.z, rough};
    inst.metalMode = {metal, static_cast<float>(matId), envInt, animPhase};
    inst.sphereBound = {pos.x, pos.y, pos.z, boundRadius};
    inst.batchInfo[0] = static_cast<uint32_t>(meshId);
    inst.batchInfo[1] = lodGroup;
    inst.batchInfo[2] = castShadow ? 1u : 0u;
    inst.batchInfo[3] = id;
    out.push_back(inst);
}
} // namespace

void ProceduralCity::init(uint32_t worldSeed) {
    seed = worldSeed;
    intersections.clear();
    // Create arterial cross-street intersections every 96m along the highway
    for (int i = -4; i <= 4; ++i) {
        RoadIntersection inter{};
        inter.x = 0.0f;
        inter.z = static_cast<float>(i) * 96.0f + 48.0f;
        inter.cycleTimer = static_cast<float>((i + 4) * 3) * 1.5f;
        intersections.push_back(inter);
    }
}

void ProceduralCity::updateSignals(float dt) {
    for (auto& inter : intersections) {
        inter.cycleTimer = std::fmod(inter.cycleTimer + dt, 22.0f);
        if (inter.cycleTimer < 12.0f) {
            inter.highwaySignal = SignalState::GREEN;
            inter.crossSignal = SignalState::RED;
        } else if (inter.cycleTimer < 14.5f) {
            inter.highwaySignal = SignalState::YELLOW;
            inter.crossSignal = SignalState::RED;
        } else if (inter.cycleTimer < 20.0f) {
            inter.highwaySignal = SignalState::RED;
            inter.crossSignal = SignalState::GREEN;
        } else {
            inter.highwaySignal = SignalState::RED;
            inter.crossSignal = SignalState::YELLOW;
        }
    }
}

SignalState ProceduralCity::getHighwaySignalNear(float z) const {
    for (const auto& inter : intersections) {
        if (std::abs(inter.z - z) < 2.5f) return inter.highwaySignal;
    }
    return SignalState::GREEN;
}

float ProceduralCity::getRiverCenterX(float z) const {
    return -78.0f + std::sin(z * 0.016f) * 14.0f + std::cos(z * 0.007f) * 6.0f;
}

bool ProceduralCity::isRiverAt(float x, float z) const {
    return std::abs(x - getRiverCenterX(z)) < 14.0f;
}

float ProceduralCity::sampleTerrainHeight(float x, float z) const {
    float absX = std::abs(x);
    if (absX < 110.0f) {
        if (isRiverAt(x, z)) return -1.8f;
        return 0.05f;
    }
    float hill = (std::sin(x * 0.025f) * std::cos(z * 0.022f) + 1.0f) * 0.5f;
    return 0.05f + (absX - 110.0f) * 0.18f * hill;
}

ZoneType ProceduralCity::evaluateZone(int cx, int cz, float wx, float wz) const {
    if (cx == 0) return ZoneType::HIGHWAY_CORRIDOR;
    if (isRiverAt(wx, wz)) return ZoneType::PARK_WATERFRONT;

    float distFromCenter = std::sqrt(wx * wx + wz * wz);
    if (distFromCenter < 75.0f) return ZoneType::DOWNTOWN;
    if (distFromCenter < 135.0f) return ((std::abs(cx) + std::abs(cz)) % 3 == 0) ? ZoneType::PARK_WATERFRONT : ZoneType::COMMERCIAL;
    if (wx < -60.0f) return ZoneType::INDUSTRIAL;
    return ZoneType::RESIDENTIAL;
}

void ProceduralCity::generateBuildingGrammar(const BuildingSpec& spec, WorldDatabase& db,
                                             std::vector<InstanceDataGPU>& opaqueOut,
                                             std::vector<BuildingAABB>& collidersOut) const {
    uint32_t s = hashU32(spec.styleSeed ^ seed);
    float ageDarken = 1.0f - spec.age * 0.28f;

    // 1. Podium / Street-Level Storefront Base
    float podiumH = std::min(spec.height * 0.25f, (spec.zone == ZoneType::RESIDENTIAL) ? 2.8f : 4.6f);
    float podiumW = spec.width * 1.06f;
    float podiumD = spec.depth * 1.06f;
    Vec3 podiumCol = Vec3{0.16f, 0.15f, 0.14f} * ageDarken;
    float podiumR = std::sqrt(podiumW * podiumW + podiumH * podiumH + podiumD * podiumD) * 0.55f;

    pushECSInstance(db, MESH_BUILDING_BOX,
                    {spec.x, spec.groundY + podiumH * 0.5f, spec.z}, {0, 0, 0}, {podiumW, podiumH, podiumD},
                    podiumCol, 0.86f, 0.05f, MAT_CONCRETE, 0.25f, 0.0f, podiumR, 0, true, spec.zone, spec.age, opaqueOut);

    // Storefront Cornice Trim
    pushECSInstance(db, MESH_BUILDING_BOX,
                    {spec.x, spec.groundY + podiumH + 0.18f, spec.z}, {0, 0, 0}, {podiumW * 1.03f, 0.36f, podiumD * 1.03f},
                    {0.16f, 0.17f, 0.19f}, 0.52f, 0.45f, MAT_METAL, 0.55f, 0.0f, podiumR, 1, false, spec.zone, spec.age, opaqueOut);

    // 2. Main Shaft / Facade Grammar (Glass Curtain Wall vs Concrete Masonry + Balconies)
    float shaftH = std::max(3.5f, spec.height - podiumH);
    float shaftY = spec.groundY + podiumH + shaftH * 0.5f;
    bool useGlass = (spec.zone == ZoneType::DOWNTOWN) ? (randF(s) > 0.22f)
                  : (spec.zone == ZoneType::COMMERCIAL) ? (randF(s) > 0.45f) : false;

    // Richer, deeper facade palette (brick / sand / slate / warm grey),
    // never washed pastel boxes.
    static const Vec3 kFacade[5] = {
        {0.30f, 0.17f, 0.12f}, {0.42f, 0.33f, 0.22f}, {0.20f, 0.24f, 0.30f},
        {0.34f, 0.30f, 0.26f}, {0.24f, 0.20f, 0.18f}};
    Vec3 shaftCol = useGlass
        ? Vec3{0.05f + randF(s) * 0.05f, 0.12f + randF(s) * 0.08f, 0.20f + randF(s) * 0.10f}
        : kFacade[static_cast<int>(randF(s) * 5.0f) % 5] * (0.85f + randF(s) * 0.35f) * ageDarken;

    float shaftR = std::sqrt(spec.width * spec.width + shaftH * shaftH + spec.depth * spec.depth) * 0.55f;
    pushECSInstance(db, MESH_BUILDING_BOX,
                    {spec.x, shaftY, spec.z}, {0, 0, 0}, {spec.width, shaftH, spec.depth},
                    shaftCol, useGlass ? 0.07f : 0.85f, useGlass ? 0.22f : 0.04f,
                    useGlass ? MAT_GLASS : MAT_CONCRETE, useGlass ? 1.5f : 0.22f, 0.0f,
                    shaftR, 0, true, spec.zone, spec.age, opaqueOut);

    // 3. Facade Modules: Horizontal Balcony/Ledge Bands on mid/high-rise buildings (LOD0)
    int bandCount = std::min(5, static_cast<int>(shaftH / 9.0f));
    for (int b = 1; b <= bandCount; ++b) {
        float by = spec.groundY + podiumH + (shaftH * static_cast<float>(b)) / static_cast<float>(bandCount + 1);
        pushECSInstance(db, MESH_BUILDING_BOX,
                        {spec.x, by, spec.z}, {0, 0, 0}, {spec.width * 1.04f, 0.32f, spec.depth * 1.04f},
                        {0.22f, 0.23f, 0.26f}, 0.65f, 0.25f, MAT_METAL, 0.4f, 0.0f,
                        spec.width * 0.8f, 1, false, spec.zone, spec.age, opaqueOut);
    }

    // 3b. Facade grammar modules: storefront glass band + entrance canopy
    // at street level, window AC units + parapet on concrete shafts.
    // (Parcel -> podium -> shaft -> modules -> crown; not plain boxes.)
    {
        float bandH = std::min(2.6f, podiumH * 0.62f);
        pushECSInstance(db, MESH_BUILDING_BOX,
                        {spec.x, spec.groundY + bandH * 0.5f + 0.25f, spec.z},
                        {0, 0, 0}, {podiumW * 1.012f, bandH, podiumD * 1.012f},
                        {0.12f, 0.20f, 0.28f}, 0.08f, 0.20f, MAT_GLASS, 1.2f, 0.0f,
                        podiumR, 1, false, spec.zone, spec.age, opaqueOut);
        // Entrance canopy slab
        pushECSInstance(db, MESH_BUILDING_BOX,
                        {spec.x, spec.groundY + bandH + 0.55f, spec.z + podiumD * 0.56f},
                        {0, 0, 0}, {std::min(5.0f, spec.width * 0.5f), 0.16f, 1.6f},
                        {0.18f, 0.19f, 0.21f}, 0.45f, 0.55f, MAT_METAL, 0.6f, 0.0f,
                        3.2f, 1, false, spec.zone, spec.age, opaqueOut);
        if (!useGlass && shaftH > 7.0f) {
            int acCount = 2 + static_cast<int>(randF(s) * 4.0f);
            for (int a = 0; a < acCount; ++a) {
                float ax = spec.x + (randF(s) - 0.5f) * spec.width * 0.8f;
                float ay = spec.groundY + podiumH + 2.0f + randF(s) * (shaftH - 3.5f);
                float az = spec.z + (spec.depth * 0.5f + 0.28f) * ((a % 2 == 0) ? 1.0f : -1.0f);
                pushECSInstance(db, MESH_BUILDING_BOX,
                                {ax, ay, az}, {0, 0, 0}, {0.85f, 0.62f, 0.5f},
                                {0.55f, 0.56f, 0.57f}, 0.6f, 0.35f, MAT_METAL, 0.4f, 0.0f,
                                0.8f, 1, false, spec.zone, spec.age, opaqueOut);
            }
        }
        // Roof parapet rim
        pushECSInstance(db, MESH_BUILDING_BOX,
                        {spec.x, spec.groundY + spec.height + 0.28f, spec.z},
                        {0, 0, 0}, {spec.width * 1.02f, 0.56f, spec.depth * 1.02f},
                        shaftCol * 0.8f, 0.8f, 0.1f, MAT_CONCRETE, 0.25f, 0.0f,
                        shaftR * 0.6f, 1, false, spec.zone, spec.age, opaqueOut);
    }

    // 4. Stepped Upper Crown + Rooftop HVAC Units + Aviation Beacon
    float topY = spec.groundY + spec.height;
    if (spec.height > 20.0f) {
        float cw = spec.width * 0.64f, cd = spec.depth * 0.64f, ch = 4.5f + randF(s) * 7.5f;
        pushECSInstance(db, MESH_BUILDING_BOX,
                        {spec.x, topY + ch * 0.5f, spec.z}, {0, 0, 0}, {cw, ch, cd},
                        shaftCol * 0.85f, useGlass ? 0.08f : 0.78f, 0.25f,
                        useGlass ? MAT_GLASS : MAT_METAL, 0.85f, 0.0f, shaftR * 0.55f, 0, true, spec.zone, spec.age, opaqueOut);
        topY += ch;
    }

    // Rooftop HVAC Box
    pushECSInstance(db, MESH_BUILDING_BOX,
                    {spec.x + spec.width * 0.15f, topY + 0.65f, spec.z - spec.depth * 0.12f},
                    {0, 0, 0}, {2.2f, 1.3f, 1.8f},
                    {0.42f, 0.44f, 0.46f}, 0.62f, 0.55f, MAT_METAL, 0.5f, 0.0f, 2.2f, 1, false, spec.zone, spec.age, opaqueOut);

    if (spec.height > 36.0f) {
        // Spire + Red Aviation Beacon
        pushECSInstance(db, MESH_TREE_TRUNK,
                        {spec.x, topY + 3.0f, spec.z}, {0, 0, 0}, {0.22f, 6.0f, 0.22f},
                        {0.55f, 0.58f, 0.62f}, 0.4f, 0.8f, MAT_METAL, 0.7f, 0.0f, 3.5f, 0, false, spec.zone, spec.age, opaqueOut);
        pushECSInstance(db, MESH_BUILDING_BOX,
                        {spec.x, topY + 6.2f, spec.z}, {0, 0, 0}, {0.42f, 0.42f, 0.42f},
                        {3.2f, 0.22f, 0.16f}, 0.1f, 0.0f, MAT_EMISSIVE, 0.0f, 0.0f, 0.8f, 0, false, spec.zone, spec.age, opaqueOut);
    }

    collidersOut.push_back({spec.x - podiumW * 0.5f - 0.5f, spec.x + podiumW * 0.5f + 0.5f,
                            spec.groundY, topY + 1.0f,
                            spec.z - podiumD * 0.5f - 0.5f, spec.z + podiumD * 0.5f + 0.5f});
}

void ProceduralCity::populateCityChunk(int cx, int cz, float chunkSize, WorldDatabase& db,
                                       std::vector<InstanceDataGPU>& opaqueOut,
                                       std::vector<InstanceDataGPU>& aoOut,
                                       std::vector<BuildingAABB>& collidersOut) const {
    const float zStart = static_cast<float>(cz) * chunkSize;
    float blockBaseX = (cx > 0) ? (8.5f + static_cast<float>(cx - 1) * chunkSize)
                                : (-8.5f + static_cast<float>(cx + 1) * chunkSize);
    float dirSign = (cx > 0) ? 1.0f : -1.0f;
    float centerX = blockBaseX + dirSign * (chunkSize * 0.5f);
    float centerZ = zStart + chunkSize * 0.5f;

    uint32_t s = hashU32(static_cast<uint32_t>(cx * 73856093) ^ static_cast<uint32_t>(cz * 19349663) ^ seed);
    ZoneType zone = evaluateZone(cx, cz, centerX, centerZ);

    // Riverfront Water Surface if chunk overlaps the meandering city river
    if (isRiverAt(centerX, centerZ)) {
        float rx = getRiverCenterX(centerZ);
        pushECSInstance(db, MESH_BUILDING_BOX,
                        {rx, -0.35f, centerZ}, {0, 0, 0}, {28.0f, 0.25f, chunkSize},
                        {0.04f, 0.18f, 0.28f}, 0.04f, 0.15f, MAT_GLASS, 1.85f, 0.0f,
                        chunkSize * 0.7f, 0, false, ZoneType::PARK_WATERFRONT, 0.0f, opaqueOut);
        return;
    }

    // Ground Parcel Pad (Grass for Parks, Concrete Plaza for Urban Zones)
    float padY = sampleTerrainHeight(centerX, centerZ);
    Vec3 padCol = (zone == ZoneType::PARK_WATERFRONT) ? Vec3{0.14f, 0.28f, 0.11f} : Vec3{0.25f, 0.25f, 0.27f};
    pushECSInstance(db, MESH_BUILDING_BOX,
                    {centerX, padY - 0.05f, centerZ}, {0, 0, 0}, {chunkSize - 3.0f, 0.16f, chunkSize - 2.0f},
                    padCol, 0.92f, 0.02f, MAT_CONCRETE, 0.10f, 0.0f, chunkSize * 0.75f, 0, false, zone, 0.2f, opaqueOut);

    // Park / Waterfront Zone -> Spawn Cluster of Trees
    if (zone == ZoneType::PARK_WATERFRONT) {
        for (int t = 0; t < 6; ++t) {
            float tx = centerX + (randF(s) - 0.5f) * (chunkSize - 10.0f);
            float tz = centerZ + (randF(s) - 0.5f) * (chunkSize - 10.0f);
            float hs = 0.9f + randF(s) * 0.75f;
            float ph = randF(s) * 6.28f;
            Vec3 tc{0.11f + randF(s) * 0.08f, 0.30f + randF(s) * 0.15f, 0.08f};
            pushECSInstance(db, MESH_TREE_TRUNK, {tx, padY + 1.4f * hs, tz}, {0, 0, 0}, {0.34f, 2.8f * hs, 0.34f},
                            {0.24f, 0.16f, 0.10f}, 0.92f, 0.0f, MAT_CONCRETE, 0.05f, 0.0f, 2.2f * hs, 0, true, zone, 0.1f, opaqueOut);
            pushECSInstance(db, MESH_TREE_CANOPY_LOD0, {tx, padY + 3.4f * hs, tz}, {0, 0, 0}, {1.9f * hs, 1.7f * hs, 1.9f * hs},
                            tc, 0.78f, 0.0f, MAT_VEGETATION, 0.12f, ph, 2.5f * hs, 1, true, zone, 0.1f, opaqueOut);
            pushECSInstance(db, MESH_TREE_CANOPY_LOD1, {tx, padY + 3.4f * hs, tz}, {0, 0, 0}, {1.9f * hs, 1.7f * hs, 1.9f * hs},
                            tc, 0.82f, 0.0f, MAT_VEGETATION, 0.10f, ph, 2.5f * hs, 2, false, zone, 0.1f, opaqueOut);
            (void)aoOut;
        }
        return;
    }

    // Urban Parcels -> Multi-Part Grammar Buildings
    int count = (zone == ZoneType::RESIDENTIAL) ? 3 : 2;
    for (int b = 0; b < count; ++b) {
        BuildingSpec spec{};
        spec.zone = zone;
        spec.age = randF(s) * 0.85f;
        spec.styleSeed = s + static_cast<uint32_t>(b * 97);
        spec.groundY = padY;
        spec.width = (zone == ZoneType::RESIDENTIAL) ? (8.5f + randF(s) * 4.5f) : (12.0f + randF(s) * 10.0f);
        spec.depth = (zone == ZoneType::RESIDENTIAL) ? (8.5f + randF(s) * 4.5f) : (12.0f + randF(s) * 10.0f);

        if (zone == ZoneType::DOWNTOWN)         spec.height = 38.0f + randF(s) * 58.0f;
        else if (zone == ZoneType::COMMERCIAL)  spec.height = 18.0f + randF(s) * 26.0f;
        else if (zone == ZoneType::INDUSTRIAL)  spec.height = 10.0f + randF(s) * 12.0f;
        else                                    spec.height =  7.0f + randF(s) * 8.0f;

        spec.x = blockBaseX + dirSign * (8.5f + spec.width * 0.5f + randF(s) * 15.0f);
        spec.z = zStart + 8.0f + static_cast<float>(b) * (chunkSize / static_cast<float>(count)) + randF(s) * 3.0f;
        if (!isRiverAt(spec.x, spec.z)) {
            generateBuildingGrammar(spec, db, opaqueOut, collidersOut);
        }
    }
}
