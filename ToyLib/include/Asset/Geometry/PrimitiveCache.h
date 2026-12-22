#pragma once
#include <compare>
#include <map>
#include <memory>

namespace toy
{
class VertexArray;

namespace geometry
{

enum class Shape
{
    Box,
    Sphere,
    Cylinder,
    Cone,
    Capsule,
    Plane,
    Ring,
    Grid
};

struct PrimitiveSpec
{
    Shape shape;
    float x, y = 0, z = 0; // 寸法。回転体は半径と全高、リングは内半径と外半径。
    unsigned segments = 0, rows = 0;
    auto operator<=>(const PrimitiveSpec&) const = default;
};

// アプリ単位で同じ寸法・分割数・トポロジーの GPU バッファを共有する。
// 最後の利用者が手放すと GPU 資源も解放される。
class PrimitiveCache
{
  public:
    std::shared_ptr<VertexArray> Get(const PrimitiveSpec& spec, bool wire);
    void Clear() { entries.clear(); }

  private:
    std::map<std::pair<PrimitiveSpec, bool>, std::weak_ptr<VertexArray>> entries;
};

} // namespace geometry
} // namespace toy
