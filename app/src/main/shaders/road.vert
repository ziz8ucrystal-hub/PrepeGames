#version 450
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec3 vNormal;
layout(location = 3) out vec3 vTangent;
layout(location = 4) out vec3 vBitangent;
layout(location = 5) out vec4 vShadowCoord;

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

layout(push_constant) uniform ModelPush {
    mat4 uModel;
} pc;

float roadSurfaceElevation(vec2 xz) {
    float isRoad = 1.0 - smoothstep(4.15, 4.25, xz.x);
    float dx = (xz.x + 1.2) / 5.4;
    float crown = (1.0 - clamp(dx * dx, 0.0, 1.0)) * 0.085;
    float rut = (exp(-pow((xz.x + 2.6) / 0.5, 2.0))
               + exp(-pow((xz.x + 0.9) / 0.5, 2.0))
               + exp(-pow((xz.x - 1.1) / 0.5, 2.0))
               + exp(-pow((xz.x - 2.7) / 0.5, 2.0))) * 0.014;
    float wave = sin(xz.x * 0.75 + xz.y * 0.35) * 0.018
               + cos(xz.x * 1.4 - xz.y * 0.65) * 0.008;
    return (crown - rut + wave) * isRoad + (wave * 0.25) * (1.0 - isRoad);
}

void main() {
    vUv = inUv;
    if (ubo.uIsBaking == 1) {
        vWorldPos = vec3((inUv.x - 0.5) * 16.0, 0.0, (inUv.y - 0.5) * 24.0);
        vNormal = vec3(0.0, 1.0, 0.0);
        vTangent = vec3(1.0, 0.0, 0.0);
        vBitangent = vec3(0.0, 0.0, 1.0);
        vShadowCoord = vec4(0.0);
        gl_Position = vec4(inUv * 2.0 - 1.0, 0.0, 1.0);
        return;
    }

    vec4 worldPos = pc.uModel * vec4(inPos, 1.0);
    vec3 n = normalize(mat3(pc.uModel) * inNormal);

    if (n.y > 0.7) {
        float eps = 0.08;
        float hC = roadSurfaceElevation(worldPos.xz);
        float hX = roadSurfaceElevation(worldPos.xz + vec2(eps, 0.0));
        float hZ = roadSurfaceElevation(worldPos.xz + vec2(0.0, eps));
        worldPos.y += hC;
        n = normalize(vec3((hC - hX) / eps, 1.0, (hC - hZ) / eps));
    }

    vWorldPos = worldPos.xyz;
    vNormal = n;
    vec3 t = abs(vNormal.y) > 0.5 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0);
    vTangent = normalize(t - vNormal * dot(vNormal, t));
    vBitangent = normalize(cross(vNormal, vTangent));
    vShadowCoord = ubo.uShadowMatrix * worldPos;
    gl_Position = ubo.uViewProj * worldPos;
}
