#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in uvec4 inJoints;
layout(location = 4) in vec4 inWeights;

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUv;
layout(location = 3) out vec4 vColorRough;
layout(location = 4) out vec4 vMetalMode;
layout(location = 5) out vec4 vShadowCoord;

struct NPCInstance {
    mat4 model;
    vec4 colorRough;
    uint boneOffset;
    uint pad0;
    uint pad1;
    uint pad2;
};

layout(set = 0, binding = 0) uniform CityUBO {
    mat4 uViewProj;
    mat4 uShadowMatrix;
    vec4 uCameraPos;
    vec4 uSunDir;
    float uTime;
    float uShadowTexel;
    int uUseProbe;
    int uShadowEnabled;
    mat4 uCascade[4];
    vec4 uCascadeSplits;
    vec4 uSunColor;
    vec4 uFog;
    vec4 uResolution;
} ubo;

layout(std430, set = 0, binding = 5) readonly buffer NPCInstances {
    NPCInstance npcs[];
};

layout(std430, set = 0, binding = 8) readonly buffer BoneMatrices {
    mat4 bones[];
};

void main() {
    NPCInstance npc = npcs[gl_InstanceIndex];
    uint bo = npc.boneOffset;

    mat4 skinMat =
        inWeights.x * bones[bo + inJoints.x] +
        inWeights.y * bones[bo + inJoints.y] +
        inWeights.z * bones[bo + inJoints.z] +
        inWeights.w * bones[bo + inJoints.w];

    vec4 localPos = skinMat * vec4(inPos, 1.0);
    vec3 localNorm = mat3(skinMat) * inNormal;

    vec4 wp = npc.model * localPos;
    vWorldPos = wp.xyz;
    vNormal = normalize(mat3(npc.model) * localNorm);
    vUv = inUv;
    vColorRough = npc.colorRough;
    vMetalMode = vec4(0.02, 0.0, 0.15, 0.0); // Concrete/Cloth PBR
    vShadowCoord = ubo.uShadowMatrix * wp;
    gl_Position = ubo.uViewProj * wp;
}
