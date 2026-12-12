#version 450
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform BakeUBO {
    int uBakePass;
    float uMacroCrack;
    float uMicroCrack;
    float uWarpStrength;
    float uTarAmount;
    float uEdgeChip;
    float uDirtFill;
    float uPaintWear;
} ubo;

vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}
float hash21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1.0, 0.0)), u.x),
               mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x), u.y);
}
float tnoise(vec2 p, float period) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(mod(i, period)), hash21(mod(i + vec2(1.0, 0.0), period)), u.x),
        mix(hash21(mod(i + vec2(0.0, 1.0), period)), hash21(mod(i + vec2(1.0, 1.0), period)), u.x),
        u.y
    );
}
float tfbm(vec2 p, float period) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 4; i++) { v += a * tnoise(p, period); p *= 2.0; period *= 2.0; a *= 0.5; }
    return v;
}
float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    mat2 rot = mat2(0.8, 0.6, -0.6, 0.8);
    for (int i = 0; i < 4; i++) { v += a * vnoise(p); p = rot * p * 2.03 + vec2(17.1, 31.7); a *= 0.5; }
    return v;
}
vec3 voronoiEdge(vec2 x) {
    vec2 n = floor(x), f = fract(x), mg = vec2(0.0), mr = vec2(0.0);
    float md = 8.0, cellId = 0.0;
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            vec2 g = vec2(float(i), float(j));
            vec2 o = hash22(n + g);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < md) { md = d; mr = r; mg = g; cellId = o.x; }
        }
    }
    float edgeDist = 8.0;
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            vec2 g = mg + vec2(float(i), float(j));
            vec2 o = hash22(n + g);
            vec2 r = g + o - f;
            if (dot(mr - r, mr - r) > 0.00001) {
                edgeDist = min(edgeDist, dot(0.5 * (mr + r), normalize(r - mr)));
            }
        }
    }
    return vec3(edgeDist, cellId, sqrt(md));
}

