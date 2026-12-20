#include "Entry.h"
#include "Render/RenderBackendState.h"
#if TOY_ENABLE_OPENGL
#include "Render/GL/GLTextureGPU.h"
#include "GLStarlight.h"
#endif
#include "Asset/Material/Texture.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include "Input/InputSystem.h"
#include "Render/IRenderer.h"
#include <stdexcept>

namespace firstlight {
namespace {
constexpr toygen::OrbitView DefaultView{
    .yaw=.25f, .pitch=.82f, .distance=10.f, .minDistance=3.f, .maxDistance=25.f
};
std::string formatCount(size_t value)
{
    auto text=std::to_string(value);
    for(size_t i=text.size();i>3;i-=3)
    {
        text.insert(i-3,",");
    }
    return text;
}

constexpr float Rates[] = {.25f,1.f,2.f};
constexpr const char* Speeds[] = {"0.25x","1x","2x"};
}

void Game::InitGame()
{
    camera=AddOrbitCamera(DefaultView);
    frame=std::make_shared<toy::Texture>();
    screen=AddObject().CreateComponent<toy::SpriteComponent>(10);
    SetSceneStyle({.background=Vector3{.012f,.017f,.045f}, .bloom=0.f});
    if (auto kernel=AddComputeProgram("Galaxy.comp",4,sizeof(GpuCosmos::Params)))
    {
        gpu.emplace(*kernel);
        gpuEnabled=true;
    }
#if TOY_ENABLE_OPENGL
    else
    {
        glLight=std::make_shared<GLStarlight>();
    }
#else
    else
    {
        gpuRendering=false;
    }
#endif
    restart();
    draw();
    title=AddHudText(Vector2{32,28},"FIRST LIGHT",Vector3{.93f,.94f,1.f},25);
    phase=AddHudText(Vector2{33,64},"",Vector3{.48f,.79f,1.f},15);
    telemetry=AddHudText(Vector2{33,90},"",Vector3{.66f,.70f,.79f},13);
    particles=AddHudText(Vector2{33,111},"",Vector3{.66f,.70f,.79f},13);
    controls=AddHudText(Vector2{32,675},"",Vector3{.68f,.74f,.85f},14);
    updateHud();
}

void Game::restart()
{
    visibleStars=std::make_shared<uint32_t>(UINT32_MAX);
    cosmos.reset(seed);
    if(simulatingOnGpu())
    {
        gpu->upload(cosmos);
    }
    stepper.Reset();
    camera->SetView(DefaultView);
    autoOrbit=true;
    paused=false;
    dirty=true;
}

void Game::setMode(bool gpuDraw, bool gpuMode)
{
    if(gpuRendering!=gpuDraw)
    {
        visibleStars=std::make_shared<uint32_t>(UINT32_MAX);
    }
    const bool wasGpu=simulatingOnGpu();
    gpuRendering=gpuDraw;
    gpuEnabled=gpuMode && gpu.has_value();
    if(wasGpu && !simulatingOnGpu())
    {
        gpu->download(cosmos);
    }
    if(!wasGpu && simulatingOnGpu())
    {
        gpu->upload(cosmos);
    }
    dirty=true;
}

void Game::ProcessInput(const toy::InputState& input)
{
    if(Pressed(input,toy::Key::Space))
    {
        paused=!paused;
    }
    if(Pressed(input,toy::Key::R))
    {
        restart();
    }
    if(Pressed(input,toy::Key::N))
    {
        ++seed;
        restart();
    }
    if(Pressed(input,toy::Key::H))
    {
        showHud=!showHud;
    }
    if((toy::OpenGLEnabled || gpu) && Pressed(input,toy::Key::P))
    {
        setMode(!gpuRendering,gpuEnabled);
    }
    if(gpu && Pressed(input,toy::Key::G))
    {
        setMode(true,!simulatingOnGpu());
    }
    if(Pressed(input,toy::Key::W))
    {
        arms=!arms;
        dirty=true;
    }
    if(Pressed(input,toy::Key::Num1))
    {
        speed=0;
    }
    if(Pressed(input,toy::Key::Num2))
    {
        speed=1;
    }
    if(Pressed(input,toy::Key::Num3))
    {
        speed=2;
    }
    if(Pressed(input,toy::Key::C))
    {
        camera->SetView(DefaultView);
        autoOrbit=true;
        dirty=true;
    }
    const auto before=camera->View();
    camera->Navigate(input);
    const auto after=camera->View();
    const bool rotated=after.yaw!=before.yaw || after.pitch!=before.pitch;
    if(rotated)
    {
        autoOrbit=false;
    }
    if(rotated || after.distance!=before.distance)
    {
        dirty=true;
    }
}

void Game::UpdateGame(float deltaTime)
{
    const unsigned steps=paused ? 0 : stepper.Advance(deltaTime*Rates[speed]);
    for(unsigned i=0;i<steps;++i)
    {
        if(simulatingOnGpu())
        {
            gpu->advance(cosmos);
        }
        else
        {
            cosmos.advance();
        }
    }
    if(steps && autoOrbit)
    {
        auto view=camera->View();
        view.yaw+=.023f*steps*Cosmos::Step;
        camera->SetView(view);
    }
    if(steps || dirty)
    {
        draw();
    }
    updateHud();
}

void Game::draw()
{
    camera->Aim(Vector3::Zero);
    const auto view=camera->View();
    if(gpuRendering)
    {
        if(!frame->GetGPU())
        {
            std::vector<uint32_t> blank(Starlight::W*Starlight::H);
            if(!frame->LoadFromMemory(blank.data(),Starlight::W,Starlight::H))
            {
                throw std::runtime_error("First Light: cannot create GPU image");
            }
        }
        if(gpu)
        {
            gpu->render(cosmos,arms,view,!simulatingOnGpu());
            gpu->sampleVisible(visibleStars);
            gpu->present(frame);
        }
#if TOY_ENABLE_OPENGL
        else
        {
            *visibleStars=glLight->render(cosmos,view.yaw,view.pitch,10.f/view.distance,
                                          arms,toy::GLTextureGPU::NativeID(*frame));
        }
#endif
    }
    else
    {
        if(!light)
        {
            light=std::make_unique<Starlight>();
        }
        const auto* pixels=light->render(cosmos,view.yaw,view.pitch,10.f/view.distance,arms);
        *visibleStars=light->visibleStars;
        if(!frame->LoadFromMemory(pixels,Starlight::W,Starlight::H))
        {
            throw std::runtime_error("First Light: texture upload failed");
        }
    }
    screen->SetTexture(frame);
    dirty=false;
}

void Game::updateHud()
{
    const float t=cosmos.time();
    const char* stage=t<Cosmos::Expansion ? "01   EXPANSION" :
                      t<10 ? "02   GRAVITATIONAL COLLAPSE" :
                      (simulatingOnGpu() ? t<18 : !cosmos.clouds.empty()) ? "03   CLOUD MERGERS" :
                      t<22 ? "04   DISK FORMATION" : "05   ROTATING GALAXY";
    title->SetText(showHud ? "FIRST LIGHT" : "");
    phase->SetText(showHud ? stage : "");
    std::string status=paused ? "PAUSED" : Speeds[speed];
    status+="   /   T +"+std::to_string(int(t));
    if(simulatingOnGpu())
    {
        status+="   /   VK COMPUTE";
    }
    else
    {
        status+="   /   "+std::to_string(cosmos.clouds.size())+" CLOUDS"+
                  (gpuRendering ? (gpu ? "   /   CPU + GPU IMAGE" : "   /   CPU + GL IMAGE") : "   /   CPU IMAGE");
    }
    if(!arms)
    {
        status+="   /   MASS ONLY";
    }
    telemetry->SetText(showHud ? status : "");
    const auto visible=*visibleStars==UINT32_MAX ? "--" : formatCount(*visibleStars);
    particles->SetText(showHud ? "STARS   "+visible+" VISIBLE   /   "+
                       formatCount(cosmos.stars.size())+" SIMULATED" : "");
    controls->SetText(showHud ?
        std::string("SPACE Pause   1 2 3 Speed   R Replay   N Seed   Drag Orbit   Wheel Zoom   C View   W Arms   P Image")+
        (gpu ? "   G Compute" : "")+"   H Hide" : "");
}
} // namespace firstlight
