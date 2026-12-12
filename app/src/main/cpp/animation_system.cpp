#include "animation_system.h"
#include <cmath>
#include <algorithm>

enum HumanoidBone : int {
    BONE_PELVIS = 0,
    BONE_SPINE,
    BONE_HEAD,
    BONE_L_UPPER_ARM,
    BONE_L_FOREARM,
    BONE_R_UPPER_ARM,
    BONE_R_FOREARM,
    BONE_L_THIGH,
    BONE_L_SHIN,
    BONE_R_THIGH,
    BONE_R_SHIN,
    NUM_HUMANOID_BONES
};

void AnimationSystem::init() {
    skeleton.resize(MAX_BONES);
    auto setBone = [&](int idx, int parent, const Vec3& restWorldPos) {
        skeleton[idx].parent = parent;
        Vec3 parentWorld{0, 0, 0};
        if (parent >= 0) {
            // Reconstruct parent world pos from invBind
            parentWorld = {-skeleton[parent].invBind.m[12], -skeleton[parent].invBind.m[13], -skeleton[parent].invBind.m[14]};
        }
        skeleton[idx].restOffset = restWorldPos - parentWorld;
        skeleton[idx].invBind = Mat4::translate(-restWorldPos.x, -restWorldPos.y, -restWorldPos.z);
    };

    setBone(BONE_PELVIS,      -1,               { 0.00f, 0.92f, 0.0f});
    setBone(BONE_SPINE,       BONE_PELVIS,      { 0.00f, 1.15f, 0.0f});
    setBone(BONE_HEAD,        BONE_SPINE,       { 0.00f, 1.56f, 0.0f});
    setBone(BONE_L_UPPER_ARM, BONE_SPINE,       {-0.24f, 1.44f, 0.0f});
    setBone(BONE_L_FOREARM,   BONE_L_UPPER_ARM, {-0.24f, 1.16f, 0.0f});
    setBone(BONE_R_UPPER_ARM, BONE_SPINE,       { 0.24f, 1.44f, 0.0f});
    setBone(BONE_R_FOREARM,   BONE_R_UPPER_ARM, { 0.24f, 1.16f, 0.0f});
    setBone(BONE_L_THIGH,     BONE_PELVIS,      {-0.10f, 0.90f, 0.0f});
    setBone(BONE_L_SHIN,      BONE_L_THIGH,     {-0.10f, 0.48f, 0.0f});
    setBone(BONE_R_THIGH,     BONE_PELVIS,      { 0.10f, 0.90f, 0.0f});
    setBone(BONE_R_SHIN,      BONE_R_THIGH,     { 0.10f, 0.48f, 0.0f});

    npcs.clear();
    const Vec3 shirts[5] = {
        {0.18f, 0.42f, 0.78f},
        {0.76f, 0.22f, 0.20f},
        {0.20f, 0.58f, 0.34f},
        {0.82f, 0.64f, 0.16f},
        {0.62f, 0.64f, 0.68f}
    };
    for (int i = 0; i < 16; ++i) {
        PedestrianNPC npc{};
        npc.x = 5.15f + static_cast<float>(i % 3) * 0.85f;
        npc.z = -55.0f + static_cast<float>(i) * 7.5f;
        npc.dirZ = (i % 2 == 0) ? 1.0f : -1.0f;
        npc.walkSpeed = 1.25f + static_cast<float>(i % 4) * 0.22f;
        npc.phase = static_cast<float>(i) * 0.9f;
        npc.shirtColor = shirts[i % 5];
        npcs.push_back(npc);
    }
}

void AnimationSystem::evaluateWalkPose(float phase, Mat4 outMatrices[MAX_BONES]) const {
    Mat4 local[MAX_BONES];
    Mat4 world[MAX_BONES];
    for (int i = 0; i < MAX_BONES; ++i) {
        local[i] = Mat4::identity();
        outMatrices[i] = Mat4::identity();
    }

    float s = std::sin(phase);
    float c = std::cos(phase);
    float bob = std::abs(s) * 0.04f;

    auto makeLocal = [&](int idx, float rx, float ry, float rz, const Vec3& extraT = {0, 0, 0}) {
        Vec3 off = skeleton[idx].restOffset + extraT;
        Mat4 r = Mat4::multiply(Mat4::rotateY(ry), Mat4::multiply(Mat4::rotateX(rx), Mat4::rotateZ(rz)));
        return Mat4::multiply(Mat4::translate(off.x, off.y, off.z), r);
    };

    local[BONE_PELVIS]      = makeLocal(BONE_PELVIS, 0.04f, s * 0.08f, 0.0f, {0.0f, bob, 0.0f});
    local[BONE_SPINE]       = makeLocal(BONE_SPINE,  0.05f, -s * 0.06f, 0.0f);
    local[BONE_HEAD]        = makeLocal(BONE_HEAD,  -0.04f, s * 0.04f, 0.0f);

    // Opposite arm/leg swing
    local[BONE_L_UPPER_ARM] = makeLocal(BONE_L_UPPER_ARM, -s * 0.55f, 0.0f, 0.06f);
    local[BONE_L_FOREARM]   = makeLocal(BONE_L_FOREARM,   -0.35f - std::max(0.0f, -s) * 0.35f, 0.0f, 0.0f);
    local[BONE_R_UPPER_ARM] = makeLocal(BONE_R_UPPER_ARM,  s * 0.55f, 0.0f, -0.06f);
    local[BONE_R_FOREARM]   = makeLocal(BONE_R_FOREARM,   -0.35f - std::max(0.0f, s) * 0.35f, 0.0f, 0.0f);

    local[BONE_L_THIGH]     = makeLocal(BONE_L_THIGH,  s * 0.62f, 0.0f, 0.0f);
    local[BONE_L_SHIN]      = makeLocal(BONE_L_SHIN,   std::max(0.0f, -c) * 0.78f, 0.0f, 0.0f);
    local[BONE_R_THIGH]     = makeLocal(BONE_R_THIGH, -s * 0.62f, 0.0f, 0.0f);
    local[BONE_R_SHIN]      = makeLocal(BONE_R_SHIN,   std::max(0.0f, c) * 0.78f, 0.0f, 0.0f);

    for (int i = 0; i < NUM_HUMANOID_BONES; ++i) {
        int p = skeleton[i].parent;
        world[i] = (p >= 0) ? Mat4::multiply(world[p], local[i]) : local[i];
        outMatrices[i] = Mat4::multiply(world[i], skeleton[i].invBind);
    }
}

