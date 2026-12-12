#version 450
#extension GL_GOOGLE_include_directive : enable
layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec2 vUv;
layout(location = 2) in vec3 vNormal;
layout(location = 3) in vec3 vTangent;
layout(location = 4) in vec3 vBitangent;
layout(location = 5) in vec4 vShadowCoord;

layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform RoadUBO {
    mat4 uViewProj;
    mat4 uShadowMatrix;
    vec4 uCameraPos;
    vec4 uSunDir;
    float uTime;
    float uPomDepth;
    float uNormalStrength;
    float uDetailStrength;
    float uWetness;
    float uCloudShadow;
    float uShadowTexel;
    int uDebugMode;
    int uIsBaking;
    int uUseProbe;
    int uPomMaxSteps;
    int uPad;
    mat4 uCascade[4];
    vec4 uCascadeSplits;
    vec4 uSunColor;
    vec4 uFog;
    vec4 uResolution;
} ubo;

layout(set = 0, binding = 1) uniform sampler2D uMapA;
layout(set = 0, binding = 2) uniform sampler2D uMapB;
layout(set = 0, binding = 3) uniform sampler2D uDetailMap;
layout(set = 0, binding = 4) uniform sampler2D uShadowMap;
layout(set = 0, binding = 5) uniform samplerCube uEnvProbe;
layout(set = 0, binding = 6) uniform sampler2D uBRDFLut;
#define LIGHTS_BINDING 7
#define CLUSTER_BINDING 8
#include "pbr_common.glsl"

float hash21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec4 textureBomb(sampler2D tex, vec2 uv) {
    vec2 i = floor(uv);
    vec2 f = fract(uv);
    vec2 w = f * f * (3.0 - 2.0 * f);
    vec2 o1 = vec2(hash21(i), hash21(i + 7.1));
    vec2 o2 = vec2(hash21(i + vec2(1.0, 0.0)), hash21(i + vec2(8.1, 0.0)));
    vec2 o3 = vec2(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(7.1, 1.0)));
    vec2 o4 = vec2(hash21(i + vec2(1.0, 1.0)), hash21(i + vec2(8.1, 1.0)));
    vec4 s1 = texture(tex, uv + o1);
    vec4 s2 = texture(tex, uv + o2);
    vec4 s3 = texture(tex, uv + o3);
    vec4 s4 = texture(tex, uv + o4);
    return mix(mix(s1, s2, w.x), mix(s3, s4, w.x), w.y);
}

vec2 worldToMapUV(vec2 xz) {
    return vec2(xz.x / 16.0 + 0.5, fract(xz.y / 24.0 + 0.5));
}

vec2 parallaxOcclusion(vec2 uv, vec3 viewDirTS, float camDist) {
    if (ubo.uPomDepth <= 0.001 || ubo.uIsBaking == 1 || camDist > 14.0) return uv;
    float pomScale = ubo.uPomDepth * smoothstep(14.0, 3.0, camDist);
    if (pomScale <= 0.0005) return uv;

    float maxL = float(ubo.uPomMaxSteps);
    float numLayers = mix(maxL, max(4.0, maxL * 0.5), abs(viewDirTS.z));
    float layerDepth = 1.0 / numLayers;
    float currentLayerDepth = 0.0;
    vec2 P = viewDirTS.xy / max(viewDirTS.z, 0.22) * pomScale * vec2(1.0 / 16.0, 1.0 / 24.0);
    vec2 deltaUV = P / numLayers;

    vec2 currentUV = uv;
    float currentDepthMap = 1.0 - texture(uMapA, currentUV).r;

    for (int i = 0; i < 16; i++) {
        if (i >= ubo.uPomMaxSteps || float(i) >= numLayers || currentLayerDepth >= currentDepthMap) break;
        currentUV -= deltaUV;
        currentDepthMap = 1.0 - texture(uMapA, currentUV).r;
        currentLayerDepth += layerDepth;
    }

    vec2 prevUV = currentUV + deltaUV;
    float afterDepth = currentDepthMap - currentLayerDepth;
    float beforeDepth = (1.0 - texture(uMapA, prevUV).r) - (currentLayerDepth - layerDepth);
    float weight = afterDepth / (afterDepth - beforeDepth + 0.0001);
    return mix(currentUV, prevUV, clamp(weight, 0.0, 1.0));
}

