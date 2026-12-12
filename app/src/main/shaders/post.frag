#version 450
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform PostUBO {
    float uTime;
    int uEnableBloom;
    int uDebugMode;
    int uPad;
    float uExposure;
} ubo;

layout(set = 0, binding = 1) uniform sampler2D uCompositeInput;
layout(set = 0, binding = 2) uniform sampler2D uBloomTex;

float ign(vec2 uv) {
    vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
    return fract(magic.z * fract(dot(uv, magic.xy)));
}

vec3 ACESFitted(vec3 color) {
    mat3 ACESInputMat = mat3(
        0.59719, 0.07600, 0.02840,
        0.35458, 0.90834, 0.13383,
        0.04823, 0.01566, 0.83777
    );
    mat3 ACESOutputMat = mat3(
        1.60475, -0.10208, -0.00327,
       -0.53108,  1.10813, -0.07276,
       -0.07367, -0.00605,  1.07602
    );
    color = ACESInputMat * color;
    vec3 a = color * (color + 0.0245786) - 0.000090537;
    vec3 b = color * (0.983729 * color + 0.4329510) + 0.238081;
    return clamp(ACESOutputMat * (a / b), 0.0, 1.0);
}

void main() {
    vec3 col = texture(uCompositeInput, vUv).rgb;
    if (ubo.uDebugMode > 0) {
        outColor = vec4(col, 1.0);
        return;
    }
    if (ubo.uEnableBloom == 1) {
        // Multi-scale bloom: half-res base + mip pyramid, energy-conserving weights.
        vec3 bloom = textureLod(uBloomTex, vUv, 0.0).rgb * 0.42
                   + textureLod(uBloomTex, vUv, 1.0).rgb * 0.30
                   + textureLod(uBloomTex, vUv, 2.0).rgb * 0.18
                   + textureLod(uBloomTex, vUv, 3.0).rgb * 0.10;
        col += bloom;
    }
    col *= max(ubo.uExposure, 0.25); // histogram auto-exposure, floor from B
    col = ACESFitted(col);
    col = pow(col, vec3(1.0 / 2.2));
    // Rich grade (his tuned look): deep shadows, real contrast, saturated
    // colour - never the washed flat default.
    col = clamp((col - 0.035) / 0.93, 0.0, 1.0);            // black point
    col = mix(col, col * col * (3.0 - 2.0 * col), 0.34);    // contrast S
    float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
    float sat = 1.22 + 0.25 * (1.0 - abs(lum * 2.0 - 1.0)); // vibrance
    col = clamp(mix(vec3(lum), col, sat), 0.0, 1.0);
    col.r *= 1.045; col.g *= 1.005; col.b *= 0.955;         // warm sun
    // Subtle vignette (merged from B)
    vec2 vDist = vUv - 0.5;
    col *= 1.0 - dot(vDist, vDist) * 0.22;
    float noise = ign(gl_FragCoord.xy + fract(ubo.uTime) * 60.0);
    col += (noise - 0.5) * 0.014;
    outColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