void AnimationSystem::update(float dt, float elapsed, const Vec3& focusPos) {
    (void)elapsed;
    npcGPU.clear();
    bonePalette.resize(npcs.size() * MAX_BONES);

    for (size_t i = 0; i < npcs.size(); ++i) {
        PedestrianNPC& npc = npcs[i];
        npc.z += npc.dirZ * npc.walkSpeed * dt;
        npc.phase += npc.walkSpeed * 3.6f * dt;

        if (npc.z > focusPos.z + 75.0f) npc.z -= 150.0f;
        if (npc.z < focusPos.z - 75.0f) npc.z += 150.0f;

        float yaw = (npc.dirZ > 0.0f) ? 0.0f : 3.14159265f;
        NPCInstanceGPU inst{};
        inst.model = Mat4::multiply(Mat4::translate(npc.x, 0.14f, npc.z), Mat4::rotateY(yaw));
        inst.colorRough = {npc.shirtColor.x, npc.shirtColor.y, npc.shirtColor.z, 0.78f};
        inst.boneOffset = static_cast<uint32_t>(i * MAX_BONES);
        npcGPU.push_back(inst);

        evaluateWalkPose(npc.phase, &bonePalette[inst.boneOffset]);
    }
}

SkinnedMeshData AnimationSystem::createHumanoidSkinnedMesh() const {
    SkinnedMeshData out;
    auto addBoxBone = [&](const Vec3& center, const Vec3& size, uint32_t boneIdx) {
        float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;
        struct Face { Vec3 n; Vec3 p[4]; };
        Face faces[6] = {
            {{ 0, 0, 1}, {{-hx,-hy, hz}, { hx,-hy, hz}, { hx, hy, hz}, {-hx, hy, hz}}},
            {{ 0, 0,-1}, {{ hx,-hy,-hz}, {-hx,-hy,-hz}, {-hx, hy,-hz}, { hx, hy,-hz}}},
            {{ 1, 0, 0}, {{ hx,-hy, hz}, { hx,-hy,-hz}, { hx, hy,-hz}, { hx, hy, hz}}},
            {{-1, 0, 0}, {{-hx,-hy,-hz}, {-hx,-hy, hz}, {-hx, hy, hz}, {-hx, hy,-hz}}},
            {{ 0, 1, 0}, {{-hx, hy, hz}, { hx, hy, hz}, { hx, hy,-hz}, {-hx, hy,-hz}}},
            {{ 0,-1, 0}, {{-hx,-hy,-hz}, { hx,-hy,-hz}, { hx,-hy, hz}, {-hx,-hy, hz}}}
        };
        const Vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (const auto& f : faces) {
            uint32_t base = static_cast<uint32_t>(out.vertices.size());
            for (int k = 0; k < 4; ++k) {
                SkinnedVertex sv{};
                sv.pos = center + f.p[k];
                sv.normal = f.n;
                sv.uv = uvs[k];
                sv.joints[0] = boneIdx;
                sv.weights[0] = 1.0f;
                out.vertices.push_back(sv);
            }
            out.indices.push_back(base + 0); out.indices.push_back(base + 1); out.indices.push_back(base + 2);
            out.indices.push_back(base + 0); out.indices.push_back(base + 2); out.indices.push_back(base + 3);
        }
    };

    addBoxBone({ 0.00f, 0.96f, 0.0f}, {0.30f, 0.18f, 0.18f}, BONE_PELVIS);
    addBoxBone({ 0.00f, 1.26f, 0.0f}, {0.36f, 0.42f, 0.20f}, BONE_SPINE);
    addBoxBone({ 0.00f, 1.62f, 0.0f}, {0.20f, 0.22f, 0.20f}, BONE_HEAD);
    addBoxBone({-0.25f, 1.30f, 0.0f}, {0.11f, 0.28f, 0.11f}, BONE_L_UPPER_ARM);
    addBoxBone({-0.25f, 1.02f, 0.0f}, {0.09f, 0.26f, 0.09f}, BONE_L_FOREARM);
    addBoxBone({ 0.25f, 1.30f, 0.0f}, {0.11f, 0.28f, 0.11f}, BONE_R_UPPER_ARM);
    addBoxBone({ 0.25f, 1.02f, 0.0f}, {0.09f, 0.26f, 0.09f}, BONE_R_FOREARM);
    addBoxBone({-0.10f, 0.69f, 0.0f}, {0.13f, 0.42f, 0.14f}, BONE_L_THIGH);
    addBoxBone({-0.10f, 0.24f, 0.0f}, {0.11f, 0.46f, 0.12f}, BONE_L_SHIN);
    addBoxBone({ 0.10f, 0.69f, 0.0f}, {0.13f, 0.42f, 0.14f}, BONE_R_THIGH);
    addBoxBone({ 0.10f, 0.24f, 0.0f}, {0.11f, 0.46f, 0.12f}, BONE_R_SHIN);
    return out;
}
