#include "world_manager.h"
#include "procedural_city.h"
#include <cmath>
#include <algorithm>

namespace {

uint32_t hashCoord(int x, int z, uint32_t salt) {
    uint32_t h = static_cast<uint32_t>(x * 374761393 + z * 668265263) ^ (salt * 2147483647u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float rand01(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

InstanceDataGPU makeInst(CityMeshId meshId, const Mat4& model, const Vec3& color, float rough,
                         float metal, CityMaterialId matId, float envInt, float animPhase,
                         const Vec3& boundCenter, float boundRadius, uint32_t lodGroup, bool castShadow) {
    InstanceDataGPU inst{};
    inst.model = model;
    inst.colorRough = {color.x, color.y, color.z, rough};
    inst.metalMode = {metal, static_cast<float>(matId), envInt, animPhase};
    inst.sphereBound = {boundCenter.x, boundCenter.y, boundCenter.z, boundRadius};
    inst.batchInfo[0] = static_cast<uint32_t>(meshId);
    inst.batchInfo[1] = lodGroup;
    inst.batchInfo[2] = castShadow ? 1u : 0u;
    inst.batchInfo[3] = 0u;
    return inst;
}

} // namespace

uint64_t WorldManager::chunkKey(int cx, int cz) const {
    return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
           static_cast<uint64_t>(static_cast<uint32_t>(cz));
}

void WorldManager::init() {
    if (!cityBrain) cityBrain = new ProceduralCity();
    if (!worldDB) worldDB = new WorldDatabase();
    cityBrain->init(20261211u);
    worldDB->clear();
    chunks.clear();
    vehicles.clear();

    // Spawn 28 deterministic traffic vehicles across 4 highway lanes
    const float laneX[4] = {-2.6f, -0.9f, 1.1f, 2.7f};
    const Vec3 carPalette[6] = {
        {0.62f, 0.08f, 0.08f}, // Crimson Red
        {0.08f, 0.22f, 0.52f}, // Midnight Blue
        {0.72f, 0.74f, 0.78f}, // Metallic Silver
        {0.10f, 0.11f, 0.13f}, // Obsidian Black
        {0.78f, 0.56f, 0.08f}, // Taxi/Amber Yellow
        {0.82f, 0.84f, 0.86f}  // Pearl White
    };

    uint32_t seed = 42069u;
    for (int i = 0; i < 28; ++i) {
        TrafficVehicle v{};
        v.lane = i % 4;
        v.x = laneX[v.lane];
        v.z = -90.0f + static_cast<float>(i / 4) * 26.0f + rand01(seed) * 6.0f;
        v.isTruck = (i % 7 == 0);
        v.length = v.isTruck ? 6.8f : 4.2f;
        v.width = v.isTruck ? 2.1f : 1.82f;
        v.height = v.isTruck ? 2.2f : 1.32f;
        v.baseSpeed = v.isTruck ? (11.0f + rand01(seed) * 3.0f) : (15.0f + rand01(seed) * 7.0f);
        v.speed = v.baseSpeed;
        v.color = v.isTruck ? Vec3{0.58f, 0.60f, 0.64f} : carPalette[i % 6];
        vehicles.push_back(v);
    }
}

void WorldManager::generateChunk(int cx, int cz, CityChunk& out) {
    out.cx = cx;
    out.cz = cz;
    const float zStart = static_cast<float>(cz) * CHUNK_SIZE;
    uint32_t seed = hashCoord(cx, cz, 9187u);

    // Central Highway Corridor Chunk (cx == 0)
    if (cx == 0) {
        // Guardrail Beams (48m chunk)
        Mat4 mTop = Mat4::multiply(Mat4::translate(-4.62f, 0.67f, zStart + CHUNK_SIZE * 0.5f),
                                   Mat4::scale(1.0f, 1.0f, CHUNK_SIZE / 104.0f));
        out.opaqueInstances.push_back(makeInst(MESH_RAIL_BEAM, mTop, {0.45f, 0.48f, 0.52f}, 0.72f, 0.50f,
                                               MAT_METAL, 0.55f, 0.0f, {-4.62f, 0.67f, zStart + CHUNK_SIZE * 0.5f}, 26.0f, 0, true));

        Mat4 mMid = Mat4::multiply(Mat4::translate(-4.64f, 0.57f, zStart + CHUNK_SIZE * 0.5f),
                                   Mat4::scale(1.0f, 1.0f, CHUNK_SIZE / 104.0f));
        out.opaqueInstances.push_back(makeInst(MESH_RAIL_MID, mMid, {0.10f, 0.11f, 0.13f}, 0.48f, 0.72f,
                                               MAT_METAL, 0.45f, 0.0f, {-4.64f, 0.57f, zStart + CHUNK_SIZE * 0.5f}, 26.0f, 0, false));

        Mat4 mBot = Mat4::multiply(Mat4::translate(-4.62f, 0.47f, zStart + CHUNK_SIZE * 0.5f),
                                   Mat4::scale(1.0f, 1.0f, CHUNK_SIZE / 104.0f));
        out.opaqueInstances.push_back(makeInst(MESH_RAIL_BEAM, mBot, {0.45f, 0.48f, 0.52f}, 0.72f, 0.50f,
                                               MAT_METAL, 0.55f, 0.0f, {-4.62f, 0.47f, zStart + CHUNK_SIZE * 0.5f}, 26.0f, 0, true));

        // Guardrail posts every 4m
        for (float dz = 2.0f; dz < CHUNK_SIZE; dz += 4.0f) {
            float pz = zStart + dz;
            out.opaqueInstances.push_back(makeInst(MESH_POST, Mat4::translate(-4.76f, 0.39f, pz),
                                                   {0.45f, 0.48f, 0.52f}, 0.75f, 0.48f, MAT_METAL, 0.45f, 0.0f,
                                                   {-4.76f, 0.39f, pz}, 0.8f, 1, true));
            out.opaqueInstances.push_back(makeInst(MESH_SPACER, Mat4::translate(-4.68f, 0.57f, pz),
                                                   {0.10f, 0.11f, 0.13f}, 0.48f, 0.72f, MAT_METAL, 0.35f, 0.0f,
                                                   {-4.68f, 0.57f, pz}, 0.4f, 1, false));
            out.aoInstances.push_back(makeInst(MESH_CONTACT_AO, Mat4::translate(-4.76f, 0.012f, pz),
                                               {0, 0, 0}, 1, 0, MAT_CONTACT_AO, 0, 0, {-4.76f, 0.012f, pz}, 0.5f, 1, false));
        }

        // Cobra-head Streetlights every 16m
        for (float dz = 8.0f; dz < CHUNK_SIZE; dz += 16.0f) {
            float lz = zStart + dz;
            Mat4 t = Mat4::translate(0.0f, 0.0f, lz);
            out.opaqueInstances.push_back(makeInst(MESH_PEDESTAL, Mat4::multiply(t, Mat4::translate(5.10f, 0.21f, 0.0f)),
                                                   {0.38f, 0.40f, 0.43f}, 0.92f, 0.05f, MAT_CONCRETE, 0.2f, 0,
                                                   {5.10f, 0.21f, lz}, 0.6f, 0, true));
            out.opaqueInstances.push_back(makeInst(MESH_FLANGE, Mat4::multiply(t, Mat4::translate(5.10f, 0.44f, 0.0f)),
                                                   {0.13f, 0.15f, 0.17f}, 0.78f, 0.42f, MAT_METAL, 0.4f, 0,
                                                   {5.10f, 0.44f, lz}, 0.4f, 1, false));
            out.opaqueInstances.push_back(makeInst(MESH_POLE, Mat4::multiply(t, Mat4::translate(5.10f, 3.25f, 0.0f)),
                                                   {0.27f, 0.30f, 0.34f}, 0.52f, 0.68f, MAT_METAL, 0.85f, 0,
                                                   {5.10f, 3.25f, lz}, 3.5f, 0, true));
            out.opaqueInstances.push_back(makeInst(MESH_CAP, Mat4::multiply(t, Mat4::translate(5.10f, 6.32f, 0.0f)),
                                                   {0.13f, 0.15f, 0.17f}, 0.78f, 0.42f, MAT_METAL, 0.4f, 0,
                                                   {5.10f, 6.32f, lz}, 0.3f, 1, false));
            out.opaqueInstances.push_back(makeInst(MESH_ARM, t,
                                                   {0.27f, 0.30f, 0.34f}, 0.52f, 0.68f, MAT_METAL, 0.85f, 0,
                                                   {4.2f, 6.1f, lz}, 1.5f, 0, true));
            Mat4 mHead = Mat4::multiply(Mat4::translate(3.05f, 6.38f, lz), Mat4::rotateZ(0.06f));
            out.opaqueInstances.push_back(makeInst(MESH_HEAD, mHead,
                                                   {0.13f, 0.15f, 0.17f}, 0.78f, 0.42f, MAT_METAL, 0.4f, 0,
                                                   {3.05f, 6.38f, lz}, 0.6f, 0, true));
            Mat4 mFins = Mat4::multiply(Mat4::translate(3.14f, 6.45f, lz), Mat4::rotateZ(0.06f));
            out.opaqueInstances.push_back(makeInst(MESH_FINS, mFins,
                                                   {0.27f, 0.30f, 0.34f}, 0.52f, 0.68f, MAT_METAL, 0.85f, 0,
                                                   {3.14f, 6.45f, lz}, 0.5f, 1, false));
            Mat4 mBulb = Mat4::multiply(Mat4::translate(2.96f, 6.32f, lz), Mat4::rotateZ(0.06f));
            out.opaqueInstances.push_back(makeInst(MESH_BULB, mBulb,
                                                   {1.85f, 1.38f, 0.82f}, 0.2f, 0.0f, MAT_EMISSIVE, 0.0f, 0,
                                                   {2.96f, 6.32f, lz}, 0.4f, 0, false));
            out.aoInstances.push_back(makeInst(MESH_CONTACT_AO, Mat4::translate(5.10f, 0.145f, lz),
                                               {0, 0, 0}, 1, 0, MAT_CONTACT_AO, 0, 0, {5.10f, 0.145f, lz}, 0.7f, 1, false));
        }

        // Overhead Highway Gantry every other chunk
        if ((cz & 1) == 0) {
            float gz = zStart + 16.0f;
            out.opaqueInstances.push_back(makeInst(MESH_GANTRY_PILLAR, Mat4::translate(-5.2f, 3.4f, gz),
                                                   {0.45f, 0.48f, 0.52f}, 0.72f, 0.50f, MAT_METAL, 0.5f, 0,
                                                   {-5.2f, 3.4f, gz}, 4.0f, 0, true));
            out.opaqueInstances.push_back(makeInst(MESH_GANTRY_PILLAR, Mat4::translate(5.5f, 3.4f, gz),
                                                   {0.45f, 0.48f, 0.52f}, 0.72f, 0.50f, MAT_METAL, 0.5f, 0,
                                                   {5.5f, 3.4f, gz}, 4.0f, 0, true));
            out.opaqueInstances.push_back(makeInst(MESH_GANTRY_CROSS, Mat4::translate(0.15f, 6.5f, gz),
                                                   {0.45f, 0.48f, 0.52f}, 0.72f, 0.50f, MAT_METAL, 0.5f, 0,
                                                   {0.15f, 6.5f, gz}, 6.0f, 0, true));
            out.opaqueInstances.push_back(makeInst(MESH_SIGN_BOARD, Mat4::translate(-0.6f, 5.8f, gz + 0.2f),
                                                   {0.05f, 0.36f, 0.22f}, 0.45f, 0.2f, MAT_METAL, 0.4f, 0,
                                                   {-0.6f, 5.8f, gz + 0.2f}, 3.0f, 0, true));
        }

        // Roadside Trees along both shoulders of the highway
        for (float dz = 4.0f; dz < CHUNK_SIZE; dz += 12.0f) {
            float tz = zStart + dz + (rand01(seed) - 0.5f) * 3.0f;
            float side = (rand01(seed) > 0.45f) ? 6.9f : -6.6f;
            float hScale = 0.85f + rand01(seed) * 0.65f;
            float phase = rand01(seed) * 6.28f;
            Vec3 treeTint{0.12f + rand01(seed) * 0.08f, 0.28f + rand01(seed) * 0.14f, 0.08f + rand01(seed) * 0.05f};

            Mat4 mTrunk = Mat4::multiply(Mat4::translate(side, 1.4f * hScale, tz),
                                         Mat4::scale(0.32f, 2.8f * hScale, 0.32f));
            out.opaqueInstances.push_back(makeInst(MESH_TREE_TRUNK, mTrunk,
                                                   {0.24f, 0.17f, 0.11f}, 0.92f, 0.0f, MAT_CONCRETE, 0.05f, 0.0f,
                                                   {side, 1.4f * hScale, tz}, 2.2f * hScale, 0, true));

            Mat4 mCanopy = Mat4::multiply(Mat4::translate(side, 3.4f * hScale, tz),
                                          Mat4::scale(1.85f * hScale, 1.65f * hScale, 1.85f * hScale));
            // LOD0 (<75m) & LOD1 (>=75m)
            out.opaqueInstances.push_back(makeInst(MESH_TREE_CANOPY_LOD0, mCanopy,
                                                   treeTint, 0.78f, 0.0f, MAT_VEGETATION, 0.12f, phase,
                                                   {side, 3.4f * hScale, tz}, 2.4f * hScale, 1, true));
            out.opaqueInstances.push_back(makeInst(MESH_TREE_CANOPY_LOD1, mCanopy,
                                                   treeTint, 0.82f, 0.0f, MAT_VEGETATION, 0.10f, phase,
                                                   {side, 3.4f * hScale, tz}, 2.4f * hScale, 2, false));
            out.aoInstances.push_back(makeInst(MESH_CONTACT_AO, Mat4::multiply(Mat4::translate(side, 0.145f, tz), Mat4::scale(2.8f, 1.0f, 2.8f)),
                                               {0, 0, 0}, 1, 0, MAT_CONTACT_AO, 0, 0, {side, 0.145f, tz}, 1.8f, 1, false));
        }
        return;
    }

    // City Block Chunks (|cx| >= 1) -> Delegated to ProceduralCity Brain (Terrain/River + Zoning + Building Grammar)
    if (cityBrain && worldDB) {
        cityBrain->populateCityChunk(cx, cz, CHUNK_SIZE, *worldDB, out.opaqueInstances, out.aoInstances, out.colliders);
    }
}

void WorldManager::updateTraffic(const Vec3& focusPos, const Vec3& playerPos, float dt, float density, float speedMul) {
    const float laneX[4] = {-2.6f, -0.9f, 1.1f, 2.7f};
    const int count = static_cast<int>(std::round(static_cast<float>(vehicles.size()) * std::clamp(density, 0.0f, 1.0f)));
    activeVehicleCount = count;
    const float wrapHalf = 110.0f;

    // Sort indices per lane or check pairwise headway for real braking/collision avoidance
    for (int i = 0; i < count; ++i) {
        TrafficVehicle& v = vehicles[i];
        float dir = (v.lane < 2) ? 1.0f : -1.0f;
        float desiredSpeed = v.baseSpeed * speedMul;
        v.braking = false;

        // Check nearest vehicle ahead in the same lane
        float minGap = 999.0f;
        for (int j = 0; j < count; ++j) {
            if (i == j || vehicles[j].lane != v.lane) continue;
            float dz = (vehicles[j].z - v.z) * dir;
            if (dz > 0.0f) {
                float gap = dz - (v.length + vehicles[j].length) * 0.5f;
                if (gap < minGap) minGap = gap;
            }
        }

        // Intersection Traffic Signal obedience
        if (cityBrain) {
            for (const auto& inter : cityBrain->getIntersections()) {
                if (inter.highwaySignal != SignalState::GREEN) {
                    float dzStop = (inter.z - dir * 5.0f - v.z) * dir;
                    if (dzStop > 0.0f && dzStop < 16.0f && dzStop < minGap) {
                        minGap = dzStop;
                    }
                }
            }
        }

        // Player vehicle awareness (AI brakes if player is in front of them)
        if (std::abs(playerPos.x - v.x) < 1.6f) {
            float pdz = (playerPos.z - v.z) * dir;
            if (pdz > 0.0f) {
                float pGap = pdz - (v.length + 4.2f) * 0.5f;
                if (pGap < minGap) minGap = pGap;
            }
        }

        // Traffic AI Overtaking / Lane Change when blocked by slower vehicle
        if (minGap < 13.0f && minGap > 4.0f) {
            int adjLane = v.lane ^ 1; // Same-direction adjacent lane (0<->1 or 2<->3)
            bool adjClear = true;
            for (int j = 0; j < count; ++j) {
                if (i == j || vehicles[j].lane != adjLane) continue;
                if (std::abs(vehicles[j].z - v.z) < 11.0f) { adjClear = false; break; }
            }
            if (adjClear && std::abs(playerPos.x - laneX[adjLane]) > 1.8f) {
                v.lane = adjLane;
            }
        }
        v.x += (laneX[v.lane] - v.x) * std::min(1.0f, dt * 3.0f);

        if (minGap < 9.5f) {
            desiredSpeed = (minGap < 3.4f) ? 0.0f : desiredSpeed * (minGap - 3.4f) / 6.1f;
            v.braking = true;
        }

        float accel = (desiredSpeed < v.speed) ? 14.0f : 6.0f;
        float prevSpeed = v.speed;
        if (v.speed < desiredSpeed) v.speed = std::min(desiredSpeed, v.speed + accel * dt);
        else if (v.speed > desiredSpeed) v.speed = std::max(desiredSpeed, v.speed - accel * dt);

        // Suspension pitch from acceleration/braking
        float targetPitch = std::clamp((v.speed - prevSpeed) * 0.15f, -0.045f, 0.045f);
        v.pitch += (targetPitch - v.pitch) * std::min(1.0f, dt * 8.0f);

        v.z += dir * v.speed * dt;
        v.wheelAngle += (v.speed * dt) / 0.34f;

        // Stream/wrap vehicles around camera Z
        if (v.z > focusPos.z + wrapHalf) v.z -= wrapHalf * 2.0f;
        if (v.z < focusPos.z - wrapHalf) v.z += wrapHalf * 2.0f;
    }
}

void WorldManager::appendTrafficInstances() {
    for (int i = 0; i < activeVehicleCount; ++i) {
        const TrafficVehicle& v = vehicles[i];
        float dir = (v.lane < 2) ? 1.0f : -1.0f;
        float yaw = (dir > 0.0f) ? 0.0f : 3.14159265f;

        Mat4 baseT = Mat4::multiply(Mat4::translate(v.x, 0.36f, v.z),
                                    Mat4::multiply(Mat4::rotateY(yaw), Mat4::rotateX(v.pitch)));

        // Chassis Lower Body (Car Paint with Clear Coat)
        Mat4 mBody = Mat4::multiply(baseT, Mat4::multiply(Mat4::translate(0.0f, v.height * 0.32f, 0.0f),
                                                          Mat4::scale(v.width, v.height * 0.48f, v.length)));
        frameOpaque.push_back(makeInst(MESH_CAR_BODY, mBody, v.color, 0.16f, 0.55f,
                                       MAT_CAR_PAINT, 1.35f, 0.0f, {v.x, 0.7f, v.z}, v.length * 0.65f, 0, true));

        // Cabin / Glass Greenhouse
        Mat4 mCabin = Mat4::multiply(baseT, Mat4::multiply(Mat4::translate(0.0f, v.height * 0.68f, -v.length * 0.08f),
                                                           Mat4::scale(v.width * 0.86f, v.height * 0.38f, v.length * 0.52f)));
        frameOpaque.push_back(makeInst(MESH_CAR_BODY, mCabin, v.isTruck ? Vec3{0.78f, 0.80f, 0.84f} : Vec3{0.08f, 0.10f, 0.13f},
                                       0.06f, 0.25f, v.isTruck ? MAT_METAL : MAT_GLASS, 1.4f, 0.0f,
                                       {v.x, 1.1f, v.z}, v.length * 0.5f, 0, true));

        // 4 Rotating Wheels (LOD0 < 75m)
        const float wx[2] = {-v.width * 0.46f, v.width * 0.46f};
        const float wz[2] = {-v.length * 0.32f, v.length * 0.32f};
        for (int ix = 0; ix < 2; ++ix) {
            for (int iz = 0; iz < 2; ++iz) {
                Mat4 mWheel = Mat4::multiply(baseT,
                    Mat4::multiply(Mat4::translate(wx[ix], -0.02f, wz[iz]),
                    Mat4::multiply(Mat4::rotateZ(1.5707963f),
                    Mat4::multiply(Mat4::rotateY(v.wheelAngle), Mat4::scale(0.34f, 0.24f, 0.34f)))));
                frameOpaque.push_back(makeInst(MESH_CAR_WHEEL, mWheel, {0.05f, 0.05f, 0.06f}, 0.82f, 0.1f,
                                               MAT_CONCRETE, 0.2f, 0.0f, {v.x, 0.34f, v.z}, 0.5f, 1, false));
            }
        }

        // Front Headlights (Warm White HDR Emissive)
        for (int ix = 0; ix < 2; ++ix) {
            float hx = (ix == 0 ? -0.62f : 0.62f);
            Mat4 mHead = Mat4::multiply(baseT, Mat4::multiply(Mat4::translate(hx, v.height * 0.34f, v.length * 0.505f),
                                                              Mat4::scale(0.32f, 0.14f, 0.06f)));
            frameOpaque.push_back(makeInst(MESH_CAR_BODY, mHead, {2.8f, 2.6f, 2.1f}, 0.1f, 0.0f,
                                           MAT_EMISSIVE, 0.0f, 0.0f, {v.x, 0.7f, v.z + dir * v.length * 0.5f}, 0.4f, 1, false));

            // Rear Taillights (Brighter Red HDR when Braking!)
            Vec3 tailCol = v.braking ? Vec3{4.5f, 0.22f, 0.15f} : Vec3{1.6f, 0.08f, 0.06f};
            Mat4 mTail = Mat4::multiply(baseT, Mat4::multiply(Mat4::translate(hx, v.height * 0.36f, -v.length * 0.505f),
                                                              Mat4::scale(0.34f, 0.14f, 0.06f)));
            frameOpaque.push_back(makeInst(MESH_CAR_BODY, mTail, tailCol, 0.1f, 0.0f,
                                           MAT_EMISSIVE, 0.0f, 0.0f, {v.x, 0.7f, v.z - dir * v.length * 0.5f}, 0.4f, 1, false));
        }

        // Contact AO Shadow under vehicle
        Mat4 mAO = Mat4::multiply(Mat4::translate(v.x, 0.045f, v.z), Mat4::scale(v.width * 2.4f, 1.0f, v.length * 2.2f));
        frameTransparent.push_back(makeInst(MESH_CONTACT_AO, mAO, {0, 0, 0}, 1, 0, MAT_CONTACT_AO, 0, 0,
                                            {v.x, 0.05f, v.z}, v.length, 1, false));
    }

    if (cityBrain) {
        for (const auto& inter : cityBrain->getIntersections()) {
            if (std::abs(inter.z) > 260.0f) continue;
            // Signal pole + light housing on right shoulder
            frameOpaque.push_back(makeInst(MESH_POLE, Mat4::translate(4.35f, 2.8f, inter.z),
                                           {0.15f, 0.16f, 0.18f}, 0.6f, 0.6f, MAT_METAL, 0.4f, 0.0f,
                                           {4.35f, 2.8f, inter.z}, 3.2f, 0, true));
            Vec3 sigCol = (inter.highwaySignal == SignalState::GREEN)  ? Vec3{0.2f, 3.8f, 0.4f}
                        : (inter.highwaySignal == SignalState::YELLOW) ? Vec3{4.0f, 2.8f, 0.2f}
                                                                       : Vec3{4.5f, 0.2f, 0.15f};
            Mat4 mBulb = Mat4::multiply(Mat4::translate(3.85f, 5.4f, inter.z), Mat4::scale(0.45f, 0.9f, 0.35f));
            frameOpaque.push_back(makeInst(MESH_BUILDING_BOX, mBulb, sigCol, 0.1f, 0.0f, MAT_EMISSIVE, 0.0f, 0.0f,
                                           {3.85f, 5.4f, inter.z}, 0.8f, 0, false));
        }
    }
}

void WorldManager::update(const Vec3& camTarget, const Vec3& playerPos, float dt, float trafficDensity, float trafficSpeedMul) {
    if (cityBrain) cityBrain->updateSignals(dt);
    const int centerCX = static_cast<int>(std::floor(camTarget.x / CHUNK_SIZE));
    const int centerCZ = static_cast<int>(std::floor(camTarget.z / CHUNK_SIZE));

    // Unload far chunks (hysteresis +1)
    for (auto it = chunks.begin(); it != chunks.end();) {
        if (std::abs(it->second.cx - centerCX) > streamRadius + 1 ||
            std::abs(it->second.cz - centerCZ) > streamRadius + 1) {
            it = chunks.erase(it);
        } else {
            ++it;
        }
    }

    // Stream in new chunks around camera
    for (int dz = -streamRadius; dz <= streamRadius; ++dz) {
        for (int dx = -streamRadius; dx <= streamRadius; ++dx) {
            int cx = centerCX + dx;
            int cz = centerCZ + dz;
            uint64_t key = chunkKey(cx, cz);
            if (chunks.find(key) == chunks.end()) {
                CityChunk chunk;
                generateChunk(cx, cz, chunk);
                chunks.emplace(key, std::move(chunk));
            }
        }
    }

    updateTraffic(camTarget, playerPos, dt, trafficDensity, trafficSpeedMul);

    frameOpaque.clear();
    frameTransparent.clear();
    frameColliders.clear();
    for (const auto& kv : chunks) {
        const auto& c = kv.second;
        if (frameOpaque.size() + c.opaqueInstances.size() < MAX_GPU_INSTANCES) {
            frameOpaque.insert(frameOpaque.end(), c.opaqueInstances.begin(), c.opaqueInstances.end());
        }
        frameTransparent.insert(frameTransparent.end(), c.aoInstances.begin(), c.aoInstances.end());
        frameColliders.insert(frameColliders.end(), c.colliders.begin(), c.colliders.end());
    }
    appendTrafficInstances();
}

void WorldManager::clampCamera(Vec3& camPos, Vec3& camTarget) const {
    if (camPos.y < 0.08f) camPos.y = 0.08f;
    for (const auto& kv : chunks) {
        for (const auto& box : kv.second.colliders) {
            if (camPos.x > box.minX && camPos.x < box.maxX &&
                camPos.y > box.minY && camPos.y < box.maxY &&
                camPos.z > box.minZ && camPos.z < box.maxZ) {
                camPos.y = box.maxY + 0.5f;
            }
        }
    }
    (void)camTarget;
}

float WorldManager::getNearestTrafficDist(const Vec3& p) const {
    float best = 999.0f;
    for (int i = 0; i < activeVehicleCount; ++i) {
        float dx = vehicles[i].x - p.x;
        float dz = vehicles[i].z - p.z;
        float d = std::sqrt(dx * dx + dz * dz);
        if (d < best) best = d;
    }
    return best;
}

size_t WorldManager::getECSEntityCount() const {
    return worldDB ? worldDB->entityCount() : 0;
}

uint32_t WorldManager::getCitySeed() const {
    return cityBrain ? cityBrain->getSeed() : 20261211u;
}

void WorldManager::regenerateCity(uint32_t newSeed) {
    if (cityBrain) cityBrain->init(newSeed);
    if (worldDB) worldDB->clear();
    chunks.clear();
}
