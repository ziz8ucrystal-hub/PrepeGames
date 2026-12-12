#version 450
// Atmospheric scattering sky: Rayleigh + Mie (Henyey-Greenstein phase),
// Beer-Lambert transmittance, dynamic sun disc, layered volumetric-look
// clouds (FBM density + sun self-shadow march), horizon aerial haze.
layout(location = 0) in vec3 vWorldDir;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform SkyUBO {
    mat4 uViewProj;
    vec4 uCameraPos;
    vec4 uSunDir;
    float uTime;
    float uCloudShadow;
    vec4 uSunColor; // rgb radiance, w turbidity
    vec4 uAtmo;     // x fogDensity, y cloudCover, z,w unused
} ubo;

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
float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    mat2 rot = mat2(0.8, 0.6, -0.6, 0.8);
    for (int i = 0; i < 4; i++) { v += a * vnoise(p); p = rot * p * 2.03 + vec2(7.3, 13.1); a *= 0.5; }
    return v;
}
float airMass(float cosZenith) {
    float c = max(cosZenith, 0.0);
    float zenDeg = degrees(acos(clamp(c, 0.0, 1.0)));
    return 1.0 / (c + 0.15 * pow(max(93.885 - zenDeg, 1.0), -1.253) + 0.01);
}
vec3 transmittance(float cosZenith, float turbidity) {
    float am = min(airMass(cosZenith), 40.0);
    vec3 betaR = vec3(0.0058, 0.0135, 0.0331) * 8.0;
    float betaM = 0.0040 * turbidity * 1.2;
    return exp(-(betaR + betaM) * am * 0.55);
}
float phaseRayleigh(float cosTheta) {
    return 3.0 / (16.0 * 3.14159265) * (1.0 + cosTheta * cosTheta);
}
float phaseMie(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * 3.14159265 * pow(1.0 + g2 - 2.0 * g * cosTheta, 1.5));
}
vec3 atmosphere(vec3 dir, vec3 sunDir, float turbidity) {
    float cosTheta = dot(dir, sunDir);
    vec3 betaR = vec3(0.0058, 0.0135, 0.0331);
    float betaM = 0.0021 * turbidity;
    vec3 tView = transmittance(dir.y, turbidity);
    vec3 tSun = transmittance(sunDir.y, turbidity);
    vec3 scatter = (betaR * phaseRayleigh(cosTheta)
                  + betaM * phaseMie(cosTheta, 0.76)) * 22.0;
    vec3 sky = scatter * tSun * (1.0 - tView) * 3.4;
    float dayF = clamp((sunDir.y + 0.08) / 0.25, 0.0, 1.0);
    sky += vec3(0.012, 0.016, 0.026) * (0.25 + 0.75 * dayF);
    vec3 horizon = sky + vec3(0.10, 0.11, 0.13) * dayF;
    sky = mix(horizon, sky, smoothstep(-0.06, 0.035, dir.y));
    return sky;
}
vec4 clouds(vec3 dir, vec3 sunDir, vec3 sunColor, float cover) {
    if (dir.y < 0.015 || cover <= 0.01) return vec4(0.0);
    vec2 wind = vec2(ubo.uTime * 0.006, ubo.uTime * 0.0025);
    vec2 uv = dir.xz / (dir.y + 0.16);
    float base = fbm(uv * 1.15 + wind);
    float detail = fbm(uv * 3.4 - wind * 1.7 + base * 0.8);
    float density = smoothstep(1.0 - cover, 1.25 - cover, base * 0.72 + detail * 0.38);
    density *= smoothstep(0.015, 0.16, dir.y);
    if (density <= 0.003) return vec4(0.0);
    vec2 sunStep = sunDir.xz * 0.14;
    float shadow = 0.0;
    for (int i = 1; i <= 2; i++) shadow += fbm(uv * 1.15 + wind + sunStep * float(i * 2));
    shadow = clamp(1.0 - (shadow * 0.5 - 0.45) * 1.6, 0.25, 1.0);
    float hg = phaseMie(dot(dir, sunDir), 0.55) * 6.0;
    float dayF = clamp((sunDir.y + 0.10) / 0.30, 0.03, 1.0);
    vec3 lit = sunColor * (0.16 + hg * 0.55) * shadow;
    vec3 ambient = vec3(0.30, 0.36, 0.48) * dayF * (0.35 + 0.65 * shadow);
    float alpha = clamp(density * 1.35, 0.0, 0.96);
    return vec4(ambient + lit, alpha);
}
void main() {
    vec3 dir = normalize(vWorldDir);
    vec3 sunDir = normalize(ubo.uSunDir.xyz);
    float turbidity = max(ubo.uSunColor.w, 0.5);
    vec3 sky = atmosphere(dir, sunDir, turbidity);
    float cosTheta = dot(dir, sunDir);
    float disc = smoothstep(0.99985, 0.99996, cosTheta);
    float corona = pow(max(cosTheta, 0.0), 350.0) * 0.6
                 + pow(max(cosTheta, 0.0), 24.0) * 0.10;
    sky += ubo.uSunColor.rgb * (disc * 14.0 + corona);
    vec4 cl = clouds(dir, sunDir, ubo.uSunColor.rgb, ubo.uAtmo.y);
    sky = mix(sky, cl.rgb, cl.a);
    outColor = vec4(sky, 1.0);
}
