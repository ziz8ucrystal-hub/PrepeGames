#pragma once
// Unified AAA lighting architecture (header-only, no external dependencies).
// Systems: atmosphere/sun, cascaded shadows, clustered forward lights,
// IBL split-sum constants, histogram auto-exposure, quality tiers.
// Budget target: 16.67 ms/frame on phone GPUs (tile-based friendly:
// half-res bloom/GTAO/SSR, quarter-res volumetrics in sky shader,
// LOAD_OP_DONT_CARE on transient HDR targets, no per-frame allocations
// in the light path beyond a fixed-size stack array).
#include "math_utils.h"
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace lighting {

// ---- Clustered forward lighting grid -------------------------------------
constexpr uint32_t CLUSTER_X = 16;
constexpr uint32_t CLUSTER_Y = 9;
constexpr uint32_t CLUSTER_Z = 24;
constexpr uint32_t CLUSTER_COUNT = CLUSTER_X * CLUSTER_Y * CLUSTER_Z;
constexpr uint32_t MAX_LIGHTS_PER_CLUSTER = 32;
constexpr uint32_t MAX_GPU_LIGHTS = 256;
// clusterData layout: [count, idx0..idx31] per cluster
constexpr uint32_t CLUSTER_STRIDE = 1 + MAX_LIGHTS_PER_CLUSTER;

struct alignas(16) GPULight {
    Vec4 positionRadius;   // xyz = world pos, w = radius (m)
    Vec4 colorIntensity;   // rgb = color, w = intensity (candela-ish)
    Vec4 directionOuterCos;// xyz = spot dir (normalized), w = cos(outer)
    Vec4 parameters;       // x = cos(inner), y = type (0 point, 1 spot), z,w unused
};

struct alignas(16) ClusterUBO {
    Mat4 uView;
    Vec4 uProjParams; // x = tan(fov/2)*aspect, y = tan(fov/2), z = near, w = far
    uint32_t uLightCount = 0;
    uint32_t pad[3]{};
};

// ---- Atmosphere / sun ------------------------------------------------------
// Beer-Lambert transmittance through Rayleigh+Mie optical depth as a
// function of sun elevation; replaces every hard-coded sun radiance.
inline Vec3 sunRadianceFromElevation(float sunDirY, float turbidity = 2.2f) {
    float mu = std::clamp(sunDirY, -0.12f, 1.0f);
    // Air mass (Kasten-Young style approximation, clamped at horizon).
    float zenithCos = std::max(mu, 0.0f);
    float airMass = 1.0f / (zenithCos + 0.50572f * std::pow(96.07995f - std::acos(std::clamp(zenithCos, 0.0f, 1.0f)) * 57.29578f, -1.6364f) + 0.02f);
    airMass = std::clamp(airMass, 1.0f, 38.0f);
    // Rayleigh optical depth per channel + Mie (turbidity-scaled).
    const float betaR[3] = {0.0058f, 0.0135f, 0.0331f};
    float betaM = 0.0040f * turbidity;
    Vec3 t;
    t.x = std::exp(-(betaR[0] * 8.0f + betaM * 1.2f) * airMass * 0.55f);
    t.y = std::exp(-(betaR[1] * 8.0f + betaM * 1.2f) * airMass * 0.55f);
    t.z = std::exp(-(betaR[2] * 8.0f + betaM * 1.2f) * airMass * 0.55f);
    float day = std::clamp((mu + 0.06f) / 0.22f, 0.0f, 1.0f); // twilight fade
    const float kSunIrradiance = 3.4f; // HDR units feeding ACES
    return Vec3{t.x, t.y, t.z} * (kSunIrradiance * day);
}

inline Vec3 fogColorFromSun(const Vec3& sunDir, float turbidity = 2.2f) {
    float low = std::clamp(1.0f - sunDir.y * 2.2f, 0.0f, 1.0f);
    Vec3 day{0.58f, 0.67f, 0.78f};
    Vec3 dusk{0.88f, 0.50f, 0.30f};
    Vec3 c = Vec3::lerp(day, dusk, low * 0.75f);
    float dayF = std::clamp((sunDir.y + 0.08f) / 0.25f, 0.04f, 1.0f);
    (void)turbidity;
    return c * dayF;
}

// Night factor 0 (day) .. 1 (night) driving city lights / lit windows.
inline float nightFactor(float sunDirY) {
    return std::clamp((0.28f - sunDirY) / 0.30f, 0.0f, 1.0f);
}

// ---- Cascaded shadow maps --------------------------------------------------
// Practical split scheme (lambda-blended log/uniform), 4 cascades.
inline void cascadeSplits(float nearZ, float farZ, float lambda, float outSplits[4]) {
    for (int i = 0; i < 4; ++i) {
        float p = static_cast<float>(i + 1) / 4.0f;
        float logSplit = nearZ * std::pow(farZ / nearZ, p);
        float uniSplit = nearZ + (farZ - nearZ) * p;
        outSplits[i] = lambda * logSplit + (1.0f - lambda) * uniSplit;
    }
}

// Orthographic extents (half-size, metres) per cascade for the atlas.
inline float cascadeExtent(int cascade) {
    static const float ext[4] = {16.0f, 34.0f, 68.0f, 140.0f};
    return ext[std::clamp(cascade, 0, 3)];
}

// ---- Histogram auto-exposure ----------------------------------------------
struct AutoExposure {
    float exposure = 1.0f;
    // bins: 256 log-luminance bins over [log2(1/256), log2(256)] = [-8, 8]
    void update(const uint32_t* bins, float dt) {
        uint64_t total = 0;
        double weighted = 0.0;
        for (int i = 0; i < 256; ++i) {
            total += bins[i];
            double logLum = -8.0 + (i + 0.5) * (16.0 / 256.0);
            weighted += logLum * static_cast<double>(bins[i]);
        }
        if (total == 0) return;
        double avgLog = weighted / static_cast<double>(total);
        float avgLum = static_cast<float>(std::exp2(avgLog));
        float target = std::clamp(0.18f / std::max(avgLum, 1e-4f), 0.25f, 4.0f);
        float tau = (target > exposure) ? 1.1f : 0.45f; // adapt slower to brightening
        float k = 1.0f - std::exp(-dt / tau);
        exposure += (target - exposure) * k;
    }
};

} // namespace lighting
