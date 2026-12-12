#include "physics_engine.h"
#include <cmath>
#include <algorithm>

void PlayerVehicle::reset(const Vec3& startPos) {
    pos = startPos;
    vel = {0, 0, 0};
    yaw = 3.14159265f;
    angularVel = 0.0f;
    pitch = 0.0f;
    roll = 0.0f;
    speedKmh = 0.0f;
    // FL, FR, RL, RR
    wheels[0].localOffset = {-0.84f, 0.0f,  1.35f};
    wheels[1].localOffset = { 0.84f, 0.0f,  1.35f};
    wheels[2].localOffset = {-0.84f, 0.0f, -1.35f};
    wheels[3].localOffset = { 0.84f, 0.0f, -1.35f};
    for (auto& w : wheels) {
        w.compression = 0.18f;
        w.prevCompression = 0.18f;
        w.spinAngle = 0.0f;
        w.steerAngle = 0.0f;
        w.grounded = true;
    }
}

void PhysicsEngine::init() {
    playerCar.reset({1.1f, 0.58f, 6.0f});
    dynamicProps.clear();

    // Spawn 16 physics-enabled roadside barrels/crates along the shoulder
    for (int i = 0; i < 16; ++i) {
        RigidBody rb{};
        rb.pos = {3.85f, 0.45f, -30.0f + static_cast<float>(i) * 5.5f};
        rb.halfExtents = {0.32f, 0.42f, 0.32f};
        rb.invMass = 1.0f / 28.0f;
        rb.restitution = 0.35f;
        rb.friction = 0.72f;
        dynamicProps.push_back(rb);
    }
}

void PhysicsEngine::setDriveControls(float throttle, float brake, float steer, bool handbrake) {
    playerCar.throttleInput = std::clamp(throttle, -1.0f, 1.0f);
    playerCar.brakeInput = std::clamp(brake, 0.0f, 1.0f);
    playerCar.steerInput = std::clamp(steer, -1.0f, 1.0f);
    playerCar.handbrake = handbrake;
}

bool PhysicsEngine::resolveBoxAABB(Vec3& pos, Vec3& vel, const Vec3& halfExt, float invMass,
                                   float restitution, const BuildingAABB& box) {
    float minX = pos.x - halfExt.x, maxX = pos.x + halfExt.x;
    float minY = pos.y - halfExt.y, maxY = pos.y + halfExt.y;
    float minZ = pos.z - halfExt.z, maxZ = pos.z + halfExt.z;

    if (maxX <= box.minX || minX >= box.maxX ||
        maxY <= box.minY || minY >= box.maxY ||
        maxZ <= box.minZ || minZ >= box.maxZ) {
        return false;
    }

    float ox1 = box.maxX - minX, ox2 = maxX - box.minX;
    float oy1 = box.maxY - minY, oy2 = maxY - box.minY;
    float oz1 = box.maxZ - minZ, oz2 = maxZ - box.minZ;

    float penX = (ox1 < ox2) ? ox1 : -ox2;
    float penY = (oy1 < oy2) ? oy1 : -oy2;
    float penZ = (oz1 < oz2) ? oz1 : -oz2;

    Vec3 normal{0, 0, 0};
    float absX = std::abs(penX), absY = std::abs(penY), absZ = std::abs(penZ);
    if (absX <= absY && absX <= absZ) {
        pos.x += penX;
        normal.x = (penX > 0) ? 1.0f : -1.0f;
    } else if (absY <= absX && absY <= absZ) {
        pos.y += penY;
        normal.y = (penY > 0) ? 1.0f : -1.0f;
    } else {
        pos.z += penZ;
        normal.z = (penZ > 0) ? 1.0f : -1.0f;
    }

    float vn = Vec3::dot(vel, normal);
    if (vn < 0.0f && invMass > 0.0f) {
        vel = vel - normal * ((1.0f + restitution) * vn);
    }
    return true;
}

