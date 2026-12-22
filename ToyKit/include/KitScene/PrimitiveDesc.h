#pragma once

#include "Graphics/Mesh/PrimitiveComponent.h"
#include <variant>

namespace toy::kit {
namespace primitive {

struct Box
{
    Vector3 size {1, 1, 1};
    bool operator==(const Box&) const = default;
};
struct Sphere
{
    float radius = 1;
    bool operator==(const Sphere&) const = default;
};
struct Plane
{
    float width = 1, depth = 1;
    bool operator==(const Plane&) const = default;
};
struct Cylinder
{
    float radius = 1, height = 2;
    bool operator==(const Cylinder&) const = default;
};
struct Cone
{
    float radius = 1, height = 2;
    bool operator==(const Cone&) const = default;
};
struct Capsule
{
    float radius = 1, height = 3;
    bool operator==(const Capsule&) const = default;
};
struct Ring
{
    float innerRadius = 0, outerRadius = 1;
    bool operator==(const Ring&) const = default;
};
struct Grid
{
    float width = 10, depth = 10;
    unsigned xDivisions = 10, zDivisions = 10;
    bool operator==(const Grid&) const = default;
};

using Shape = std::variant<Box, Sphere, Plane, Cylinder, Cone, Capsule, Ring, Grid>;
inline Box Cube(float size) { return Box{Vector3{size, size, size}}; }
inline Ring Disk(float radius) { return Ring{0, radius}; }

} // namespace primitive

// 表示専用。地形やコライダーを登録しない。寸法は倍率を掛ける前の値。
struct PrimitiveDesc
{
    primitive::Shape shape;
    Vector3 position {Vector3::Zero};
    Vector3 color {1, 1, 1};
    Quaternion rotation {Quaternion::Identity};
    float scale = 1;
    PrimitiveDrawMode mode = PrimitiveDrawMode::Lit;
    bool shadow = true;
    bool operator==(const PrimitiveDesc&) const = default;
};

} // namespace toy::kit
