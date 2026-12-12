#version 450
layout(location = 0) in vec3 inPos;
layout(set = 0, binding = 0) uniform ShadowUBO {
    mat4 uShadowViewProj;
} ubo;
layout(push_constant) uniform ModelPush {
    mat4 uModel;
} pc;
void main() {
    gl_Position = ubo.uShadowViewProj * pc.uModel * vec4(inPos, 1.0);
}
