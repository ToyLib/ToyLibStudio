#include "Asset/Geometry/PrimitiveCache.h"
#include "Asset/Geometry/PrimitiveGeometry.h"
#include "Asset/Geometry/PrimitiveMesh.h"
#include "Asset/Geometry/VertexArray.h"
#include <algorithm>
#include <limits>

namespace toy::geometry
{
namespace
{

PrimitiveMesh Build(const PrimitiveSpec& p)
{
    switch (p.shape)
    {
    case Shape::Box:
        return MakeBoxMesh(Vector3{p.x, p.y, p.z});
    case Shape::Sphere:
        return MakeSphere(p.x, p.segments, p.rows);
    case Shape::Cylinder:
        return MakeCylinder(p.x, p.y, p.segments);
    case Shape::Cone:
        return MakeCone(p.x, p.y, p.segments);
    case Shape::Capsule:
        return MakeCapsule(p.x, p.y, p.segments, p.rows);
    case Shape::Plane:
        return MakePlane(p.x, p.y);
    case Shape::Ring:
        return MakeRing(p.x, p.y, p.segments);
    case Shape::Grid: {
        if (p.segments > 512 || p.rows > 512)
        {
            return {};
        }
        PrimitiveMesh grid;
        for (auto point :
             MakeGridXZ(Vector2{-p.x / 2, -p.y / 2}, Vector2{p.x / 2, p.y / 2}, p.segments, p.rows))
        {
            grid.lines.push_back(static_cast<unsigned>(grid.vertices.size()));
            grid.vertices.push_back({point, Vector3::UnitY, Vector2{0, 0}});
        }
        return grid;
    }
    }
    return {};
}

} // namespace

std::shared_ptr<VertexArray> UploadPrimitive(PrimitiveMesh mesh, bool wire)
{
    const auto& indices = wire ? mesh.lines : mesh.triangles;
    if (indices.empty() || indices.size() % (wire ? 2 : 3) != 0 ||
        indices.size() > std::numeric_limits<int>::max() ||
        mesh.vertices.size() > std::numeric_limits<unsigned>::max() ||
        std::any_of(indices.begin(), indices.end(), [&](unsigned i) { return i >= mesh.vertices.size(); }))
    {
        return {};
    }

    // +Z を向く ToyLib のカメラでは、外向きの外積で生成した面は画面上で
    // 時計回りになる。MeshComponent の CCW に合わせ、法線は外向きのままにする。
    if (!wire)
    {
        for (size_t i = 0; i < mesh.triangles.size(); i += 3)
        {
            std::swap(mesh.triangles[i + 1], mesh.triangles[i + 2]);
        }
    }
    std::vector<float> packed;
    packed.reserve(mesh.vertices.size() * 8);
    for (const auto& [p, n, uv] : mesh.vertices)
    {
        packed.insert(packed.end(), {p.x, p.y, p.z, n.x, n.y, n.z, uv.x, uv.y});
    }
    return std::make_shared<VertexArray>(packed.data(), static_cast<unsigned>(mesh.vertices.size()),
                                         indices.data(), static_cast<unsigned>(indices.size()));
}

std::shared_ptr<VertexArray> PrimitiveCache::Get(const PrimitiveSpec& spec, bool wire)
{
    // NaN は順序付きキーにできない。
    if (!std::isfinite(spec.x) || !std::isfinite(spec.y) || !std::isfinite(spec.z))
    {
        return {};
    }
    const auto key = std::pair{spec, wire};
    if (auto it = entries.find(key); it != entries.end())
    {
        if (auto shared = it->second.lock())
        {
            return shared;
        }
    }

    auto result = UploadPrimitive(Build(spec), wire);
    if (!result)
    {
        return {};
    }
    if (entries.size() >= 64)
    {
        std::erase_if(entries, [](const auto& entry) { return entry.second.expired(); });
    }
    entries[key] = result;
    return result;
}

} // namespace toy::geometry
