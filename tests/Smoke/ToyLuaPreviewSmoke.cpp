#include "TestSupport.h"
#include "ToyLua/ToyPreview.h"
#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "Graphics/Mesh/WireframeComponent.h"
#include "Render/IRenderer.h"
#include "Render/RenderBackendState.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <SDL3/SDL.h>

namespace {
class Probe final : public toy::Component
{
public:
    explicit Probe(toy::Actor* actor) : Component(actor) {}
    bool done = false;
private:
    int frames = 0;
    size_t count = 0;
    void OnUpdate(float) override
    {
        ++frames;
        auto* app = GetOwner()->GetApp();
        auto* actors = app->GetActorManager();
        if (frames == 3 || frames == 13)
        {
            CHECK(app->GetRenderer()->IsShadowEnabled());
            size_t casters = 0, floors = 0;
            for (auto handle : actors->ActorsWith<toy::PrimitiveComponent>())
            {
                auto* visual = handle.Resolve()->GetComponent<toy::PrimitiveComponent>();
                if (!visual->IsVisible() || visual->GetDrawMode() == toy::PrimitiveDrawMode::Wire) continue;
                CHECK(visual->GetDrawMode() == toy::PrimitiveDrawMode::Lit);
                if (visual->GetEnableShadow()) ++casters;
                else ++floors;
            }
            CHECK(floors == 1);
            CHECK(frames == 3 ? casters == 2 : casters > 50);
        }
        if (frames < 12) return;
        const auto shapes = actors->ActorsWith<toy::PrimitiveComponent>().size();
        CHECK(shapes > 50);
        CHECK(actors->ActorsWith<toy::WireframeComponent>().size() >= 12);
        CHECK(app->GetRenderer()->GetDrawCallCount() > 50);
        if (frames == 12) count = shapes;
        CHECK(shapes == count);
        if (frames == 15)
        {
            done = true;
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
    }
};
}

int main(int argc, char** argv)
{
    if (argc > 1) toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    std::ifstream maze(std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()
                       / "Studio/ToyLua/Examples/Maze3D.lua");
    CHECK(maze);
    std::ostringstream script;
    script << R"(
        camera(0,4,8)
        lookat(0,1,0)
        for i=1,4 do
            cls(0)
            floor3d(8,8,1)
            rotateY(15)
            cube(-1.5,1,0,2,12)
            sphere(1.5,1,0,1,11)
            flip()
        end
        for i=1,3 do
            cls(0)
            sphere(0,1,0,1,11)
            flip()
        end
    )" << maze.rdbuf();
    auto app = toylua::makePreview(script.str());
    CHECK(app->Initialize());
    auto* probe = app->GetActorManager()->Create<toy::Actor>()->CreateComponent<Probe>();
    app->RunLoop();
    CHECK(probe->done);
    app->Shutdown();
}
