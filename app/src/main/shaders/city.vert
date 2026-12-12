#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUv;
layout(location = 3) out vec4 vColorRough;
layout(location = 4) out vec4 vMetalMode;
layout(location = 5) out vec4 vShadowCoord;

struct InstanceData {
    mat4 model;
    vec4 colorRough;
    vec4 metalMode;
    vec4 sphereBound;
    uvec4 batchInfo;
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

layout(std430, set = 0, binding = 5) readonly buffer VisibleInstances {
    InstanceData visible[];
};

layout(push_constant) uniform BatchPush {
    uint uBatchOffset;
} pc;

void main() {
    InstanceData inst = visible[pc.uBatchOffset + uint(gl_InstanceIndex)];
    vec3 localPos = inPos;

    // Procedural Wind Sway for Vegetation (materialId == 3)
    if (abs(inst.metalMode.g - 3.0) < 0.25) {
        float phase = inst.metalMode.a;
        float sway = sin(ubo.uTime * 1.85 + phase + localPos.x * 0.7 + localPos.z * 0.5) * 0.085;
        float swayZ = cos(ubo.uTime * 1.45 + phase * 1.3) * 0.055;
        float heightFactor = clamp(localPos.y * 0.35 + 0.5, 0.0, 1.5);
        localPos.x += sway * heightFactor;
        localPos.z += swayZ * heightFactor;
    }

    vec4 wp = inst.model * vec4(localPos, 1.0);
    vWorldPos = wp.xyz;
    vNormal = normalize(mat3(inst.model) * inNormal);
    vUv = inUv;
    vColorRough = inst.colorRough;
    vMetalMode = inst.metalMode;
    vShadowCoord = ubo.uShadowMatrix * wp;
    gl_Position = ubo.uViewProj * wp;
}
