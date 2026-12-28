#include "Asset/Geometry/PrimitiveMesh.h"
#include "Asset/Geometry/PrimitiveGeometry.h"

#include <cmath>
#include <utility>
#include <numbers>
#include <limits>

namespace toy::geometry
{
namespace
{

bool Positive(float value)
{
    return value > 0 && std::isfinite(value);
}
bool Valid(unsigned segments)
{
    return segments >= 3 && segments <= 512;
}

void Quad(PrimitiveMesh& mesh, const Vector3& a, const Vector3& b, const Vector3& c, const Vector3& d,
          const Vector3& normal, bool edges = true)
{
    const auto i = static_cast<unsigned>(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(), {{a, normal, Vector2{0, 0}},
                                               {b, normal, Vector2{0, 1}},
                                               {c, normal, Vector2{1, 1}},
                                               {d, normal, Vector2{1, 0}}});
    mesh.triangles.insert(mesh.triangles.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
    if (edges)
    {
        mesh.lines.insert(mesh.lines.end(), {i, i + 1, i + 1, i + 2, i + 2, i + 3, i + 3, i});
    }
}

// 円周の始点と終点は同じ位置で U だけを変える。
Vector3 Radial(unsigned i, unsigned count)
{
    const double a = 2 * std::numbers::pi * (i % count) / count;
    return Vector3{float(std::cos(a)), 0, float(-std::sin(a))};
}

// 側面とは法線を分けて、上下の蓋とリングを生成する。
void Cap(PrimitiveMesh& mesh, float inner, float outer, float y, bool top, unsigned n)
{
    const auto base = static_cast<unsigned>(mesh.vertices.size());
    const Vector3 normal{0, top ? 1.f : -1.f, 0};
    auto vertex = [&](Vector3 p) {
        mesh.vertices.push_back({Vector3{p.x, y, p.z}, normal,
                                 Vector2{0.5f + 0.5f * (p.x / outer), 0.5f + 0.5f * (p.z / outer)}});
    };
    for (unsigned i = 0; i < n; ++i)
    {
        vertex(Radial(i, n) * outer);
    }
    if (inner == 0)
    {
        vertex(Vector3::Zero);
    }
    else
    {
        for (unsigned i = 0; i < n; ++i)
        {
            vertex(Radial(i, n) * inner);
        }
    }
    for (unsigned i = 0; i < n; ++i)
    {
        unsigned a = base + i, b = base + (i + 1) % n;
        if (!top)
        {
            std::swap(a, b);
        }
        const auto c = inner == 0 ? base + n : a + n;
        mesh.triangles.insert(mesh.triangles.end(), {c, a, b});
        mesh.lines.insert(mesh.lines.end(), {a, b});
        if (inner > 0)
        {
            mesh.triangles.insert(mesh.triangles.end(), {c, b, b + n});
            mesh.lines.insert(mesh.lines.end(), {c, b + n});
        }
    }
}

PrimitiveMesh RoundBody(float r, float h, unsigned n, bool cone)
{
    if (!Positive(r) || !Positive(h) || !Valid(n))
    {
        return {};
    }
    PrimitiveMesh mesh;
    const float half = h / 2;
    const double length = std::hypot(double(h), double(r));
    for (unsigned i = 0; i <= n; ++i)
    {
        const auto dir = Radial(i, n);
        const auto normal = cone ? dir * float(h / length) + Vector3::UnitY * float(r / length) : dir;
        const float u = float(i) / n;
        mesh.vertices.push_back({dir * r - Vector3::UnitY * half, normal, Vector2{u, 1}});
        mesh.vertices.push_back({dir * (cone ? 0.f : r) + Vector3::UnitY * half, normal, Vector2{u, 0}});
        if (i == n)
        {
            break;
        }
        const unsigned j = 2 * i;
        mesh.triangles.insert(mesh.triangles.end(), {j, j + 2, j + 1});
        if (!cone)
        {
            mesh.triangles.insert(mesh.triangles.end(), {j + 1, j + 2, j + 3});
        }
        mesh.lines.insert(mesh.lines.end(), {j, j + 1});
    }
    Cap(mesh, 0, r, -half, false, n);
    if (!cone)
    {
        Cap(mesh, 0, r, half, true, n);
    }
    return mesh;
}

PrimitiveMesh Rounded(float r, float halfBody, unsigned n, unsigned stacks)
{
    if (!Positive(r) || !Valid(n) || stacks < 1 || stacks > 256)
    {
        return {};
    }
    PrimitiveMesh mesh;
    const unsigned last = 2 * stacks + (halfBody > 0);
    mesh.vertices.reserve((last + 1) * (n + 1));
    for (unsigned row = 0; row <= last; ++row)
    {
        const bool lower = row <= stacks;
        const double angle =
            (lower ? double(row) - stacks : double(row) - last + stacks) * std::numbers::pi / (2 * stacks);
        const float width = row == 0 || row == last ? 0.f : float(std::cos(angle));
        const float ny = float(std::sin(angle));
        const float y = ny * r + (lower ? -halfBody : halfBody);
        for (unsigned i = 0; i <= n; ++i)
        {
            const auto radial = Radial(i, n) * width;
            mesh.vertices.push_back({radial * r + Vector3::UnitY * y, radial + Vector3::UnitY * ny,
                                     Vector2{1.f - float(i) / n, 1.f - float(row) / last}});
            if (i == n || row == last)
            {
                continue;
            }
            const unsigned a = row * (n + 1) + i, b = a + n + 1;
            // 極で面積ゼロになる三角形と緯線を作らない。
            if (row > 0)
            {
                mesh.triangles.insert(mesh.triangles.end(), {a, a + 1, b});
                mesh.lines.insert(mesh.lines.end(), {a, a + 1});
            }
            if (row + 1 < last)
            {
                mesh.triangles.insert(mesh.triangles.end(), {b, a + 1, b + 1});
            }
            mesh.lines.insert(mesh.lines.end(), {a, b});
        }
    }
    return mesh;
}

} // namespace

PrimitiveMesh MakeBoxMesh(const Vector3& size)
{
    PrimitiveMesh mesh;
    const auto points = MakeBox(size);
    if (points.empty())
    {
        return mesh;
    }
    const Vector3 normals[] = {Vector3::UnitY, Vector3::UnitX * (-1), Vector3::UnitZ,
                               Vector3::UnitX, Vector3::UnitZ * (-1), Vector3::UnitY * (-1)};
    for (unsigned face = 0; face < 6; ++face)
    {
        const auto i = face * 6;
        Quad(mesh, points[i], points[i + 1], points[i + 2], points[i + 5], normals[face], false);
    }
    // 上下の輪郭と、それらを結ぶ4辺。
    mesh.lines = {0, 1, 1, 2, 2, 3, 3, 0, 20, 21, 21, 22, 22, 23, 23, 20, 0, 20, 1, 23, 2, 22, 3, 21};
    return mesh;
}

PrimitiveMesh MakePlane(float width, float depth)
{
    if (!Positive(width) || !Positive(depth))
    {
        return {};
    }
    PrimitiveMesh mesh;
    const float x = width / 2, z = depth / 2;
    Quad(mesh, Vector3{-x, 0, -z}, Vector3{-x, 0, z}, Vector3{x, 0, z}, Vector3{x, 0, -z}, Vector3::UnitY);
    return mesh;
}

PrimitiveMesh MakeCylinder(float r, float h, unsigned n)
{
    return RoundBody(r, h, n, false);
}
PrimitiveMesh MakeCone(float r, float h, unsigned n)
{
    return RoundBody(r, h, n, true);
}
PrimitiveMesh MakeSphere(float r, unsigned n, unsigned stacks)
{
    return Rounded(r, 0, n, stacks);
}

PrimitiveMesh MakeCapsule(float r, float h, unsigned n, unsigned stacks)
{
    if (!Positive(h) || h / 2 < r)
    {
        return {};
    }
    return Rounded(r, h / 2 - r, n, stacks);
}

PrimitiveMesh MakeRing(float inner, float outer, unsigned n, RingUV uv)
{
    if (!Positive(outer) || !(inner >= 0 && inner < outer) || !Valid(n))
    {
        return {};
    }
    PrimitiveMesh mesh;
    if (uv == RingUV::Planar)
    {
        Cap(mesh, inner, outer, 0, true, n);
        return mesh;
    }

    // 円周の継ぎ目で U=0 と U=1 に別々の頂点が必要。
    for (unsigned i = 0; i <= n; ++i)
    {
        const auto dir = Radial(n - i, n);
        const float u = float(i) / n;
        mesh.vertices.push_back({dir * inner, Vector3::UnitY, Vector2{u, 0}});
        mesh.vertices.push_back({dir * outer, Vector3::UnitY, Vector2{u, 1}});
        if (i == n)
        {
            break;
        }
        const auto a = 2 * i;
        if (inner > 0)
        {
            mesh.triangles.insert(mesh.triangles.end(), {a, a + 2, a + 1});
            mesh.lines.insert(mesh.lines.end(), {a, a + 2});
        }
        mesh.triangles.insert(mesh.triangles.end(), {a + 1, a + 2, a + 3});
        mesh.lines.insert(mesh.lines.end(), {a + 1, a + 3});
    }
    return mesh;
}

PrimitiveMesh MakeFlatMesh(std::span<const Vector3> triangles)
{
    if (triangles.size() % 3 != 0 || triangles.size() > std::numeric_limits<int>::max())
    {
        return {};
    }
    PrimitiveMesh mesh;
    mesh.vertices.reserve(triangles.size());
    mesh.triangles.reserve(triangles.size());
    for (size_t i = 0; i < triangles.size(); i += 3)
    {
        const auto normal = Vector3::Cross(triangles[i + 1] - triangles[i], triangles[i + 2] - triangles[i]);
        const float lengthSq = normal.LengthSq();
        if (!std::isfinite(lengthSq) || lengthSq <= 1.0e-12f)
        {
            continue;
        }
        const auto direction = Vector3::Normalize(normal);
        const auto a = static_cast<unsigned>(mesh.vertices.size());
        for (const auto& point : triangles.subspan(i, 3))
        {
            mesh.vertices.push_back({point, direction, Vector2{0, 0}});
        }
        mesh.triangles.insert(mesh.triangles.end(), {a, a + 1, a + 2});
        mesh.lines.insert(mesh.lines.end(), {a, a + 1, a + 1, a + 2, a + 2, a});
    }
    return mesh;
}

} // namespace toy::geometry
