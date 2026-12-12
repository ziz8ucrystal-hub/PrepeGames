#pragma once
#include "math_utils.h"
#include <vector>
#include <cstdint>

struct Vertex {
    Vec3 pos;
    Vec3 normal;
    Vec2 uv;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

namespace MeshGen {
    MeshData createXZPlane(float width, float depth, int segX, int segZ);
    MeshData createBox(float w, float h, float d);
    MeshData createCylinder(float rTop, float rBot, float height, int radialSegs);
    MeshData createTubeCatmullRom(const std::vector<Vec3>& points, int tubularSegs, float radius, int radialSegs);
    MeshData createSphere(float radius, int widthSegs, int heightSegs);
    std::vector<uint8_t> generateContactShadowRGBA(int size = 64);
}
