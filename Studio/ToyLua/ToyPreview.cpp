#include "ToyPreview.h"
#include "Runtime.h"
#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include <algorithm>
#include <cmath>
#include "Asset/Material/Texture.h"
#include "Camera/CameraManager.h"
#include "Camera/FixedCameraComponent.h"
#include "Graphics/Mesh/WireframeComponent.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include "Input/InputSystem.h"
#include "Render/IRenderer.h"
#include "Render/LightingManager.h"
#include "Render/RenderBackendState.h"

namespace toylua
{
namespace
{
// ToyLua looks down -Z. ToyLib's view matrix looks down +Z.
Vector3 world(Vec3 v, double yaw = 0)
{
    double c = std::cos(yaw), s = std::sin(yaw);
    return Vector3{float(c*v.x+s*v.z),float(v.y),float(s*v.x-c*v.z)};
}

struct Pool
{
    std::vector<toy::PrimitiveComponent*> items;
    size_t used = 0;

    void finish()
    {
        for (size_t i=used; i<items.size(); ++i) items[i]->SetVisible(false);
        used = 0;
    }
};

class Preview final : public toy::Application
{
    PreviewFrame frame;
    Runtime lua;
    std::string script;
    Pool cubes, balls, floors, grids;
    toy::FixedCameraComponent* camera = nullptr;
    toy::SpriteComponent* overlay = nullptr;
    std::vector<toy::WireframeComponent*> lines;
    size_t lineCount = 0;
    std::vector<uint32_t> rgba, previous;
    int previousWidth = 0;

    const char* GetGameWindowTitle() const override { return "ToyLua / ToyLib Preview - Esc"; }

    Vector3 rgb(uint32_t c) const
    {
        if (c<16) c = lua.palette[c];
        return Vector3{float((c>>16)&255)/255,float((c>>8)&255)/255,float(c&255)/255};
    }

    void InitGame() override
    {
        auto* renderer = GetRenderer();
        renderer->GetLightingManager()->SetAmbientColor(Vector3{0.55f,0.55f,0.55f});
        renderer->SetPostEffect({});
#if defined(__APPLE__) && TOY_ENABLE_OPENGL
        // On macOS the SDL launcher -> GL transition can block on the first swap.
        if (toy::RenderBackendState::Get().IsGL()) renderer->SetVSync(false);
#endif
        renderer->SetPerspectiveFov(60);
        renderer->SetShadowEnabled(true);
        renderer->GetLightingManager()->SetLightDirection(Vector3{-4,8,-5},Vector3::Zero);
        camera = GetActorManager()->Create<toy::Actor>()->CreateComponent<toy::FixedCameraComponent>();
        GetCameraManager()->Activate(camera->Handle());
        overlay = GetActorManager()->Create<toy::Actor>()->CreateComponent<toy::SpriteComponent>();
        overlay->SetIsTopLeft(true);
        overlay->SetVisible(false);
        lua.preview = &frame;
        lua.start(script);
        if (lua.failed) SDL_SetWindowTitle(GetSDLWindow(),lua.output.c_str());
    }

    void ShutdownGame() override
    {
        lua.stop();
        cubes = {};
        balls = {};
        floors = {};
        grids = {};
        lines.clear();
    }

    void ProcessInput(const toy::InputState& input) override
    {
        using K = toy::Key;
        if (input.Keyboard.Pressed(K::Escape))
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
        }
        lua.keys.clear();
        auto read = [&](K key, const char* name) {
            if (input.Keyboard.Down(key)) lua.keys.insert(name);
            if (input.Keyboard.Pressed(key) && lua.pressed.size()<64) lua.pressed.emplace_back(name);
        };
        read(K::Left,"left"); read(K::Right,"right");
        read(K::Up,"up"); read(K::Down,"down");
        read(K::Space,"space"); read(K::Enter,"enter");
        for (int i=0; i<36; ++i)
        {
            char name[] = {"abcdefghijklmnopqrstuvwxyz0123456789"[i],0};
            read(static_cast<K>(int(K::A)+i),name);
        }
    }

    void line(Vec3 a, Vec3 b, double yaw, Vector3 color)
    {
        if (lineCount==lines.size())
            lines.push_back(GetActorManager()->Create<toy::Actor>()->CreateComponent<toy::WireframeComponent>(110));
        auto* visual = lines[lineCount++];
        visual->SetVisible(true);
        visual->SetColor(color);
        const Vector3 points[] = {world(a,yaw),world(b,yaw)};
        visual->SetPolyline(points, false);
    }