float pomSelfShadow(vec2 uv, float startH, vec3 sunDirTS) {
    if (ubo.uPomDepth <= 0.001 || sunDirTS.z <= 0.02 || ubo.uIsBaking == 1) return 1.0;
    float shadow = 1.0;
    vec2 rayStep = sunDirTS.xy / max(sunDirTS.z, 0.25) * (ubo.uPomDepth * 1.4) * vec2(1.0 / 16.0, 1.0 / 24.0) / 6.0;
    float stepH = 1.0 / 6.0;
    vec2 p = uv;
    float h = 1.0 - startH;
    for (int i = 1; i <= 6; i++) {
        p += rayStep;
        h -= stepH * 0.55;
        float sampleD = 1.0 - texture(uMapA, p).r;
        if (sampleD < h) shadow = min(shadow, clamp(1.0 - (h - sampleD) * 4.5, 0.18, 1.0));
    }
    return shadow;
}


// 4-cascade shadow sampling from the 2x2 atlas, PCF + adaptive bias,
// PCSS-lite blocker widening on cascade 0.
float sampleCSM(vec3 worldPos, vec3 N, vec3 L, float camDist) {
    if (ubo.uShadowTexel <= 0.0 || ubo.uIsBaking == 1) return 1.0;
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

vec3 blendRNM(vec3 n1, vec3 n2) {
    n1.z += 1.0;
    n2.xy = -n2.xy;
    return normalize(n1 * dot(n1, n2) - n2 * n1.z);
}


float computeSpecularOcclusion(float NdotV, float ao, float roughness) {
    return clamp(pow(NdotV + ao, exp2(-16.0 * roughness - 1.0)) - 1.0 + ao, 0.0, 1.0);
}

vec3 sampleSkyIrradiance(vec3 R, vec3 sunDir) {
    float sunLow = clamp(1.0 - sunDir.y * 2.2, 0.0, 1.0);
    vec3 horizon = mix(vec3(0.58, 0.70, 0.86), vec3(0.95, 0.52, 0.28), sunLow * 0.65);
    vec3 zenith = vec3(0.09, 0.24, 0.56);
    vec3 sky = mix(horizon, zenith, pow(clamp(R.y, 0.0, 1.0), 0.52));
    float sunSpot = pow(max(dot(R, sunDir), 0.0), 64.0);
    sky += vec3(1.0, 0.88, 0.70) * sunSpot * 2.2;
    return sky;
}

void main() {
    vec3 sunDir = normalize(ubo.uSunDir.xyz);
    vec2 roadCoord = ubo.uIsBaking == 1 ? vec2((vUv.x - 0.5) * 16.0, (vUv.y - 0.5) * 24.0) : vWorldPos.xz;
    float camDist = ubo.uIsBaking == 1 ? 1.0 : length(ubo.uCameraPos.xyz - vWorldPos);

    vec2 baseUV = ubo.uIsBaking == 1 ? vUv : worldToMapUV(roadCoord);
    if (abs(vNormal.x) > 0.6 && ubo.uIsBaking == 0) {
        baseUV = vec2(vWorldPos.y * 2.0 + 0.5, fract(vWorldPos.z / 24.0 + 0.5));
    }

    vec3 N_geo = normalize(vNormal);
    vec3 T = normalize(vTangent);
    vec3 B = normalize(vBitangent);
    mat3 TBN = mat3(T, B, N_geo);

    vec3 V_world = ubo.uIsBaking == 1 ? vec3(0.0, 1.0, 0.0) : normalize(ubo.uCameraPos.xyz - vWorldPos);
    vec3 V_ts = normalize(vec3(dot(V_world, T), dot(V_world, B), dot(V_world, N_geo)));
    vec3 L_ts = normalize(vec3(dot(sunDir, T), dot(sunDir, B), dot(sunDir, N_geo)));

    vec2 uv = parallaxOcclusion(baseUV, V_ts, camDist);

    vec4 mapA = texture(uMapA, uv);
    vec4 mapB = texture(uMapB, uv);

    vec2 detailUV = vec2((uv.x - 0.5) * 16.0, (uv.y - 0.5) * 24.0) * 1.5;
    vec4 detailSample = (camDist < 6.0 || ubo.uIsBaking == 1) ? textureBomb(uDetailMap, detailUV) : texture(uDetailMap, detailUV);

    float height = mapA.r;
    float macroCrackMask = mapA.g;
    float microCrackMask = mapA.b * smoothstep(14.0, 0.6, camDist);
    float dirtMask = mapA.a;

    float tireRutMask = mapB.r;
    float tarMask = mapB.g;
    float chipMask = mapB.b;
    float paintPacked = mapB.a;

    float worldX = (uv.x - 0.5) * 16.0;
    float isSidewalk = smoothstep(4.18, 4.24, worldX);
    if (abs(vNormal.x) > 0.6) isSidewalk = 1.0;
    float aggregate = detailSample.b;

    float epsU = 1.0 / 2048.0;
    float hL = texture(uMapA, uv - vec2(epsU, 0.0)).r;
    float hR = texture(uMapA, uv + vec2(epsU, 0.0)).r;
    float hD = texture(uMapA, uv - vec2(0.0, epsU)).r;
    float hU = texture(uMapA, uv + vec2(0.0, epsU)).r;

    float dHdx = (hR - hL) / (2.0 * 16.0 * epsU);
    float dHdz = (hU - hD) / (2.0 * 24.0 * epsU);
    float curvature = clamp((4.0 * height - hL - hR - hD - hU) * 18.0 + 0.5, 0.0, 1.0);

    vec3 baseNormalTS = normalize(vec3(-dHdx * ubo.uNormalStrength * 0.08, -dHdz * ubo.uNormalStrength * 0.08, 1.0));

    float detailFade = ubo.uIsBaking == 1 ? 1.0 : smoothstep(7.0, 0.35, camDist);
    vec2 dnXY = (detailSample.rg * 2.0 - 1.0) * (ubo.uDetailStrength * detailFade * 0.80);
    vec3 finalNormalTS = blendRNM(baseNormalTS, normalize(vec3(dnXY, 1.0)));

    // Rich dark asphalt (HTML-demo look): deep binder, bright aggregate
    // stones, cracks read as near-black seams with worn pale rims.
    float stoneVar = aggregate * aggregate;
    vec3 asphaltAlbedo = mix(vec3(0.030, 0.031, 0.036), vec3(0.150, 0.148, 0.145), stoneVar * 0.85);
    asphaltAlbedo = mix(asphaltAlbedo, vec3(0.022, 0.023, 0.027), tireRutMask * 0.55);
    asphaltAlbedo *= mix(0.82, 1.22, curvature);
    asphaltAlbedo *= 1.0 - macroCrackMask * 0.62 - microCrackMask * 0.35;

    vec3 concreteBase = mix(vec3(0.20, 0.195, 0.185), vec3(0.33, 0.32, 0.30), aggregate * 0.70);
    concreteBase = mix(concreteBase, vec3(0.42, 0.40, 0.37), chipMask * 0.65 + smoothstep(0.55, 0.85, curvature) * 0.12);
    // Sidewalk slab joints: 2 m slabs, dark seams + per-slab tone shift.
    float slabTone = 0.92 + 0.16 * hash21(vec2(floor(roadCoord.y * 0.5), 7.0));
    float jointZ = 1.0 - smoothstep(0.012, 0.030, abs(fract(roadCoord.y * 0.5) - 0.5) * 2.0);
    float jointX = 1.0 - smoothstep(0.012, 0.030, abs(worldX - 6.05));
    concreteBase *= slabTone * (1.0 - max(jointZ, jointX) * 0.55);
    concreteBase *= 1.0 - macroCrackMask * 0.35;
    vec3 albedo = mix(asphaltAlbedo, concreteBase, isSidewalk);

    float paintAlpha = 0.0;
    if (paintPacked > 0.52) {
        paintAlpha = clamp((paintPacked - 0.55) / 0.45, 0.0, 1.0);
        albedo = mix(albedo, vec3(0.82, 0.58, 0.09), paintAlpha);
    } else if (paintPacked > 0.02) {
        paintAlpha = clamp(paintPacked / 0.45, 0.0, 1.0);
        albedo = mix(albedo, vec3(0.76, 0.77, 0.75), paintAlpha);
    }

    albedo = mix(albedo, vec3(0.024, 0.024, 0.028), tarMask * 0.92);
    vec3 dirtColor = mix(vec3(0.28, 0.24, 0.19), vec3(0.36, 0.31, 0.24), aggregate);
    albedo = mix(albedo, dirtColor, dirtMask * 0.85);

    vec2 patchDist = abs(vec2(roadCoord.x, mod(roadCoord.y + 12.0, 24.0) - 12.0) - vec2(1.85, -2.5)) - vec2(0.95, 1.65);
    float patchBox = max(patchDist.x, patchDist.y);
    float patchMask = (1.0 - smoothstep(-0.04, 0.04, patchBox)) * (1.0 - isSidewalk);
    float patchSeam = (1.0 - smoothstep(0.0, 0.035, abs(patchBox))) * (1.0 - isSidewalk);
    albedo = mix(albedo, vec3(0.038, 0.040, 0.045), patchMask * 0.62);
    albedo = mix(albedo, vec3(0.02, 0.02, 0.024), patchSeam * 0.85);

    float oilStrip = (exp(-pow((roadCoord.x + 1.75) / 0.24, 2.0)) + exp(-pow((roadCoord.x - 1.9) / 0.24, 2.0))) * (1.0 - isSidewalk);
    albedo *= mix(1.0, 0.68, oilStrip * 0.45);

    float gutterAO = 1.0 - exp(-pow((worldX - 4.18) / 0.14, 2.0)) * 0.45;
    float microAO = (1.0 - clamp(macroCrackMask * 0.78 + microCrackMask * 0.45 + chipMask * 0.35, 0.0, 0.88)) * gutterAO;
    albedo *= microAO;

    float roughness = mix(0.84, 0.68, aggregate);
    roughness = mix(roughness, 0.48, tireRutMask * 0.7);
    roughness = mix(roughness, 0.36, oilStrip * 0.55);
    roughness = mix(roughness, 0.56, patchMask * 0.5);
    roughness = mix(roughness, 0.22, patchSeam * 0.8);
    roughness = mix(roughness, 0.88, isSidewalk);
    roughness = mix(roughness, 0.55, paintAlpha);
    roughness = mix(roughness, 0.28, tarMask);
    roughness = mix(roughness, 0.95, dirtMask);

    float clearCoat = tarMask * 0.55;
    float slope = length(vec2(dHdx, dHdz));
    if (ubo.uWetness > 0.005) {
        float puddleNoise = texture(uDetailMap, uv * 2.5).a;
        float waterLevel = 0.48 + ubo.uWetness * 0.23 + puddleNoise * 0.08 - slope * 0.04;
        float puddleMask = clamp((waterLevel - height) / 0.055, 0.0, 1.0) * smoothstep(0.12, 0.50, ubo.uWetness);
        float dampMask = clamp(ubo.uWetness * 1.35, 0.0, 1.0);
        albedo *= mix(1.0, 0.50, dampMask * (1.0 - isSidewalk * 0.35));
        roughness = mix(roughness, 0.20, dampMask * 0.68);
        clearCoat = max(clearCoat, mix(0.25 * dampMask, 1.0, puddleMask));

        vec2 ripCell = floor(roadCoord * 3.5);
        vec2 ripF = fract(roadCoord * 3.5) - 0.5;
        float ripPhase = fract(ubo.uTime * 1.3 + hash21(ripCell));
        float ripDist = length(ripF);
        float ripRing = sin((ripDist - ripPhase * 0.45) * 42.0) * exp(-ripDist * 6.0) * (1.0 - ripPhase);
        vec2 ripGrad = normalize(ripF + 0.0001) * ripRing * 0.012 * ubo.uWetness;
        vec3 waterN = normalize(vec3(ripGrad.x, ripGrad.y, 1.0));
        finalNormalTS = normalize(mix(finalNormalTS, waterN, puddleMask));
        roughness = mix(roughness, 0.03, puddleMask);
    }

    vec3 N_world = normalize(TBN * finalNormalTS);
    // Specular AA + roughness floor: normal variance inside the pixel
    // widens the GGX lobe instead of sparkling (the white-noise asphalt).
    float normalVar = length(fwidth(N_world));
    roughness = clamp(roughness + normalVar * 0.55, 0.30, 1.0);
    if (ubo.uWetness > 0.50) roughness = clamp(roughness, 0.05, 1.0); // puddles stay mirror

    if (ubo.uDebugMode == 1) { outColor = vec4(pow(albedo, vec3(1.0 / 2.2)), 1.0); return; }
    if (ubo.uDebugMode == 2) { outColor = vec4(finalNormalTS * 0.5 + 0.5, 1.0); return; }
    if (ubo.uDebugMode == 3) { outColor = vec4(vec3(height), 1.0); return; }
    if (ubo.uDebugMode == 4) { outColor = vec4(vec3(roughness), 1.0); return; }
    if (ubo.uDebugMode == 5) { outColor = vec4(macroCrackMask, curvature, dirtMask, 1.0); return; }

    float cloudProj = 1.0;
    if (ubo.uCloudShadow > 0.01 && ubo.uIsBaking == 0) {
        float cShadow = texture(uDetailMap, roadCoord * 0.035 + vec2(ubo.uTime * 0.012, ubo.uTime * 0.006)).a;
        cloudProj = 1.0 - smoothstep(0.45, 0.78, cShadow) * ubo.uCloudShadow * 0.55;
    }

    float shadow = (camDist < 9.0 ? pomSelfShadow(uv, height, L_ts) : 1.0) * sampleCSM(vWorldPos, N_world, sunDir, camDist) * cloudProj;

    vec3 L = sunDir;
    vec3 V = V_world;
    vec3 H = normalize(V + L);
    float NdotV = max(dot(N_world, V), 0.0);
    float NdotL = max(dot(N_world, L), 0.0);

    vec3 F0 = vec3(0.04);
    float NDF = distributionGGX(N_world, H, roughness);
    float G = geometrySmith(N_world, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 specular = (NDF * G * F) / (4.0 * NdotV * NdotL + 0.001);

    float ccNDF = distributionGGX(N_world, H, 0.06);
    float ccF = fresnelSchlick(max(dot(H, V), 0.0), vec3(0.04)).r;
    vec3 ccSpec = vec3(ccNDF * ccF * 0.25) * clearCoat;

    vec3 kD = vec3(1.0) - F;
    vec3 sunRadiance = ubo.uSunColor.rgb;
    vec3 Lo = (kD * albedo / 3.14159265 + specular + ccSpec) * sunRadiance * NdotL * shadow;

    float specOcc = computeSpecularOcclusion(NdotV, microAO, roughness);
    vec3 R = reflect(-V, N_world);
    vec3 probeRefl = (ubo.uUseProbe == 1 && ubo.uIsBaking == 0) ? textureLod(uEnvProbe, R, roughness * 7.0).rgb : sampleSkyIrradiance(R, sunDir);
    vec3 probeIrrad = (ubo.uUseProbe == 1 && ubo.uIsBaking == 0) ? textureLod(uEnvProbe, N_world, 7.0).rgb : vec3(0.24, 0.29, 0.38);
    vec2 brdfLut = texture(uBRDFLut, vec2(NdotV, roughness)).rg;
    vec3 envSpec = probeRefl * (F0 * brdfLut.x + brdfLut.y) * specOcc;
    vec3 ambient = albedo * mix(vec3(0.07, 0.09, 0.13), probeIrrad * 0.55, 0.72) * microAO;

    float glintCell = hash21(floor(roadCoord * 140.0));
    float glintSpec = pow(max(dot(N_world, H), 0.0), 48.0) * step(0.992, glintCell)
                    * (1.0 - isSidewalk) * (1.0 - dirtMask) * smoothstep(4.0, 1.0, camDist);
    float studZ = abs(fract(roadCoord.y * 0.25) - 0.5) * 4.0;
    float studX = min(abs(roadCoord.x + 1.76), abs(roadCoord.x - 0.15));
    float studMask = (1.0 - smoothstep(0.035, 0.05, length(vec2(studX, studZ)))) * (1.0 - isSidewalk);
    vec3 studGlow = vec3(1.0, 0.78, 0.25) * studMask * (0.35 + 1.8 * pow(max(dot(N_world, H), 0.0), 12.0));

    vec3 color = ambient + Lo + evalClusteredLights(vWorldPos, N_world, V, albedo, roughness, 0.0, clearCoat, gl_FragCoord.xy, ubo.uResolution.xy, camDist) + envSpec * (0.75 + clearCoat * 0.5) + vec3(1.0, 0.95, 0.85) * glintSpec * 0.35 + studGlow;

    if (ubo.uIsBaking == 0)
        color = applyHeightFog(color, vWorldPos, ubo.uCameraPos.xyz,
                               ubo.uFog.rgb, ubo.uFog.w, sunDir, ubo.uSunColor.rgb);

    outColor = vec4(color, 1.0);
}
