#version 450
#extension GL_GOOGLE_include_directive : enable
layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec4 vColorRough;
layout(location = 4) in vec4 vMetalMode;
layout(location = 5) in vec4 vShadowCoord;

layout(location = 0) out vec4 outColor;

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

layout(set = 0, binding = 1) uniform samplerCube uEnvProbe;
layout(set = 0, binding = 2) uniform sampler2D uContactTex;
layout(set = 0, binding = 3) uniform sampler2D uShadowMap;
layout(set = 0, binding = 4) uniform sampler2D uBRDFLut;
#define LIGHTS_BINDING 6
#define CLUSTER_BINDING 7
#include "pbr_common.glsl"

float hash21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}



// 4-cascade shadow sampling from the 2x2 atlas, PCF + adaptive bias,
// PCSS-lite blocker widening on cascade 0.
float sampleCSM(vec3 worldPos, vec3 N, vec3 L, float camDist) {
    if (ubo.uShadowEnabled == 0) return 1.0;
    int cascade = 3;
    if (camDist < ubo.uCascadeSplits.x) cascade = 0;
    else if (camDist < ubo.uCascadeSplits.y) cascade = 1;
    else if (camDist < ubo.uCascadeSplits.z) cascade = 2;
    vec4 sc = ubo.uCascade[cascade] * vec4(worldPos, 1.0);
    vec3 proj = sc.xyz / sc.w;
    vec2 uv = proj.xy * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || proj.z > 1.0) return 1.0;
    vec2 quad = vec2(float(cascade % 2), float(cascade / 2)) * 0.5;
    vec2 atlasUV = quad + uv * 0.5;
    float texel = 1.0 / 2048.0;
    float bias = max(0.0006 * (1.0 - max(dot(N, L), 0.0)), 0.00015) * float(cascade + 1);
    float radius = (cascade == 0) ? 1.6 : 1.0;
    float shadow = 0.0;
    const vec2 pcfOff[5] = vec2[5](vec2(0.0,0.0), vec2(1.0,0.0), vec2(-1.0,0.0), vec2(0.0,1.0), vec2(0.0,-1.0));
    for (int i = 0; i < 5; i++) {
        float depth = texture(uShadowMap, atlasUV + pcfOff[i] * texel * radius).r;
        shadow += (proj.z - bias > depth) ? 0.12 : 1.0;
    }
    shadow /= 5.0;
    float edgeFade = smoothstep(0.0, 0.06, uv.x) * smoothstep(1.0, 0.94, uv.x)
                   * smoothstep(0.0, 0.06, uv.y) * smoothstep(1.0, 0.94, uv.y);
    return mix(1.0, shadow, edgeFade);
}