    // Reuse actors by shape. Only the transform and tint normally change per frame.
    void place(Pool& pool, const Primitive& p, const Vector3& position, Vector3 color,
               unsigned divisions = 0)
    {
        if (pool.used == pool.items.size())
        {
            auto* actor = GetActorManager()->Create<toy::Actor>();
            auto* visual = actor->CreateComponent<toy::PrimitiveComponent>();
            if (divisions)
                visual->SetDrawMode(toy::PrimitiveDrawMode::Wire);
            else if (p.shape == Shape::Floor)
            {
                // Receive directional shadows without casting the floor into the shadow map.
                visual->SetDrawMode(toy::PrimitiveDrawMode::Lit);
                visual->SetEnableShadow(false);
                visual->SetPlane(1, 1);
            }
            else if (p.shape == Shape::Cube) visual->SetCube(1);
            else visual->SetSphere(1);
            pool.items.push_back(visual);
        }
        auto* visual = pool.items[pool.used++];
        if (divisions) visual->SetGrid(1, 1, divisions, divisions);
        visual->SetVisible(true);
        visual->SetColor(color);
        auto* actor = visual->GetOwner();
        actor->SetPosition(position);
        actor->SetRotation(Quaternion(Vector3::UnitY, float(-p.yaw)));
        actor->SetScale(float(p.size));
    }

    void draw(const Primitive& p)
    {
        const auto color = rgb(p.color);
        if (p.shape == Shape::Line)
        {
            line(p.center, p.end, p.yaw, color);
            return;
        }
        if (p.shape != Shape::Floor)
        {
            place(p.shape == Shape::Cube ? cubes : balls, p, world(p.center, p.yaw), color);
            return;
        }
        place(floors, p, Vector3::Zero, color);
        if (p.grid <= 0) return;
        const double half = p.size / 2, y = p.size * 0.0003;
        const double steps = half / p.grid;
        const auto gridColor = color * 0.6f;
        // SetGrid includes both outer edges. Lua anchors the grid at the origin.
        if (steps >= 1 && steps <= 64 && std::abs(steps - std::round(steps)) < 1e-6)
        {
            place(grids, p, Vector3{0,float(y),0}, gridColor, 2 * unsigned(std::round(steps)));
            return;
        }
        const int n = int(std::min(64.0, steps));
        for (int i = -n; i <= n && lineCount < 2048; ++i)
        {
            const double x = i * p.grid;
            line({x,y,-half}, {x,y,half}, p.yaw, gridColor);
            line({-half,y,x}, {half,y,x}, p.yaw, gridColor);
        }
    }

    // Keep Lua's pixel/font rasterizer for the foreground. Only upload changed HUDs.
    void hud()
    {
        rgba.resize(lua.pixels.size());
        bool visible = false;
        for (size_t i=0; i<rgba.size(); ++i)
        {
            auto c = lua.pixels[i];
            if (c==PreviewFrame::transparent) { rgba[i]=0; continue; }
            visible = true;
            if (c<16) c=lua.palette[c];
            rgba[i]=0xff000000 | ((c&255)<<16) | (c&0xff00) | ((c>>16)&255);
        }
        overlay->SetVisible(visible);
        if (!visible || (previousWidth==lua.width && previous==rgba)) return;
        auto tex=std::make_shared<toy::Texture>();
        if (!tex->CreateFromPixels(rgba.data(),lua.width,lua.height,true))
        {
            overlay->SetVisible(false);
            return;
        }
        GetRenderer()->WaitIdle();
        overlay->SetTexture(tex);
        previousWidth=lua.width;
        previous.swap(rgba);
    }

    void UpdateGame(float) override
    {
        // A 4:3 Lua HUD needs centering inside a wider game window.
        auto* renderer=GetRenderer();
        const auto ui=renderer->GetUIScaleInfo();
        if (ui.scale>0)
            overlay->SetOffset(Vector3{(ui.screenW/ui.scale-ui.virtualW)*0.5f,
                                       (ui.screenH/ui.scale-ui.virtualH)*0.5f,0});
        if (!lua.vm || Runtime::Clock::now()<lua.wake) return;
        lua.frame();
        if (lua.failed) { SDL_SetWindowTitle(GetSDLWindow(),lua.output.c_str()); return; }
        if (lua.vm && !lua.paused) return;
        if (renderer->GetVirtualWidth()!=lua.width || renderer->GetVirtualHeight()!=lua.height)
            renderer->SetVirtualResolution(float(lua.width),float(lua.height));
        renderer->SetClearColor(rgb(frame.background));
        auto eye=world(lua.scene.eye), target=world(lua.scene.target);
        if ((target-eye).LengthSq()<1e-10f) target=eye+Vector3::UnitZ;
        camera->SetUpVector(std::abs(target.x-eye.x)+std::abs(target.z-eye.z)<1e-5f
                            ? Vector3::UnitZ : Vector3::UnitY);
        camera->LookAt(eye,target);
        for (const auto& p : frame.objects) draw(p);
        cubes.finish(); balls.finish(); floors.finish(); grids.finish();
        for (size_t i=lineCount; i<lines.size(); ++i) lines[i]->SetVisible(false);
        lineCount=0;
        hud();
    }

public:
    explicit Preview(std::string source) : script(std::move(source)) {}
};
}

std::unique_ptr<toy::Application> makePreview(std::string script)
{
    return std::make_unique<Preview>(std::move(script));
}
}
