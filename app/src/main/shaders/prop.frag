#version 450
layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUv;

layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform PropUBO {
    mat4 uViewProj;
    vec4 uCameraPos;
    vec4 uSunDir;
    int uUseProbe;
} ubo;

layout(set = 0, binding = 1) uniform samplerCube uEnvProbe;
layout(set = 0, binding = 2) uniform sampler2D uContactTex;

layout(push_constant) uniform PropPush {
    mat4 uModel;
    vec4 uColorRough;
    vec4 uMetalMode;
} pc;

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / (3.14159265 * denom * denom + 0.0001);
}
float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / (NdotV * (1.0 - k) + k + 0.0001);
}
float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return geometrySchlickGGX(max(dot(N, V), 0.0), roughness) * geometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}
vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

void main() {
    if (pc.uMetalMode.g > 1.5) {
        vec4 c = texture(uContactTex, vUv);
        outColor = vec4(0.0, 0.0, 0.0, c.a);
        return;
    }
    if (pc.uMetalMode.g > 0.5) {
        outColor = vec4(pc.uColorRough.rgb, 1.0);
        return;
    }

    vec3 albedo = pc.uColorRough.rgb;
    float roughness = clamp(pc.uColorRough.a, 0.05, 1.0);
    float metalness = clamp(pc.uMetalMode.r, 0.0, 1.0);
    float envInt = pc.uMetalMode.b;

    vec3 N = normalize(vNormal);
    vec3 V = normalize(ubo.uCameraPos.xyz - vWorldPos);
    vec3 L = normalize(ubo.uSunDir.xyz);
    vec3 H = normalize(V + L);

    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);

    vec3 F0 = mix(vec3(0.04), albedo, metalness);
    float NDF = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (NDF * G * F) / (4.0 * NdotV * NdotL + 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metalness);

    vec3 sunRadiance = vec3(2.6, 2.3, 1.9) * clamp((ubo.uSunDir.y + 0.06) / 0.22, 0.0, 1.0); // elevation-scaled, no fixed sun
    vec3 Lo = (kD * albedo / 3.14159265 + spec) * sunRadiance * NdotL;

    vec3 R = reflect(-V, N);
    vec3 envColor = (ubo.uUseProbe == 1) ? texture(uEnvProbe, R).rgb : vec3(0.32, 0.38, 0.48);
    vec3 ambient = albedo * (1.0 - metalness * 0.6) * vec3(0.18, 0.21, 0.26)
                 + envColor * fresnelSchlick(NdotV, F0) * (1.0 - roughness * 0.7) * envInt;

    vec3 color = ambient + Lo;

    float camDist = length(ubo.uCameraPos.xyz - vWorldPos);
    float fogNear = smoothstep(16.0, 52.0, camDist);
    float fogFar  = smoothstep(52.0, 118.0, camDist);
    vec3 fogColorNear = vec3(0.58, 0.67, 0.78);
    vec3 fogColorFar  = mix(vec3(0.48, 0.58, 0.74), vec3(0.88, 0.54, 0.34), clamp(1.0 - L.y * 2.2, 0.0, 1.0) * 0.6);
    color = mix(color, fogColorNear, fogNear * 0.22);
    color = mix(color, fogColorFar, fogFar);

    outColor = vec4(color, 1.0);
}
