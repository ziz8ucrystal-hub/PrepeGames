#include "mesh_gen.h"
#include <cmath>

namespace MeshGen {

MeshData createXZPlane(float width, float depth, int segX, int segZ) {
    MeshData out;
    int cols = segX + 1;
    int rows = segZ + 1;
    out.vertices.reserve(cols * rows);
    for (int iy = 0; iy < rows; ++iy) {
        float v = static_cast<float>(iy) / static_cast<float>(segZ);
        float z = (v - 0.5f) * depth;
        for (int ix = 0; ix < cols; ++ix) {
            float u = static_cast<float>(ix) / static_cast<float>(segX);
            float x = (u - 0.5f) * width;
            out.vertices.push_back({{x, 0.0f, z}, {0.0f, 1.0f, 0.0f}, {u, v}});
        }
    }
    for (int iy = 0; iy < segZ; ++iy) {
        for (int ix = 0; ix < segX; ++ix) {
            uint32_t a = iy * cols + ix;
            uint32_t b = (iy + 1) * cols + ix;
            uint32_t c = (iy + 1) * cols + (ix + 1);
            uint32_t d = iy * cols + (ix + 1);
            out.indices.push_back(a); out.indices.push_back(b); out.indices.push_back(d);
            out.indices.push_back(b); out.indices.push_back(c); out.indices.push_back(d);
        }
    }
    return out;
}

MeshData createBox(float w, float h, float d) {
    MeshData out;
    float hw = w * 0.5f, hh = h * 0.5f, hd = d * 0.5f;
    struct Face { Vec3 n; Vec3 u; Vec3 v; float depth; };
    Face faces[6] = {
        {{ 1, 0, 0}, { 0, 0,-1}, { 0, 1, 0}, hw},
        {{-1, 0, 0}, { 0, 0, 1}, { 0, 1, 0}, hw},
        {{ 0, 1, 0}, { 1, 0, 0}, { 0, 0,-1}, hh},
        {{ 0,-1, 0}, { 1, 0, 0}, { 0, 0, 1}, hh},
        {{ 0, 0, 1}, { 1, 0, 0}, { 0, 1, 0}, hd},
        {{ 0, 0,-1}, {-1, 0, 0}, { 0, 1, 0}, hd}
    };
    float extentsU[6] = {hd, hd, hw, hw, hw, hw};
    float extentsV[6] = {hh, hh, hd, hd, hh, hh};
    for (int f = 0; f < 6; ++f) {
        uint32_t base = static_cast<uint32_t>(out.vertices.size());
        Vec3 c = faces[f].n * faces[f].depth;
        Vec3 du = faces[f].u * extentsU[f];
        Vec3 dv = faces[f].v * extentsV[f];
        out.vertices.push_back({c - du - dv, faces[f].n, {0, 0}});
        out.vertices.push_back({c + du - dv, faces[f].n, {1, 0}});
        out.vertices.push_back({c + du + dv, faces[f].n, {1, 1}});
        out.vertices.push_back({c - du + dv, faces[f].n, {0, 1}});
        out.indices.push_back(base + 0); out.indices.push_back(base + 1); out.indices.push_back(base + 2);
        out.indices.push_back(base + 0); out.indices.push_back(base + 2); out.indices.push_back(base + 3);
    }
    return out;
}

MeshData createCylinder(float rTop, float rBot, float height, int radialSegs) {
    MeshData out;
    float halfH = height * 0.5f;
    float slope = (rBot - rTop) / height;
    for (int y = 0; y <= 1; ++y) {
        float v = static_cast<float>(y);
        float py = halfH - v * height;
        float r = y == 0 ? rTop : rBot;
        for (int x = 0; x <= radialSegs; ++x) {
            float u = static_cast<float>(x) / static_cast<float>(radialSegs);
            float theta = u * 2.0f * 3.14159265f;
            float s = std::sin(theta), c = std::cos(theta);
            Vec3 pos{r * s, py, r * c};
            Vec3 norm = Vec3{s, slope, c}.normalized();
            out.vertices.push_back({pos, norm, {u, 1.0f - v}});
        }
    }
    int stride = radialSegs + 1;
    for (int x = 0; x < radialSegs; ++x) {
        uint32_t a = x;
        uint32_t b = stride + x;
        uint32_t c = stride + x + 1;
        uint32_t d = x + 1;
        out.indices.push_back(a); out.indices.push_back(b); out.indices.push_back(d);
        out.indices.push_back(b); out.indices.push_back(c); out.indices.push_back(d);
    }
    return out;
}

static Vec3 catmullRom(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t) {
    float t2 = t * t;
    float t3 = t2 * t;
    return {
        0.5f * ((2.0f * p1.x) + (-p0.x + p2.x) * t + (2.0f * p0.x - 5.0f * p1.x + 4.0f * p2.x - p3.x) * t2 + (-p0.x + 3.0f * p1.x - 3.0f * p2.x + p3.x) * t3),
        0.5f * ((2.0f * p1.y) + (-p0.y + p2.y) * t + (2.0f * p0.y - 5.0f * p1.y + 4.0f * p2.y - p3.y) * t2 + (-p0.y + 3.0f * p1.y - 3.0f * p2.y + p3.y) * t3),
        0.5f * ((2.0f * p1.z) + (-p0.z + p2.z) * t + (2.0f * p0.z - 5.0f * p1.z + 4.0f * p2.z - p3.z) * t2 + (-p0.z + 3.0f * p1.z - 3.0f * p2.z + p3.z) * t3)
    };
}

MeshData createTubeCatmullRom(const std::vector<Vec3>& points, int tubularSegs, float radius, int radialSegs) {
    MeshData out;
    if (points.size() < 2) return out;
    auto sampleAt = [&](float u) -> Vec3 {
        float scaled = u * static_cast<float>(points.size() - 1);
        int idx = std::min(static_cast<int>(std::floor(scaled)), static_cast<int>(points.size()) - 2);
        float localT = scaled - static_cast<float>(idx);
        const Vec3& p0 = points[std::max(0, idx - 1)];
        const Vec3& p1 = points[idx];
        const Vec3& p2 = points[idx + 1];
        const Vec3& p3 = points[std::min(static_cast<int>(points.size()) - 1, idx + 2)];
        return catmullRom(p0, p1, p2, p3, localT);
    };

    for (int i = 0; i <= tubularSegs; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(tubularSegs);
        Vec3 c = sampleAt(u);
        Vec3 cNext = sampleAt(std::min(1.0f, u + 0.01f));
        Vec3 cPrev = sampleAt(std::max(0.0f, u - 0.01f));
        Vec3 T = (cNext - cPrev).normalized();
        Vec3 up = std::abs(T.z) < 0.9f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
        Vec3 N = Vec3::cross(T, up).normalized();
        Vec3 B = Vec3::cross(T, N).normalized();

        for (int j = 0; j <= radialSegs; ++j) {
            float v = static_cast<float>(j) / static_cast<float>(radialSegs);
            float theta = v * 2.0f * 3.14159265f;
            Vec3 normal = (N * std::cos(theta) + B * std::sin(theta)).normalized();
            Vec3 pos = c + normal * radius;
            out.vertices.push_back({pos, normal, {u, v}});
        }
    }
    int stride = radialSegs + 1;
    for (int i = 0; i < tubularSegs; ++i) {
        for (int j = 0; j < radialSegs; ++j) {
            uint32_t a = i * stride + j;
            uint32_t b = (i + 1) * stride + j;
            uint32_t c = (i + 1) * stride + (j + 1);
            uint32_t d = i * stride + (j + 1);
            out.indices.push_back(a); out.indices.push_back(b); out.indices.push_back(d);
            out.indices.push_back(b); out.indices.push_back(c); out.indices.push_back(d);
        }
    }
    return out;
}

MeshData createSphere(float radius, int widthSegs, int heightSegs) {
    MeshData out;
    for (int y = 0; y <= heightSegs; ++y) {
        float v = static_cast<float>(y) / static_cast<float>(heightSegs);
        float phi = v * 3.14159265f;
        for (int x = 0; x <= widthSegs; ++x) {
            float u = static_cast<float>(x) / static_cast<float>(widthSegs);
            float theta = u * 2.0f * 3.14159265f;
            Vec3 n{
                -std::cos(theta) * std::sin(phi),
                 std::cos(phi),
                 std::sin(theta) * std::sin(phi)
            };
            out.vertices.push_back({n * radius, n, {u, 1.0f - v}});
        }
    }
    int stride = widthSegs + 1;
    for (int y = 0; y < heightSegs; ++y) {
        for (int x = 0; x < widthSegs; ++x) {
            uint32_t a = y * stride + x + 1;
            uint32_t b = y * stride + x;
            uint32_t c = (y + 1) * stride + x;
            uint32_t d = (y + 1) * stride + x + 1;
            if (y != 0) {
                out.indices.push_back(a); out.indices.push_back(b); out.indices.push_back(d);
            }
            if (y != heightSegs - 1) {
                out.indices.push_back(b); out.indices.push_back(c); out.indices.push_back(d);
            }
        }
    }
    return out;
}

std::vector<uint8_t> generateContactShadowRGBA(int size) {
    std::vector<uint8_t> pixels(size * size * 4, 0);
    float half = static_cast<float>(size) * 0.5f;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float dx = (static_cast<float>(x) + 0.5f - half) / half;
            float dy = (static_cast<float>(y) + 0.5f - half) / half;
            float r = std::sqrt(dx * dx + dy * dy);
            float alpha = 0.0f;
            if (r < 0.125f) {
                alpha = 0.72f;
            } else if (r < 0.55f) {
                float t = (r - 0.125f) / (0.55f - 0.125f);
                alpha = 0.72f + (0.32f - 0.72f) * t;
            } else if (r < 1.0f) {
                float t = (r - 0.55f) / (1.0f - 0.55f);
                alpha = 0.32f * (1.0f - t);
            }
            size_t idx = (static_cast<size_t>(y) * size + x) * 4;
            pixels[idx + 0] = 0;
            pixels[idx + 1] = 0;
            pixels[idx + 2] = 0;
            pixels[idx + 3] = static_cast<uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f);
        }
    }
    return pixels;
}

} // namespace MeshGen
