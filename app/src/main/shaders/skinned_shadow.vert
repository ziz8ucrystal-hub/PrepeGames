#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in uvec4 inJoints;
layout(location = 4) in vec4 inWeights;

struct NPCInstance {
    mat4 model;
    vec4 colorRough;
    uint boneOffset;
    uint pad0;
    uint pad1;
    uint pad2;
};

layout(set = 0, binding = 0) uniform ShadowUBO {
    mat4 uShadowViewProj;
} ubo;

layout(std430, set = 0, binding = 1) readonly buffer NPCInstances {
    NPCInstance npcs[];
};

layout(push_constant) uniform ShadowPush { mat4 uCascadeVP; } pc;
layout(std430, set = 0, binding = 2) readonly buffer BoneMatrices {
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
    vec4 wp = npc.model * (skinMat * vec4(inPos, 1.0));
    gl_Position = pc.uCascadeVP * wp;
}
