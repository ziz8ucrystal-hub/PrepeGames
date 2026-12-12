#version 450
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform TaaUBO {
    mat4 uInvViewProj_NoJitter;
    mat4 uPrevViewProj_NoJitter;
    vec2 uCurrentJitter;
    vec2 uPreviousJitter;
    vec2 uResolution;
    int uHistoryValid;
} ubo;

layout(set = 0, binding = 1) uniform sampler2D uCurrentTex;
layout(set = 0, binding = 2) uniform sampler2D uHistoryTex;
layout(set = 0, binding = 3) uniform sampler2D uDepthTex;

vec3 RGBtoYCoCg(vec3 c) {
    return vec3(
        0.25 * c.r + 0.5 * c.g + 0.25 * c.b,
        0.5 * c.r - 0.5 * c.b,
       -0.25 * c.r + 0.5 * c.g - 0.25 * c.b
    );
}
vec3 YCoCgtoRGB(vec3 y) {
    float t = y.x - y.z;
    return vec3(t + y.y, y.x + y.z, t - y.y);
}

void main() {
    vec3 col = texture(uCurrentTex, vUv).rgb;
    if (ubo.uHistoryValid == 1) {
        float depth = texture(uDepthTex, vUv).r;
        vec2 unjitteredUV = vUv - ubo.uCurrentJitter;
        vec4 clipPos = vec4(unjitteredUV * 2.0 - 1.0, depth, 1.0);
        vec4 worldPos = ubo.uInvViewProj_NoJitter * clipPos;
        worldPos /= worldPos.w;
        vec4 prevClip = ubo.uPrevViewProj_NoJitter * worldPos;
        vec2 prevUV = (prevClip.xy / prevClip.w) * 0.5 + 0.5 + ubo.uPreviousJitter;

        if (prevUV.x > 0.005 && prevUV.x < 0.995 && prevUV.y > 0.005 && prevUV.y < 0.995) {
            vec2 texel = 1.0 / ubo.uResolution;
            vec3 m1 = vec3(0.0), m2 = vec3(0.0);
            for (int x = -1; x <= 1; x++) {
                for (int y = -1; y <= 1; y++) {
                    vec3 s = RGBtoYCoCg(texture(uCurrentTex, vUv + vec2(float(x), float(y)) * texel).rgb);
                    m1 += s;
                    m2 += s * s;
                }
            }
            vec3 mean = m1 / 9.0;
            vec3 stddev = sqrt(max(m2 / 9.0 - mean * mean, vec3(0.0)));
            vec3 nMin = mean - 1.25 * stddev;
            vec3 nMax = mean + 1.25 * stddev;

            vec3 histYCoCg = clamp(RGBtoYCoCg(texture(uHistoryTex, prevUV).rgb), nMin, nMax);
            vec3 histRGB = YCoCgtoRGB(histYCoCg);
            float speed = length((vUv - prevUV) * ubo.uResolution);
            float blend = mix(0.86, 0.35, clamp(speed * 0.15, 0.0, 1.0));
            col = mix(col, histRGB, blend);
        }
    }
    outColor = vec4(col, 1.0);
}
