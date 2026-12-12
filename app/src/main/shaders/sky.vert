#version 450
layout(location = 0) in vec3 inPos;
layout(location = 0) out vec3 vWorldDir;

layout(set = 0, binding = 0) uniform SkyUBO {
    mat4 uViewProj;
    vec4 uCameraPos;
    vec4 uSunDir;
    float uTime;
    float uCloudShadow;
    vec4 uSunColor;
    vec4 uAtmo;
} ubo;

void main() {
    vWorldDir = inPos;
    vec4 wp = vec4(inPos + ubo.uCameraPos.xyz, 1.0);
    gl_Position = ubo.uViewProj * wp;
}