void PhysicsEngine::stepPlayerVehicle(float dt, const std::vector<BuildingAABB>& staticColliders) {
    if (dt <= 0.0f) return;

    Vec3 forward{std::sin(playerCar.yaw), 0.0f, std::cos(playerCar.yaw)};
    Vec3 right{std::cos(playerCar.yaw), 0.0f, -std::sin(playerCar.yaw)};

    float forwardVel = Vec3::dot(playerCar.vel, forward);
    float lateralVel = Vec3::dot(playerCar.vel, right);

    // 4-Wheel Raycast Suspension against road crown height
    float totalSuspForce = 0.0f;
    float pitchTorque = 0.0f;
    float rollTorque = 0.0f;
    const float targetSteer = playerCar.steerInput * 0.52f;

    for (int i = 0; i < 4; ++i) {
        WheelState& w = playerCar.wheels[i];
        w.prevCompression = w.compression;
        if (i < 2) w.steerAngle += (targetSteer - w.steerAngle) * std::min(1.0f, dt * 10.0f);

        Vec3 wheelWorld = playerCar.pos + right * w.localOffset.x + forward * w.localOffset.z;
        float groundY = (wheelWorld.x > 4.2f) ? 0.14f : 0.04f;
        float rayHitDist = wheelWorld.y - groundY - w.radius;

        if (rayHitDist < w.restLength) {
            w.grounded = true;
            w.compression = std::clamp(w.restLength - rayHitDist, 0.0f, w.restLength);
            float compVel = (w.compression - w.prevCompression) / dt;
            float fSpring = playerCar.springK * w.compression + playerCar.damperC * compVel;
            fSpring = std::max(0.0f, fSpring);
            totalSuspForce += fSpring;
            pitchTorque += fSpring * w.localOffset.z * 0.000018f;
            rollTorque  += fSpring * w.localOffset.x * 0.000022f;
        } else {
            w.grounded = false;
            w.compression = 0.0f;
        }
        w.spinAngle += (forwardVel * dt) / w.radius;
    }

    // Vertical gravity + suspension integration
    float accelY = (totalSuspForce / playerCar.mass) - 9.81f;
    playerCar.vel.y += accelY * dt;
    playerCar.pos.y += playerCar.vel.y * dt;
    if (playerCar.pos.y < 0.45f) {
        playerCar.pos.y = 0.45f;
        if (playerCar.vel.y < 0.0f) playerCar.vel.y = 0.0f;
    }

    // Longitudinal Engine + Brake + Drag Forces
    float driveForce = playerCar.throttleInput * playerCar.maxEngineForce;
    if (playerCar.brakeInput > 0.01f) {
        if (forwardVel > 0.5f) driveForce -= playerCar.brakeInput * playerCar.maxBrakeForce;
        else if (forwardVel < -0.5f) driveForce += playerCar.brakeInput * playerCar.maxBrakeForce;
        else driveForce -= playerCar.brakeInput * playerCar.maxEngineForce * 0.55f; // Reverse
    }

    float dragForce = -forwardVel * std::abs(forwardVel) * 0.42f - forwardVel * 18.0f;
    float longAccel = (driveForce + dragForce) / playerCar.mass;
    forwardVel += longAccel * dt;

    // Lateral Tire Friction (Reduced grip when handbrake is pulled for drifting)
    float latGrip = playerCar.handbrake ? 1.8f : (playerCar.tireGrip * 7.5f);
    lateralVel -= lateralVel * std::min(1.0f, latGrip * dt);

    // Ackermann Bicycle Steering
    float speedFactor = std::clamp(std::abs(forwardVel) / 6.0f, 0.0f, 1.0f);
    float steerSign = (forwardVel >= -0.1f) ? 1.0f : -1.0f;
    float yawRate = targetSteer * 2.4f * speedFactor * steerSign;
    if (playerCar.handbrake) yawRate *= 1.45f;
    playerCar.yaw += yawRate * dt;

    Vec3 newFwd{std::sin(playerCar.yaw), 0.0f, std::cos(playerCar.yaw)};
    Vec3 newRight{std::cos(playerCar.yaw), 0.0f, -std::sin(playerCar.yaw)};
    playerCar.vel.x = newFwd.x * forwardVel + newRight.x * lateralVel;
    playerCar.vel.z = newFwd.z * forwardVel + newRight.z * lateralVel;

    playerCar.pos.x += playerCar.vel.x * dt;
    playerCar.pos.z += playerCar.vel.z * dt;

    // Visual body pitch & roll from suspension + cornering G-force
    float targetPitch = std::clamp(-longAccel * 0.008f + pitchTorque, -0.07f, 0.07f);
    float targetRoll  = std::clamp(lateralVel * 0.015f + rollTorque, -0.09f, 0.09f);
    playerCar.pitch += (targetPitch - playerCar.pitch) * std::min(1.0f, dt * 10.0f);
    playerCar.roll  += (targetRoll - playerCar.roll) * std::min(1.0f, dt * 10.0f);
    playerCar.speedKmh = std::abs(forwardVel) * 3.6f;

    // Guardrail barrier on left side (-4.4m)
    if (playerCar.pos.x < -3.75f) {
        playerCar.pos.x = -3.75f;
        if (playerCar.vel.x < 0.0f) playerCar.vel.x *= -0.35f;
    }

    // Static building AABB collision
    Vec3 carHalf{0.95f, 0.65f, 2.15f};
    for (const auto& box : staticColliders) {
        resolveBoxAABB(playerCar.pos, playerCar.vel, carHalf, 1.0f / playerCar.mass, 0.25f, box);
    }

    // Dynamic prop collision (player car pushes barrels/crates)
    for (auto& rb : dynamicProps) {
        if (!rb.active) continue;
        Vec3 d = rb.pos - playerCar.pos;
        float dist = d.length();
        float minDist = 1.65f;
        if (dist < minDist && dist > 1e-4f) {
            Vec3 n = d * (1.0f / dist);
            rb.pos = rb.pos + n * (minDist - dist);
            rb.vel = rb.vel + n * std::max(4.0f, playerCar.vel.length() * 1.15f);
            rb.vel.y += 2.2f;
        }
    }
}

