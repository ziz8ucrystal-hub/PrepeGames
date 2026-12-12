#pragma once
#include "math_utils.h"
#include "world_manager.h"
#include <vector>

struct RigidBody {
    Vec3 pos{0, 0, 0};
    Vec3 vel{0, 0, 0};
    Vec3 halfExtents{0.5f, 0.5f, 0.5f};
    float invMass = 1.0f; // 0 = static
    float restitution = 0.25f;
    float friction = 0.65f;
    float yaw = 0.0f;
    float angularVelY = 0.0f;
    bool active = true;
};

struct WheelState {
    Vec3 localOffset{0, 0, 0};
    float restLength = 0.42f;
    float radius = 0.34f;
    float compression = 0.2f;
    float prevCompression = 0.2f;
    float spinAngle = 0.0f;
    float steerAngle = 0.0f;
    bool grounded = true;
};

struct PlayerVehicle {
    Vec3 pos{0.9f, 0.55f, 4.0f};
    Vec3 vel{0, 0, 0};
    float yaw = 3.14159265f; // Facing -Z along highway
    float angularVel = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;
    float speedKmh = 0.0f;
    float steerInput = 0.0f;
    float throttleInput = 0.0f;
    float brakeInput = 0.0f;
    bool handbrake = false;

    // Suspension & Tire parameters
    float mass = 1450.0f;
    float springK = 28000.0f;
    float damperC = 3200.0f;
    float maxEngineForce = 11500.0f;
    float maxBrakeForce = 16000.0f;
    float tireGrip = 1.05f;
    WheelState wheels[4];

    void reset(const Vec3& startPos);
};

class PhysicsEngine {
public:
    void init();
    void step(float dt, const std::vector<BuildingAABB>& staticColliders);

    PlayerVehicle playerCar;
    std::vector<RigidBody> dynamicProps; // Physics-enabled highway cones/crates

    void setDriveControls(float throttle, float brake, float steer, bool handbrake);
    void appendPhysicsInstances(std::vector<InstanceDataGPU>& opaqueOut,
                                std::vector<InstanceDataGPU>& aoOut) const;

private:
    void stepPlayerVehicle(float dt, const std::vector<BuildingAABB>& staticColliders);
    void stepDynamicBodies(float dt, const std::vector<BuildingAABB>& staticColliders);
    bool resolveBoxAABB(Vec3& pos, Vec3& vel, const Vec3& halfExt, float invMass,
                        float restitution, const BuildingAABB& box);
};
