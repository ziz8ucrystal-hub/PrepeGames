#version 450
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform BloomUBO {
    vec2 uSunScreenPos;
    float uSunVisible;
    float uBloomStrength;
} ubo;

layout(set = 0, binding = 1) uniform sampler2D uSceneTex;

void main() {
    vec3 col = vec3(0.0);
    vec2 offs[5] = vec2[5](
        vec2(0.0, 0.0),
        vec2(0.003, 0.003),
        vec2(-0.003, 0.003),
        vec2(0.003, -0.003),
        vec2(-0.003, -0.003)
    );
    for (int i = 0; i < 5; i++) {
        vec3 s = texture(uSceneTex, vUv + offs[i]).rgb;
        float lum = dot(s, vec3(0.2126, 0.7152, 0.0722));
        col += max(s - 1.15, vec3(0.0)) * (lum > 1.15 ? 1.0 : 0.0);
    }
    col /= 5.0;

    if (ubo.uSunVisible > 0.0) {
        vec2 delta = (vUv - ubo.uSunScreenPos) * (1.0 / 12.0) * 0.55;
        vec2 uv = vUv;
        float illumDecay = 1.0;
        vec3 shafts = vec3(0.0);
        for (int i = 0; i < 12; i++) {
            uv -= delta;
            vec3 s = texture(uSceneTex, clamp(uv, 0.0, 1.0)).rgb;
            float l = dot(s, vec3(0.2126, 0.7152, 0.0722));
            shafts += s * smoothstep(2.0, 6.0, l) * illumDecay * 0.08;
            illumDecay *= 0.90;
        }
        col += shafts * ubo.uSunVisible * 0.65;
    }
    outColor = vec4(col * ubo.uBloomStrength, 1.0);
}
