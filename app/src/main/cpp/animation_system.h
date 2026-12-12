#pragma once
#include "math_utils.h"
#include <vector>
#include <cstdint>

static constexpr int MAX_BONES = 16;

struct SkinnedVertex {
    Vec3 pos;
    Vec3 normal;
    Vec2 uv;
    uint32_t joints[4]{0, 0, 0, 0};
    float weights[4]{1.0f, 0.0f, 0.0f, 0.0f};
};

struct SkinnedMeshData {
    std::vector<SkinnedVertex> vertices;
    std::vector<uint32_t> indices;
};

struct Bone {
    int parent = -1;
    Vec3 restOffset{0, 0, 0};
    Mat4 invBind = Mat4::identity();
};

struct alignas(16) NPCInstanceGPU {
    Mat4 model;
    Vec4 colorRough;
    uint32_t boneOffset = 0;
    uint32_t pad[3]{};
};

struct PedestrianNPC {
    float x = 5.8f;
    float z = 0.0f;
    float dirZ = 1.0f;
    float walkSpeed = 1.45f;
    float phase = 0.0f;
    Vec3 shirtColor{0.2f, 0.45f, 0.78f};
};

class AnimationSystem {
public:
    void init();
    void update(float dt, float elapsed, const Vec3& focusPos);

    SkinnedMeshData createHumanoidSkinnedMesh() const;
    const std::vector<NPCInstanceGPU>& getNPCInstances() const { return npcGPU; }
    const std::vector<Mat4>& getBonePalette() const { return bonePalette; }
    int getNPCCount() const { return static_cast<int>(npcs.size()); }

private:
    void evaluateWalkPose(float phase, Mat4 outMatrices[MAX_BONES]) const;

    std::vector<Bone> skeleton;
    std::vector<PedestrianNPC> npcs;
    std::vector<NPCInstanceGPU> npcGPU;
    std::vector<Mat4> bonePalette;
};
