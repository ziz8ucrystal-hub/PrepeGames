#version 450
layout(location = 0) in vec3 inPos;

struct InstanceData {
    mat4 model;
    vec4 colorRough;
    vec4 metalMode;
    vec4 sphereBound;
    uvec4 batchInfo;
};

layout(set = 0, binding = 0) uniform ShadowUBO {
    mat4 uShadowViewProj;
} ubo;

layout(std430, set = 0, binding = 1) readonly buffer ShadowVisibleInstances {
    InstanceData visible[];
};

layout(push_constant) uniform BatchPush {
    mat4 uCascadeVP;
    uint uBatchOffset;
} pc;

void main() {
    InstanceData inst = visible[pc.uBatchOffset + uint(gl_InstanceIndex)];
    gl_Position = pc.uCascadeVP * inst.model * vec4(inPos, 1.0);
}
