#include "Entry.h"
#include "ToyLib.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include "Render/LightingManager.h"
#include "Render/RenderQueue.h"
#include "Asset/Geometry/Mesh.h"
#include <type_traits>
#include <cmath>

namespace game_entry::CoolClock {
using namespace toy;

// wolf.glb の Wolf_Fur だけを半透明にし、胴体は通常の不透明描画に残す。
class WolfMesh final : public SkeletalMeshComponent
{
public:
    using SkeletalMeshComponent::SkeletalMeshComponent;

    void GatherRenderItems(RenderQueue& queue) override
    {
        const auto first = queue.Items().size();
        SkeletalMeshComponent::GatherRenderItems(queue);
        if (!GetMesh())
        {
            return;
        }
        const auto fur = GetMesh()->GetMaterial(4);
        for (auto i = first; i < queue.Items().size(); ++i)
        {
            auto& item = queue.Items()[i];
            if (!fur || item.material.ptr != fur.get())
            {
                continue;
            }
            auto payload = queue.GetSkinnedMeshPayload(item.payloadIndex);
            payload.opacity = .45f;
            item.payloadIndex = queue.PushSkinnedMeshPayload(payload);
            item.blend = BlendMode::Alpha;
        }
    }
};

// 元の垂直画角70度に合わせ、共通の投影設定を変えずに奥行きを補正する。
Vector3 Application::Project(Vector3 point)
{
    const float fov = GetRenderer()->GetPerspectiveFov();
    point.z *= std::tan(Math::ToRadians(35.f)) / std::tan(Math::ToRadians(fov * .5f));
    return point;
}

template<class T>
Actor* Application::Model(const char* file, Vector3 position, float scale)
{
    auto* actor = GetActorManager()->Create<Actor>();
    actor->SetPosition(Project(position));
    actor->SetScale(scale);
    auto* mesh = actor->CreateComponent<T>();
    mesh->SetMesh(GetAssetManager()->GetMesh(toy::Mount::Assets, file));
    if constexpr (std::is_base_of_v<SkeletalMeshComponent, T>)
    {
        if (auto* player = mesh->Animation())
        {
            player->Play(0);
        }
    }
    return actor;
}

void Application::InitGame()
{
    // 時計の表示は OS の現地時刻を使い、背景と照明は SetPeriod で切り替える。
    GetTimeOfDaySystem()->SetTime(14, 43);
    GetTimeOfDaySystem()->SetTimeScale(0);
    GetTimeOfDaySystem()->SetRunning(false);
    GetRenderer()->SetPostEffect({});
    GetAudioSystem()->StopMusic(MusicLayer::Scene);

    auto* camera = GetActorManager()->Create<Actor>()->CreateComponent<FixedCameraComponent>();
    camera->LookAt(Vector3::Zero, Vector3(0, 0, -1));
    GetCameraManager()->Activate(camera->Handle());

    const Vector3 center(0, 0, -90);
    Model("dial.glb", center, .005f)->SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
    hour = Model("hour.glb", center + Vector3(0,0,3), .08f);
    minute = Model("min.glb", center + Vector3(0,0,5), .1f);
    second = Model("sec.glb", center + Vector3(0,0,7), .1f);
    Model<WolfMesh>("wolf.glb", Vector3(100, -100, -200), 1);
    cat = Model<SkeletalMeshComponent>("cat.glb", start, 1);
    cat->SetRotation(Quaternion(Vector3::UnitY, Math::ToRadians(-3.f)));
    runner = cat->GetComponent<SkeletalMeshComponent>();
    runner->SetVisible(false);

    auto* emitter = GetActorManager()->Create<Actor>();
    emitter->SetPosition(Project(start + Vector3(0, 0, 100)));
    smoke = emitter->CreateComponent<ParticleComponent>();
    smoke->SetTexture(GetAssetManager()->GetTexture(toy::Mount::Assets, "smoke.jpg"));
    smoke->Configure({.mode = ParticleMode::Smoke,
                 .emission = {.capacity = 5, .duration = .8f, .warmStart = false},
                 .particle = {.lifetime = 1.f, .size = 200.f},
                 .motion = {.spread = 80.f, .lift = 15.f}});

    forest = GetActorManager()->Create<Actor>()->CreateComponent<SpriteComponent>(-1, VisualLayer::Background2D);
    CreateDigits();
    UpdateGame(0);
}

void Application::CreateDigits()
{
    auto* hud = GetActorManager()->Create<Actor>();
    for (int i = 0; i < digits.size(); ++i)
    {
        auto* glyph = digits[i] = hud->CreateComponent<SpriteComponent>();
        glyph->SetIsTopLeft(false);
        if (i < 8)
        {
            glyph->SetOffset(Vector3{720.f + i * 64, 624, 0});
        }
        else
        {
            glyph->SetScale(.4f, .4f);
            glyph->SetOffset(Vector3{890.f + (i - 7) * 25.6f, 540, 0});
        }
    }
}

void Application::SetPeriod(int h)
{
    const int index = h < 5 || h >= 20 ? 3 : h < 11 ? 0 : h < 16 ? 1 : 2;
    if (period == index)
    {
        return;
    }
    period = index;
    const Vector3 ambient[] = {Vector3{.3f,.3f,.3f},Vector3{1,1,1},Vector3{.6f,.6f,.5f},Vector3{.72f,.72f,.82f}};
    const Vector3 diffuse[] = {Vector3{.8f,.8f,.8f},Vector3{1,1,1},Vector3{.6f,.3f,.1f},Vector3{.35f,.25f,.45f}};
    EnvironmentSettings environment;
    environment.sky = SkyMode::None;
    environment.weather.overlay = false;
    environment.lighting.mode = LightingMode::Manual;
    environment.lighting.sun.Position = Vector3(-1, 7, 10);
    environment.lighting.ambient = ambient[index];
    environment.lighting.sun.DiffuseColor = diffuse[index];
    environment.fog.base = {.MaxDist = 1800.f, .MinDist = 1200.f, .Color = Vector3(.4f, .4f, .4f)};
    GetEnvironmentSystem()->Configure(environment);
    forest->SetTexture(GetAssetManager()->GetTexture(toy::Mount::Assets, "bg" + std::to_string(index+1) + ".jpg"));
}

void Application::Tick(const std::tm& t)
{
    SetPeriod(t.tm_hour);
    auto turn = [](Actor* hand, float degrees) {
        hand->SetRotation(Quaternion(Vector3::UnitZ, Math::ToRadians(degrees)));
    };
    turn(hour, (t.tm_hour % 12) * 30 + t.tm_min * .5f);
    turn(minute, t.tm_min * 6);
    turn(second, t.tm_sec * 6);
    char text[19];
    if (std::strftime(text, sizeof text, "%H:%M.%S%Y/%m/%d", &t) == digits.size())
    {
        for (size_t i = 0; i < digits.size(); ++i)
        {
            const char c = text[i];
            const std::string name = c == ':' ? "colon" : c == '.' ? "dot" :
                                     c == '/' ? "slash" : std::string(1,c);
            digits[i]->SetTexture(GetAssetManager()->GetTexture(toy::Mount::Assets, "num/" + name + ".png"));
        }
    }
    if (t.tm_sec == 0)
    {
        runTime = 0;
        smoke->Restart();
    }
}

void Application::UpdateGame(float dt)
{
    const auto now = std::time(nullptr);
    if (now != lastTick)
    {
        if (const auto* time = std::localtime(&now))
        {
            Tick(*time);
        }
        lastTick = now;
    }
    if (runTime >= 10)
    {
        return;
    }
    runTime += dt;
    runner->SetVisible(runTime < 10);
    cat->SetPosition(Project(start + (end-start) * (runTime / 10)));
}
} // namespace game_entry::CoolClock
