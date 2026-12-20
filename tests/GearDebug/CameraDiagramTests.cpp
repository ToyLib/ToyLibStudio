#include "TestSupport.h"
#include "../../ToyKitGear/src/GearDebug/CameraDiagram.h"

namespace tests {
void RunCameraDiagramTests()
{
    using toy::kit::gear::monitor::CameraDiagram;
    auto projection = Matrix4::CreatePerspectiveFOV(Math::ToRadians(90.f), 2, 1, 1, 100);
    const auto view = CameraDiagram::Make(Matrix4::Identity, projection, 8.f);
    CHECK(view && view->perspective && view->depth == 10.f);
    CHECK(std::abs(view->verticalFov - 90.f) < .001f);
    CHECK(std::abs(view->horizontalFov - 126.87f) < .01f);
    CHECK((view->corners[7] - Vector3(20, 10, 10)).Length() < .001f);
    projection.mat[2][0] = .5f;
    const auto shifted = CameraDiagram::Make(Matrix4::Identity, projection, 8.f);
    CHECK(shifted && std::abs(shifted->corners[7].x - 10.f) < .001f);
    for (float y : {-8.f, 8.f})
    {
        auto world = Matrix4::CreateLookAt(Vector3(0,y,0), Vector3::Zero, Vector3::UnitZ);
        world.Invert();
        const auto side = CameraDiagram::Make(world, Matrix4::CreateOrtho(6,4,1,100), 8.f);
        CHECK(side && !side->perspective && side->heading == Vector3::UnitZ);
        CHECK(side->Project(side->eye, true).y == y);
        CHECK(std::abs(side->Project(side->corners[7], false).x) == 3.f);
        CHECK(std::abs(side->Project(side->corners[7], true).y + y*.25f) < .001f);
    }
}

} // namespace tests
