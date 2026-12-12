// Unified PBR + atmosphere + clustered-lighting library.
// Included by city.frag / road.frag / prop.frag. One BRDF everywhere:
// Cook-Torrance GGX + Smith(Schlick-GGX) + Fresnel-Schlick, split-sum IBL,
// physical point/spot falloff with window, height fog (Beer-Lambert).
// The including shader must declare, before the include:
//   #define LIGHTS_BINDING <n>   (SSBO of GPULight, std430)
//   #define CLUSTER_BINDING <n>  (SSBO of uint cluster data, std430)
// and provide uniforms: vec4 uSunColorF (rgb radiance), vec4 uFogF
// (rgb fog color, w density), vec4 uResolutionF (w,h,near,far),
// vec3 uCameraPosF. See city.frag for the adapter block.

struct GPULight {
    vec4 positionRadius;
    vec4 colorIntensity;
    vec4 directionOuterCos;
    vec4 parameters; // x=cos(inner) y=type(0 point,1 spot)
};
layout(std430, set = 0, binding = LIGHTS_BINDING) readonly buffer LightBuffer {
    GPULight gpuLights[];
};
layout(std430, set = 0, binding = CLUSTER_BINDING) readonly buffer ClusterBuffer {
    uint clusterData[];
};

const float PI = 3.14159265;

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / (PI * denom * denom + 0.0001);
}
float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / (NdotV * (1.0 - k) + k + 0.0001);
}
float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return geometrySchlickGGX(max(dot(N, V), 0.0), roughness)
         * geometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}
vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}
vec3 fresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness) {
    return F0 + (max(vec3(1.0 - roughness), F0) - F0)
         * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}
// Karis split-sum BRDF approximation (analytic stand-in for the BRDF LUT;
// the baked LUT texture is sampled when available via envBRDFLut()).
vec2 envBRDFApprox(float NdotV, float roughness) {
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    return vec2(-1.04, 1.04) * a004 + r.zw;
}
// Full direct-light BRDF evaluation for one light direction.
vec3 evalBRDF(vec3 N, vec3 V, vec3 L, vec3 albedo, float roughness,
              float metalness, float clearCoat) {
    vec3 H = normalize(V + L);
    float NdotV = max(dot(N, V), 0.001);
    float NdotL = max(dot(N, L), 0.0);
    vec3 F0 = mix(vec3(0.04), albedo, metalness);
    float D = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (D * G * F) / (4.0 * NdotV * NdotL + 0.001);
    if (clearCoat > 0.01) {
        float ccD = distributionGGX(N, H, 0.05);
        float ccF = fresnelSchlick(max(dot(H, V), 0.0), vec3(0.04)).r;
        spec += vec3(ccD * ccF * 0.35) * clearCoat;
    }
    vec3 kD = (vec3(1.0) - F) * (1.0 - metalness);
    return (kD * albedo / PI + spec) * NdotL;
}

// Cluster index from fragment position + view distance (log slices).
uint clusterIndex(vec2 fragCoord, vec2 resolution, float viewDist,
                  float nearZ, float farZ) {
    vec2 uv = fragCoord / resolution;
    uint tx = min(uint(uv.x * 16.0), 15u);
    uint ty = min(uint(uv.y * 9.0), 8u);
    float slice = log(max(viewDist, nearZ) / nearZ) / log(farZ / nearZ);
    uint tz = min(uint(slice * 24.0), 23u);
    return (tz * 9u + ty) * 16u + tx;
}

// Clustered local lights: physical inverse-square + window, spot cone.
vec3 evalClusteredLights(vec3 worldPos, vec3 N, vec3 V, vec3 albedo,
                         float roughness, float metalness, float clearCoat,
                         vec2 fragCoord, vec2 resolution, float viewDist) {
    uint ci = clusterIndex(fragCoord, resolution, viewDist, 0.05, 280.0);
    uint base = ci * 33u;
    uint count = min(clusterData[base], 32u);
    vec3 sum = vec3(0.0);
    for (uint i = 0u; i < count; ++i) {
        GPULight li = gpuLights[clusterData[base + 1u + i]];
        vec3 toLight = li.positionRadius.xyz - worldPos;
        float dist = length(toLight);
        float radius = li.positionRadius.w;
        if (dist > radius) continue;
        vec3 L = toLight / max(dist, 0.001);
        float x = dist / radius;
        float window = pow(max(1.0 - x * x * x * x, 0.0), 2.0);
        vec3 radiance = li.colorIntensity.rgb * li.colorIntensity.w
                      * window / max(dist * dist, 0.04);
        if (li.parameters.y > 0.5) { // spot
            float cosAng = dot(-L, normalize(li.directionOuterCos.xyz));
            radiance *= smoothstep(li.directionOuterCos.w, li.parameters.x, cosAng);
        }
        sum += evalBRDF(N, V, L, albedo, roughness, metalness, clearCoat) * radiance;
    }
    return sum;
}

// Height fog: exponential density falloff with altitude, Beer-Lambert.
vec3 applyHeightFog(vec3 color, vec3 worldPos, vec3 camPos,
                    vec3 fogColor, float fogDensity, vec3 sunDir,
                    vec3 sunColor) {
    vec3 ray = worldPos - camPos;
    float dist = length(ray);
    vec3 dir = ray / max(dist, 0.001);
    // Integral of exp(-height*k) along the ray (analytic).
    float k = 0.045;
    float h0 = camPos.y, h1 = worldPos.y;
    float dh = (h1 - h0) * k;
    float integral = abs(dh) > 0.001
        ? (exp(-h0 * k) - exp(-h1 * k)) / dh * dist
        : exp(-h0 * k) * dist;
    float fogFactor = 1.0 - exp(-fogDensity * integral);
    // Forward-scattering sun glow inside the fog (Henyey-Greenstein-ish).
    float sunAmount = pow(max(dot(dir, sunDir), 0.0), 8.0);
    vec3 fogCol = fogColor + sunColor * sunAmount * 0.18;
    return mix(color, fogCol, clamp(fogFactor, 0.0, 1.0));
}
