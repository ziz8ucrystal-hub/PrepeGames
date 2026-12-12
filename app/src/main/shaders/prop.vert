#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUv;

layout(set = 0, binding = 0) uniform PropUBO {
    mat4 uViewProj;
    vec4 uCameraPos;
    vec4 uSunDir;
    int uUseProbe;
} ubo;

layout(push_constant) uniform PropPush {
    mat4 uModel;
    vec4 uColorRough;   // rgb = linear base color, a = roughness
    vec4 uMetalMode;    // r = metalness, g = mode (0=PBR, 1=Emissive, 2=ContactShadow), b = envIntensity
} pc;

void main() {
    vec4 wp = pc.uModel * vec4(inPos, 1.0);
    vWorldPos = wp.xyz;
    vNormal = normalize(mat3(pc.uModel) * inNormal);
    vUv = inUv;
    gl_Position = ubo.uViewProj * wp;
}