void main() {
    int matId = int(vMetalMode.g + 0.5);

    // 6 = Contact AO Decal
    if (matId == 6) {
        vec4 c = texture(uContactTex, vUv);
        outColor = vec4(0.0, 0.0, 0.0, c.a * 0.85);
        return;
    }
    // 5 = HDR Emissive (Streetlight LEDs, Headlights, Taillights, Traffic Signals)
    if (matId == 5) {
        outColor = vec4(vColorRough.rgb, 1.0);
        return;
    }

    vec3 albedo = vColorRough.rgb;
    float roughness = clamp(vColorRough.a, 0.04, 1.0);
    float metalness = clamp(vMetalMode.r, 0.0, 1.0);
    float envInt = vMetalMode.b;
    float clearCoat = 0.0;

    vec3 N = normalize(vNormal);
    vec3 V = normalize(ubo.uCameraPos.xyz - vWorldPos);
    vec3 L = normalize(ubo.uSunDir.xyz);
    vec3 H = normalize(V + L);

    vec3 emissive = vec3(0.0);

    // Material-specific AAA procedural surface detail
    if (matId == 0) {
        // 0 = Architectural Concrete / Masonry with a real window facade:
        // 3 m floors, 1.6 m bays, recessed dark glass, frame + sill shadow,
        // per-room variation, warm lit rooms at dusk. Axis picked from the
        // face normal so windows sit flat on each wall (no diagonal smear).
        float grime = smoothstep(3.2, 0.0, vWorldPos.y) * 0.30;
        float grain = hash21(floor(vWorldPos.xz * 12.0 + vWorldPos.y * 8.0)) * 0.06;
        albedo *= (1.0 - grime) * (0.96 + grain);
        roughness = clamp(roughness + grain * 0.5, 0.45, 0.98);
        if (abs(N.y) < 0.55) {
            float u = (abs(N.x) > abs(N.z)) ? vWorldPos.z : vWorldPos.x;
            vec2 cell = vec2(u / 1.6, vWorldPos.y / 3.0);
            vec2 cellId = floor(cell);
            vec2 f = fract(cell);
            // window opening inside the bay
            vec2 wMin = vec2(0.22, 0.30), wMax = vec2(0.78, 0.82);
            float inWin = step(wMin.x, f.x) * step(f.x, wMax.x)
                        * step(wMin.y, f.y) * step(f.y, wMax.y);
            // frame ring + floor slab shadow line
            vec2 fMin = vec2(0.17, 0.25), fMax = vec2(0.83, 0.87);
            float inFrame = step(fMin.x, f.x) * step(f.x, fMax.x)
                          * step(fMin.y, f.y) * step(f.y, fMax.y);
            float slabLine = 1.0 - smoothstep(0.0, 0.045, f.y);
            float roomSeed = hash21(cellId + vec2(floor(u * 0.01), 3.7));
            float nightF = smoothstep(0.42, 0.12, L.y);
            vec3 glassCol = mix(vec3(0.035, 0.055, 0.085), vec3(0.10, 0.16, 0.23), roomSeed);
            albedo = mix(albedo, albedo * 0.55, inFrame * (1.0 - inWin)); // frame
            albedo = mix(albedo, glassCol, inWin);
            albedo *= 1.0 - slabLine * 0.35;
            roughness = mix(roughness, 0.08, inWin);
            metalness = mix(metalness, 0.35, inWin);
            envInt = mix(envInt, 1.35, inWin);
            float lit = step(0.62, roomSeed) * inWin * nightF;
            emissive += mix(vec3(1.15, 0.78, 0.40), vec3(0.60, 0.82, 1.05), step(0.8, roomSeed)) * lit * 0.9;
        }
    } else if (matId == 1) {
        // 1 = Architectural Glass Skyscraper (Reflective Curtain Wall + Lit Interior Rooms)
        float gu = (abs(N.x) > abs(N.z)) ? vWorldPos.z : vWorldPos.x;
        vec2 winCoord = vec2(gu * 0.55, vWorldPos.y * 0.34);
        vec2 winCell = floor(winCoord);
        vec2 winFrac = fract(winCoord);
        float mullion = step(0.08, winFrac.x) * step(0.12, winFrac.y);
        float roomSeed = hash21(winCell);
        float nightFactor = smoothstep(0.42, 0.12, L.y);
        vec3 roomWarm = mix(vec3(1.1, 0.78, 0.42), vec3(0.55, 0.85, 1.1), step(0.65, roomSeed));
        float lit = step(0.48, roomSeed) * mullion * nightFactor;
        emissive = roomWarm * lit * 0.85;
        albedo = mix(vec3(0.035, 0.045, 0.06), albedo * (0.55 + 0.45 * roomSeed), mullion);
        roughness = mix(0.45, 0.05, mullion);
        metalness = mix(0.65, 0.15, mullion);
        envInt = mix(0.4, 1.65, mullion);
    } else if (matId == 2) {
        // 2 = Brushed / Painted Metal (Guardrails, Poles, Gantries)
        float brush = hash21(floor(vWorldPos.xz * 32.0)) * 0.05;
        roughness = clamp(roughness + brush, 0.15, 0.9);
    } else if (matId == 3) {
        // 3 = Vegetation / Foliage (Wrap Lighting + Subsurface Scattering)
        float leafNoise = hash21(floor(vWorldPos.xz * 6.0 + vWorldPos.y * 6.0));
        albedo *= (0.62 + 0.42 * leafNoise);
        float backLight = pow(clamp(dot(V, -L), 0.0, 1.0), 3.0);
        emissive = albedo * vec3(0.45, 0.65, 0.18) * backLight * 0.55;
    } else if (matId == 4) {
        // 4 = Vehicle Car Paint (Metallic Flake + Dual-Lobe Clear Coat)
        clearCoat = 1.0;
        albedo *= 0.82; // deep saturated paint, not washed pastel
        roughness = clamp(roughness, 0.16, 0.42);
    }

    roughness = clamp(roughness + length(fwidth(N)) * 0.35, 0.05, 1.0); // specular AA
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    if (matId == 3) NdotL = max((dot(N, L) + 0.35) / 1.35, 0.0); // Wrap diffuse for foliage

    vec3 F0 = mix(vec3(0.04), albedo, metalness);
    float NDF = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (NDF * G * F) / (4.0 * NdotV * NdotL + 0.001);

    if (clearCoat > 0.01) {
        float ccNDF = distributionGGX(N, H, 0.05);
        float ccF = fresnelSchlick(max(dot(H, V), 0.0), vec3(0.04)).r;
        spec += vec3(ccNDF * ccF * 0.35) * clearCoat;
    }

    vec3 kD = (vec3(1.0) - F) * (1.0 - metalness);
    float camDist0 = length(ubo.uCameraPos.xyz - vWorldPos);
    float shadow = sampleCSM(vWorldPos, N, L, camDist0);
    vec3 sunRadiance = ubo.uSunColor.rgb;
    vec3 Lo = (kD * albedo / 3.14159265 + spec) * sunRadiance * NdotL * shadow;

    // Split-sum IBL: GGX-prefiltered probe (mip by roughness) x BRDF LUT,
    // irradiance from the probe's deepest mip (SH-equivalent diffuse).
    vec3 R = reflect(-V, N);
    float maxMip = 7.0;
    vec3 envColor = (ubo.uUseProbe == 1) ? textureLod(uEnvProbe, R, roughness * maxMip).rgb : vec3(0.32, 0.38, 0.48);
    vec3 envIrrad = (ubo.uUseProbe == 1) ? textureLod(uEnvProbe, N, maxMip).rgb : vec3(0.18, 0.21, 0.26);
    vec2 brdf = texture(uBRDFLut, vec2(NdotV, roughness)).rg;
    vec3 envSpec = envColor * (F0 * brdf.x + brdf.y) * envInt;
    vec3 ambient = albedo * (1.0 - metalness * 0.6) * mix(vec3(0.09, 0.11, 0.15), envIrrad * 0.52, 0.65)
                 + envSpec;

    vec3 color = ambient + Lo + emissive
               + evalClusteredLights(vWorldPos, N, V, albedo, roughness, metalness,
                                     clearCoat, gl_FragCoord.xy, ubo.uResolution.xy, camDist0);

    color = applyHeightFog(color, vWorldPos, ubo.uCameraPos.xyz,
                           ubo.uFog.rgb, ubo.uFog.w, L, ubo.uSunColor.rgb);

    outColor = vec4(color, 1.0);
}