void main() {
    if (ubo.uBakePass == 2) {
        vec2 dp = vUv * 8.0;
        float eps = 0.015;
        float hC = tfbm(dp * 2.0, 16.0) * 0.6 + tnoise(dp * 8.0, 64.0) * 0.4;
        float hX = tfbm((dp + vec2(eps, 0.0)) * 2.0, 16.0) * 0.6 + tnoise((dp + vec2(eps, 0.0)) * 8.0, 64.0) * 0.4;
        float hY = tfbm((dp + vec2(0.0, eps)) * 2.0, 16.0) * 0.6 + tnoise((dp + vec2(0.0, eps)) * 8.0, 64.0) * 0.4;
        vec2 dN = vec2((hC - hX) / eps, (hC - hY) / eps) * 0.085;
        float agg = tfbm(vUv * 16.0, 16.0);
        float puddle = tfbm(vUv * 4.0 + vec2(1.0, 2.0), 4.0);
        outColor = vec4(dN.x * 0.5 + 0.5, dN.y * 0.5 + 0.5, agg, puddle);
        return;
    }

    vec2 p = vec2((vUv.x - 0.5) * 16.0, (vUv.y - 0.5) * 24.0);
    float sidewalkZone = smoothstep(4.18, 4.24, p.x);

    vec2 warpLow = vec2(fbm(p * 0.45 + vec2(1.3, 4.7)) - 0.5, fbm(p * 0.45 + vec2(8.1, 2.9)) - 0.5);
    vec2 warpHigh = vec2(fbm(p * 4.2 + vec2(3.7, 9.2)) - 0.5, fbm(p * 4.2 + vec2(6.4, 1.8)) - 0.5);
    vec2 pWarpedMacro = p * vec2(0.85, 0.55) + warpLow * (0.55 * ubo.uWarpStrength) + warpHigh * (0.14 * ubo.uWarpStrength);
    vec2 pWarpedMicro = p * 2.6 + warpHigh * (0.22 * ubo.uWarpStrength);

    vec3 vMacro = voronoiEdge(pWarpedMacro);
    float crackRegion = smoothstep(0.32, 0.72, fbm(p * 0.28 + vec2(12.4, 5.1)));
    float macroWidth = 0.016 + 0.014 * ubo.uMacroCrack;
    float macroMask = clamp((1.0 - smoothstep(0.0, macroWidth, vMacro.x)) * crackRegion * clamp(ubo.uMacroCrack, 0.0, 1.5), 0.0, 1.0);
    float macroRim = smoothstep(macroWidth * 0.8, macroWidth * 1.9, vMacro.x)
                   * (1.0 - smoothstep(macroWidth * 1.9, macroWidth * 4.2, vMacro.x))
                   * crackRegion * clamp(ubo.uMacroCrack, 0.0, 1.2);

    vec3 vMicro = voronoiEdge(pWarpedMicro);
    float microWidth = 0.0085;
    float microZone = clamp(crackRegion * 0.6 + smoothstep(0.18, 0.0, vMacro.x), 0.0, 1.0);
    float microMask = clamp((1.0 - smoothstep(0.0, microWidth, vMicro.x)) * microZone * clamp(ubo.uMicroCrack, 0.0, 1.5), 0.0, 1.0);

    float tarSelector = step(0.45, hash21(floor(pWarpedMacro * 0.5) + 3.1));
    float tarMask = clamp((1.0 - smoothstep(0.0, macroWidth * 1.65, vMacro.x)) * crackRegion * tarSelector * ubo.uTarAmount, 0.0, 1.0);
    float openMacroMask = macroMask * (1.0 - tarMask * 0.88);
    microMask *= (1.0 - tarMask);

    vec3 aggCoarse = voronoiEdge(p * 34.0);
    vec3 aggFine = voronoiEdge(p * 82.0);
    float stone = mix(1.0 - aggCoarse.z, 1.0 - aggFine.z, 0.45);
    float macroUndulation = fbm(p * 0.35) * 0.14;

    float rut1 = exp(-pow((p.x + 2.6) / 0.48, 2.0));
    float rut2 = exp(-pow((p.x + 0.9) / 0.48, 2.0));
    float rut3 = exp(-pow((p.x - 1.1) / 0.48, 2.0));
    float rut4 = exp(-pow((p.x - 2.7) / 0.48, 2.0));
    float ruts = clamp(rut1 + rut2 + rut3 + rut4, 0.0, 1.0) * (1.0 - sidewalkZone);

    float rumbleZone = smoothstep(3.32, 3.36, p.x) * (1.0 - smoothstep(3.70, 3.74, p.x));
    float rumbleGroove = smoothstep(0.25, 0.55, sin(p.y * 26.0)) * rumbleZone;

    float asphaltH = 0.58 + macroUndulation + stone * 0.14 - ruts * 0.05 - rumbleGroove * 0.09;
    asphaltH += macroRim * 0.055 - openMacroMask * 0.42 - microMask * 0.22 + tarMask * 0.035;

    float slabZ = fract(p.y * 0.5);
    float jointDistZ = min(slabZ, 1.0 - slabZ) * 2.0;
    float jointDistX = abs(p.x - 4.22);
    float jointDist = min(jointDistZ, jointDistX * 0.85);
    float jointMask = (1.0 - smoothstep(0.008, 0.022, jointDist)) * sidewalkZone;

    vec3 chipNoise = voronoiEdge(p * 18.0 + warpHigh * 1.4);
    float nearEdge = 1.0 - smoothstep(0.01, 0.11, jointDist);
    float chipThreshold = 0.36 * ubo.uEdgeChip;
    float chipped = smoothstep(chipThreshold, chipThreshold * 0.35, chipNoise.x) * nearEdge * step(0.15, ubo.uEdgeChip);
    chipped *= smoothstep(0.32, 0.68, fbm(p * 3.5 + 7.2));
    float chipMask = clamp(chipped, 0.0, 1.0) * sidewalkZone;

    float concreteGrain = fbm(p * 14.0) * 0.08 + fbm(p * 48.0) * 0.04;
    float sidewalkH = 0.66 + concreteGrain - jointMask * 0.28 - chipMask * 0.22 - microMask * 0.16;
    float baseH = mix(asphaltH, sidewalkH, sidewalkZone);

    float gutterZone = exp(-pow((p.x - 4.02) / 0.35, 2.0));
    float dirtTarget = 0.44 + ubo.uDirtFill * 0.20 + gutterZone * 0.14 + fbm(p * 1.8) * 0.08;
    float dirtMask = clamp((dirtTarget - baseH) / 0.16, 0.0, 1.0) * ubo.uDirtFill;
    dirtMask = clamp(dirtMask + (openMacroMask * 0.55 + jointMask * 0.65 + chipMask * 0.5) * ubo.uDirtFill, 0.0, 1.0);

    float sandGrain = vnoise(p * 95.0) * 0.025;
    baseH = mix(baseH, max(baseH, dirtTarget - 0.06) + sandGrain, dirtMask * 0.65);

    float yLine1 = 1.0 - smoothstep(0.045, 0.055, abs(p.x + 1.85));
    float yLine2 = 1.0 - smoothstep(0.045, 0.055, abs(p.x + 1.68));
    float yellowGeo = clamp(yLine1 + yLine2, 0.0, 1.0);
    float dashPattern = step(0.35, fract(p.y * 0.18));
    float wLineDash = (1.0 - smoothstep(0.055, 0.065, abs(p.x - 0.15))) * dashPattern;
    float wLineEdge = 1.0 - smoothstep(0.06, 0.07, abs(p.x - 3.15));
    float whiteGeo = clamp(wLineDash + wLineEdge, 0.0, 1.0);

    float paintWearNoise = fbm(p * 9.0 + 4.1);
    float paintSurvival = smoothstep(ubo.uPaintWear * 0.72, ubo.uPaintWear * 0.72 + 0.25, paintWearNoise + stone * 0.25);
    paintSurvival *= (1.0 - openMacroMask) * (1.0 - tarMask * 0.9) * (1.0 - dirtMask * 0.7);

    float paintPacked = 0.0;
    if (yellowGeo * paintSurvival > 0.15) {
        paintPacked = 0.55 + 0.45 * clamp(yellowGeo * paintSurvival, 0.0, 1.0);
        baseH += 0.018 * yellowGeo * paintSurvival;
    } else if (whiteGeo * paintSurvival > 0.15) {
        paintPacked = 0.45 * clamp(whiteGeo * paintSurvival, 0.0, 1.0);
        baseH += 0.018 * whiteGeo * paintSurvival;
    }

    baseH = clamp(baseH, 0.0, 1.0);
    if (ubo.uBakePass == 0) outColor = vec4(baseH, openMacroMask, microMask, dirtMask);
    else outColor = vec4(ruts, tarMask, chipMask, paintPacked);
}
