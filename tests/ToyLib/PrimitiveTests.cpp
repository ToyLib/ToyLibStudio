#include "TestSupport.h"
#include "Asset/Geometry/PrimitiveMesh.h"
#include <cmath>
#include <limits>

namespace tests
{
namespace
{
using namespace toy::geometry;

void CheckMesh(const PrimitiveMesh& mesh, size_t faces, size_t edges)
{
    CHECK(mesh.triangles.size() == faces * 3);
    CHECK(mesh.lines.size() == edges * 2);
    for (const auto& vertex : mesh.vertices)
    {
        CHECK(std::abs(vertex.normal.LengthSq() - 1) < 0.00001f);
        CHECK(vertex.uv.x >= 0 && vertex.uv.x <= 1);
        CHECK(vertex.uv.y >= 0 && vertex.uv.y <= 1);
    }
    for (size_t i = 0; i < mesh.triangles.size(); i += 3)
    {
        const auto& a = mesh.vertices.at(mesh.triangles[i]);
        const auto& b = mesh.vertices.at(mesh.triangles[i + 1]);
        const auto& c = mesh.vertices.at(mesh.triangles[i + 2]);
        const auto normal = Vector3::Cross(b.position - a.position, c.position - a.position);
        CHECK(Vector3::Dot(normal, a.normal + b.normal + c.normal) > 0);
        CHECK(Vector3::Dot(normal, a.position) >= -0.00001f);
    }
    for (size_t i = 0; i < mesh.lines.size(); i += 2)
    {
        const auto& a = mesh.vertices.at(mesh.lines[i]);
        const auto& b = mesh.vertices.at(mesh.lines[i + 1]);
        CHECK((a.position - b.position).LengthSq() > 0);
    }
}
} // namespace

void RunPrimitiveTests()
{
    CheckMesh(MakeBoxMesh(Vector3{1, 2, 3}), 12, 12);
    CheckMesh(MakePlane(3, 5), 2, 4);
    CheckMesh(MakeCylinder(2, 3, 8), 32, 24);
    CheckMesh(MakeCone(2, 3, 8), 16, 16);
    CheckMesh(MakeRing(1, 3, 8), 16, 16);
    CheckMesh(MakeRing(0, 3, 8), 8, 8);
    auto ring = MakeRing(1, 3, 8, RingUV::Polar);
    CheckMesh(ring, 16, 16);
    CheckMesh(MakeRing(0, 3, 8, RingUV::Polar), 8, 8);
    CHECK(ring.vertices.front().uv.x == 0 && ring.vertices.back().uv.x == 1);
    CHECK(ring.vertices[4].position.z == 1 && ring.vertices[4].uv.x == 0.25f);
    CHECK(ring.vertices[4].uv.y == 0 && ring.vertices[5].uv.y == 1);
    auto sphere = MakeSphere(2, 8, 2);
    CheckMesh(sphere, 48, 56);
    const auto& east = sphere.vertices[2 * 9 + 6];
    CHECK(east.position.z == 2 && east.uv.x == 0.25f && east.uv.y == 0.5f);
    CHECK(sphere.vertices.back().uv.y == 0);
    const Vector3 points[] = {Vector3::Zero, Vector3::Zero, Vector3::UnitX,
                              Vector3::Zero, Vector3::UnitX, Vector3::UnitY};
    auto flat = MakeFlatMesh(points);
    CheckMesh(flat, 1, 3);
    CHECK(flat.vertices.front().normal.z == 1);
    CHECK(MakeFlatMesh(std::span(points).first(3)).vertices.empty());
    CHECK(MakeFlatMesh(std::span(points).first(5)).vertices.empty());
    flat.triangles.back() = 999;
    CHECK(!UploadPrimitive(flat));
    flat.triangles.pop_back();
    CHECK(!UploadPrimitive(flat));
    CheckMesh(MakeSphere(1, 3, 1), 6, 9);
    CheckMesh(MakeCapsule(2, 4, 8, 2), 48, 56);
    auto capsule = MakeCapsule(2, 6, 8, 2);
    CheckMesh(capsule, 64, 72);
    CHECK(capsule.vertices.front().position.y == -3);
    CHECK(capsule.vertices.back().position.y == 3);
    for (const auto& v : capsule.vertices)
    {
        auto center = Vector3::UnitY * Math::Clamp(v.position.y, -1.f, 1.f);
        CHECK(std::abs((v.position - center).LengthSq() - 4) < 0.00001f);
    }
    CHECK(MakeBoxMesh(Vector3{0, 1, 2}).vertices.empty());
    CHECK(MakeCapsule(1, 1).vertices.empty());
    CHECK(MakeSphere(1, 2).vertices.empty());
    CHECK(MakeSphere(1, 32, 0).vertices.empty());
    CHECK(MakeSphere(1, ~0u).vertices.empty());
    CHECK(MakeCone(-1, 1).vertices.empty());
    CHECK(MakeCylinder(1, 0).vertices.empty());
    CHECK(MakePlane(1, std::numeric_limits<float>::infinity()).vertices.empty());
    CHECK(MakeRing(1, 1).vertices.empty());
    CHECK(MakeRing(std::numeric_limits<float>::quiet_NaN(), 1).vertices.empty());
}
} // namespace tests