void PhysicsEngine::stepDynamicBodies(float dt, const std::vector<BuildingAABB>& staticColliders) {
    for (auto& rb : dynamicProps) {
        if (!rb.active) continue;
        rb.vel.y -= 9.81f * dt;
        rb.pos = rb.pos + rb.vel * dt;

        float floorY = ((rb.pos.x > 4.2f) ? 0.14f : 0.02f) + rb.halfExtents.y;
        if (rb.pos.y < floorY) {
            rb.pos.y = floorY;
            if (rb.vel.y < -0.5f) rb.vel.y *= -rb.restitution;
            else rb.vel.y = 0.0f;
            rb.vel.x *= std::max(0.0f, 1.0f - rb.friction * 6.0f * dt);
            rb.vel.z *= std::max(0.0f, 1.0f - rb.friction * 6.0f * dt);
        }

        for (const auto& box : staticColliders) {
            resolveBoxAABB(rb.pos, rb.vel, rb.halfExtents, rb.invMass, rb.restitution, box);
        }
    }
}

void PhysicsEngine::step(float dt, const std::vector<BuildingAABB>& staticColliders) {
    stepPlayerVehicle(dt, staticColliders);
    stepDynamicBodies(dt, staticColliders);
}

void PhysicsEngine::appendPhysicsInstances(std::vector<InstanceDataGPU>& opaqueOut,
                                           std::vector<InstanceDataGPU>& aoOut) const {
    auto pushInst = [&](CityMeshId meshId, const Mat4& model, const Vec3& col, float rough,
                        float metal, CityMaterialId matId, float envInt,
                        const Vec3& bc, float br, uint32_t lod, bool shadow) {
        InstanceDataGPU inst{};
        inst.model = model;
        inst.colorRough = {col.x, col.y, col.z, rough};
        inst.metalMode = {metal, static_cast<float>(matId), envInt, 0.0f};
        inst.sphereBound = {bc.x, bc.y, bc.z, br};
        inst.batchInfo[0] = static_cast<uint32_t>(meshId);
        inst.batchInfo[1] = lod;
        inst.batchInfo[2] = shadow ? 1u : 0u;
        inst.batchInfo[3] = 0u;
        opaqueOut.push_back(inst);
    };

    // Player Drivable Sports Coupe
    const PlayerVehicle& c = playerCar;
    Mat4 baseT = Mat4::multiply(Mat4::translate(c.pos.x, c.pos.y, c.pos.z),
                 Mat4::multiply(Mat4::rotateY(c.yaw),
                 Mat4::multiply(Mat4::rotateX(c.pitch), Mat4::rotateZ(c.roll))));

    // Sports Car Body (Metallic Sunset Orange Car Paint + Clear Coat)
    Mat4 mBody = Mat4::multiply(baseT, Mat4::multiply(Mat4::translate(0.0f, 0.12f, 0.0f), Mat4::scale(1.92f, 0.62f, 4.35f)));
    pushInst(MESH_CAR_BODY, mBody, {0.92f, 0.34f, 0.05f}, 0.14f, 0.65f, MAT_CAR_PAINT, 1.55f, c.pos, 2.8f, 0, true);

    // Cabin Greenhouse
    Mat4 mCab = Mat4::multiply(baseT, Mat4::multiply(Mat4::translate(0.0f, 0.56f, -0.25f), Mat4::scale(1.62f, 0.46f, 2.15f)));
    pushInst(MESH_CAR_BODY, mCab, {0.06f, 0.08f, 0.11f}, 0.05f, 0.25f, MAT_GLASS, 1.6f, c.pos, 2.2f, 0, true);

    // 4 Articulated Wheels (Suspension Compression + Steering + Spin)
    for (int i = 0; i < 4; ++i) {
        const WheelState& w = c.wheels[i];
        float wy = -0.20f + w.compression * 0.45f;
        Mat4 mW = Mat4::multiply(baseT,
                  Mat4::multiply(Mat4::translate(w.localOffset.x, wy, w.localOffset.z),
                  Mat4::multiply(Mat4::rotateY(w.steerAngle),
                  Mat4::multiply(Mat4::rotateZ(1.5707963f),
                  Mat4::multiply(Mat4::rotateY(w.spinAngle), Mat4::scale(0.35f, 0.26f, 0.35f))))));
        pushInst(MESH_CAR_WHEEL, mW, {0.05f, 0.05f, 0.06f}, 0.80f, 0.12f, MAT_CONCRETE, 0.2f, c.pos, 0.6f, 0, false);
    }

    // Headlights & Brake Taillights
    for (int ix = 0; ix < 2; ++ix) {
        float hx = (ix == 0 ? -0.68f : 0.68f);
        Mat4 mHead = Mat4::multiply(baseT, Mat4::multiply(Mat4::translate(hx, 0.16f, 2.18f), Mat4::scale(0.36f, 0.14f, 0.06f)));
        pushInst(MESH_CAR_BODY, mHead, {3.4f, 3.1f, 2.4f}, 0.1f, 0.0f, MAT_EMISSIVE, 0.0f, c.pos, 0.5f, 0, false);

        Vec3 tailCol = (c.brakeInput > 0.05f || c.handbrake) ? Vec3{5.2f, 0.25f, 0.15f} : Vec3{1.8f, 0.08f, 0.06f};
        Mat4 mTail = Mat4::multiply(baseT, Mat4::multiply(Mat4::translate(hx, 0.22f, -2.18f), Mat4::scale(0.42f, 0.14f, 0.06f)));
        pushInst(MESH_CAR_BODY, mTail, tailCol, 0.1f, 0.0f, MAT_EMISSIVE, 0.0f, c.pos, 0.5f, 0, false);
    }

    // Contact Shadow AO under Player Car
    InstanceDataGPU ao{};
    ao.model = Mat4::multiply(Mat4::translate(c.pos.x, 0.05f, c.pos.z),
               Mat4::multiply(Mat4::rotateY(c.yaw), Mat4::scale(4.2f, 1.0f, 8.6f)));
    ao.metalMode = {0, static_cast<float>(MAT_CONTACT_AO), 0, 0};
    ao.sphereBound = {c.pos.x, 0.05f, c.pos.z, 4.5f};
    ao.batchInfo[0] = static_cast<uint32_t>(MESH_CONTACT_AO);
    ao.batchInfo[1] = 0;
    aoOut.push_back(ao);

    // Dynamic Rigid Body Props (Safety Barrels / Crates)
    for (const auto& rb : dynamicProps) {
        if (!rb.active) continue;
        Mat4 mProp = Mat4::multiply(Mat4::translate(rb.pos.x, rb.pos.y, rb.pos.z),
                                    Mat4::scale(rb.halfExtents.x * 2.0f, rb.halfExtents.y * 2.0f, rb.halfExtents.z * 2.0f));
        pushInst(MESH_PEDESTAL, mProp, {0.88f, 0.36f, 0.04f}, 0.42f, 0.1f, MAT_CAR_PAINT, 0.8f, rb.pos, 0.8f, 1, true);
    }
}
