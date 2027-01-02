#include "GameplaySmoke.h"
#include "GameplayPreview.h"
#include "KitCharacter/Asset/CharacterAsset.h"
#include "KitWorld/Object/ObjectJson.h"
#include "KitWorld/Object/StaticObject.h"
#include "KitWorld/Light/LocalLightRuntime.h"
#include "KitGameplay/Projectile/ProjectileJson.h"
#include "KitGameplay/Projectile/ProjectileEffect.h"
#include "KitGameplay/Projectile/ProjectileResolver.h"
#include "Engine/Core/Application.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitWorld/Particle/ParticleRuntime.h"
#include "KitWorld/Particle/ParticleJson.h"
#include "../../Game/ProjectData.h"
#include <fstream>
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Light/SpotLightComponent.h"
#include "KitCore/Project/ProjectPaths.h"
#include "KitGameplay/TargetSelector.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Graphics/Sprite/GroundConformSpriteComponent.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Environment/WeatherOverlayComponent.h"
#include "Environment/EnvironmentSystem.h"
#include "KitScene/Environment/EnvironmentDocument.h"
#include "TestBody.h"
#include "ToyKit.h"
#include "../../ToyKitGear/Apps/ProjectileDesigner/Editor.h"
#include "KitGameplay/Projectile/ProjectileShots.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/CombatSettings.h"
#include <limits>
#include "KitWorld/Object/ObjectRuntime.h"
#include "Asset/Geometry/VertexArray.h"
#include "Physics/PhysWorld.h"
#include "Render/LightingManager.h"
#include "Render/RenderQueue.h"
#include "ToyLib.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/AppearancePanel.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/LightPanel.h"
#include "Physics/BoundingVolumeComponent.h"
#include <filesystem>

namespace gameplay
{
using namespace toy::kit;

namespace
{
struct TestProjectile : Projectile
{
    using Projectile::Projectile;
    using Projectile::GetActor;
    using Projectile::OnUpdate;
};
}

void CheckSkyAndWeather(toy::Application& app)
{
    toy::Actor actor(&app);
    auto* env = app.GetEnvironmentSystem();
    CHECK(!env->Active());
    auto lights = app.GetRenderer()->GetLightingManager();
    const auto ambient = lights->GetAmbientColor();
    env->SetWeather(toy::WeatherType::RAIN, .5f);
    CHECK(env->State().overlay.rain == .2f && env->EffectSeconds() == 0);
    env->TransitionWeather(toy::WeatherType::STORM, 1.f, 5.f);
    CHECK(env->Settings().weather.type == toy::WeatherType::STORM);
    CHECK(env->State().overlay.rain == .2f && env->State().dome.lightning == 0.f);
    env->SetWeather(toy::WeatherType::STORM);
    CHECK(env->State().dome.lightning == .8f);
    env->TransitionWeather(toy::WeatherType::CLEAR, 1.f, 5.f);
    env->Clear();
    CHECK(!env->Active() && lights->GetAmbientColor() == ambient);
    auto* clock = app.GetTimeOfDaySystem();
    const auto before = *clock;
    clock->SetTime(12, 13);
    env->SetWeather(toy::WeatherType::RAIN, .25f);
    {
        toy::kit::EnvironmentRuntime scene(app);
        auto& d = scene.Settings();
        d.time.restoreOnExit = true;
        d.time.hour = 22;
        d.sky = toy::SkyMode::Space;
        d.lighting.automatic = false;
        d.lighting.intensity = .35f;
        scene.Apply(true);
        CHECK(clock->GetHour() == 22 && lights->GetSunIntensity() == .35f);
        CHECK(env->State().overlay.rain == 0);
    }
    CHECK(clock->GetHour() == 12 && clock->GetMinute() == 13);
    CHECK(env->State().overlay.rain == .1f);
    env->Clear();
    {
        toy::kit::EnvironmentRuntime scene(app);
        scene.Settings().time.hour = 17;
        scene.Apply(true);
    }
    CHECK(clock->GetHour() == 17 && !env->Active());
    *clock = before;
    {
        auto preset = [](const std::string& name)
        {
            std::ifstream file("Game/OniTaiji/KitGear/Scenes/Prologue/Environments/" + name + ".json");
            return EnvironmentAsset{.desc = ParseEnvironment(std::string(std::istreambuf_iterator<char>(file), {}))};
        };
        EnvironmentRuntime runtime(app);
        runtime.SetSettings(preset("TrailRain"));
        const float rain = env->State().overlay.rain;
        CHECK(rain > 0.f);
        runtime.SetSettings(preset("Clear"), 2.5f);
        CHECK(env->WeatherFadeRemaining() == 2.5f && env->State().overlay.rain == rain);
        CHECK(env->Settings().weather.type == toy::WeatherType::CLEAR);
        CHECK(runtime.Light(0) && runtime.Light(0)->GetIntensity() == 1.f);
        runtime.Update(1.25f);
        CHECK(std::abs(runtime.Light(0)->GetIntensity() - .5f) < .001f);
        runtime.Update(1.25f);
        CHECK(runtime.Light(0)->GetIntensity() == 0.f);
    }
    auto* sky = actor.CreateComponent<toy::SpaceDomeComponent>();
    toy::RenderQueue queue;
    sky->GatherRenderItems(queue);
    CHECK(queue.Items().size() == 1);
    const auto& item = queue.Items().front();
    CHECK(item.type == toy::RenderItemType::SkyDome);
    CHECK(queue.GetSkyDomePayload(item.payloadIndex).space);
    const auto* renderer = app.GetRenderer();
    CHECK(item.world.GetTranslation() == renderer->GetInvViewMatrix().GetTranslation());
    const auto expected = renderer->GetViewMatrix() * renderer->GetProjectionMatrix();
    for (int row = 0; row < 4; ++row)
    {
        for (int col = 0; col < 4; ++col)
        {
            CHECK(item.viewProj.mat[row][col] == expected.mat[row][col]);
        }
    }

    queue.Clear();
    constexpr float amounts[][4] = {
        {0,0,0,0}, {0,0,0,1}, {0,.1f,0,0}, {.4f,.3f,0,0}, {.7f,.4f,0,0}, {0,.6f,.8f,0}
    };
    for (int i = 0; i < 6; ++i)
    {
        env->SetWeather(static_cast<toy::WeatherType>(i));
        CHECK(env->State().overlay.rain == amounts[i][0]);
        CHECK(env->State().overlay.mist == amounts[i][1]);
        CHECK(env->State().overlay.snow == amounts[i][2]);
        CHECK(env->State().overlay.flare == amounts[i][3]);
    }
    for (auto* visual : renderer->VisualComponents())
    {
        if (auto* overlay = dynamic_cast<toy::WeatherOverlayComponent*>(visual))
        {
            overlay->GatherRenderItems(queue);
        }
    }
    CHECK(queue.Items().size() == 1);
    CHECK(queue.GetOverlayPayload(queue.Items().front().payloadIndex).snowAmount == .8f);
    env->Clear();
}

void CheckFootPlane(toy::Application& app)
{
    auto& terrain = app.GetPhysWorld()->Terrain();
    terrain.SetPolygons({{Vector3(-20,-10,-20), Vector3(0,0,20), Vector3(20,10,-20)}});
    toy::Actor actor(&app), water(&app);
    actor.SetPosition(Vector3(0, 2, 0));
    auto* ocean = water.CreateComponent<toy::OceanComponent>();
    ocean->SetFollowCamera(false);
    ocean->SetHeight(.25f);
    auto* grid = actor.CreateComponent<toy::GroundConformSpriteComponent>();
    grid->SetTexture(app.GetAssetManager()->GetSoftShadowTexture());
    grid->SetSize(4, 4);
    grid->SetGridDiv(4);
    grid->SetMaxDeltaFromCenter(2);
    grid->SetGroundLift(.2f);
    toy::FootSpriteComponent* sprite = grid;
    auto check = [&](float level, float extent = 100.f) {
        toy::RenderQueue queue;
        sprite->GatherRenderItems(queue);
        const auto* mesh = queue.Items().at(0).geometry.ptr;
        const auto* bytes = static_cast<const unsigned char*>(mesh->GetVertexData());
        for (unsigned i = 0; i < mesh->GetVertexCount(); ++i)
        {
            float p[3];
            std::memcpy(p, bytes + i * mesh->GetVertexStrideBytes(), sizeof(p));
            float y = .5f * p[0];
            if (std::abs(p[0]) <= extent && std::abs(p[2]) <= extent)
            {
                y = std::max(y, level);
            }
            CHECK(std::abs(p[1] - y - .2f) < .001f);
        }
    };
    check(-10);
    sprite->SetFitToGroundPlane(true);
    check(.25f);
    ocean->SetHeight(1.5f);
    check(1.5f);
    ocean->SetSize(2);
    check(1.5f, 1);
    ocean->SetVisible(false);
    check(-10);
    ocean->SetVisible(true);
    ocean->SetHeight(3);
    check(-10);
    actor.SetPosition(Vector3(0, 4, 0));
    check(3, 1);
    sprite->SetFitToGroundPlane(false);
    check(-10);
    terrain.SetPolygons({});
}

void CheckSimpleShadow(toy::Application& app)
{
    auto* physics = app.GetPhysWorld();
    // 勾配 1/2 の床。上方の別の面に影が飛ばず、端も地面から離れないこと。
    physics->Terrain().SetPolygons({
        {Vector3(-20,-10,-20), Vector3(0,0,20), Vector3(20,10,-20)},
        {Vector3(-20,20,-20), Vector3(0,20,20), Vector3(20,20,-20)}
    });
    toy::Actor actor(&app);
    ObjectDesc data;
    data.simpleShadow = true;
    data.shadowAlpha = .45f;
    const toy::Cube bounds{Vector3(-4,0,-4), Vector3(4,8,4)};
    ApplyObjectShadow(actor, data, bounds, false);
    auto* shadow = actor.GetComponent<toy::FootSpriteComponent>();
    CHECK(shadow && shadow->GetTexture() == app.GetAssetManager()->GetSoftShadowTexture());
    toy::RenderQueue queue;
    for (float scale : {1.f, .5f})
    {
        actor.SetScale(scale);
        queue.Clear();
        shadow->GatherRenderItems(queue);
        const auto& item = queue.Items().at(0);
        CHECK(item.depthTest && !item.depthWrite && item.blend == toy::BlendMode::Alpha);
        CHECK(queue.GetUnlitQuadPayload(item.payloadIndex).opacity == .45f);
        const auto* grid = item.geometry.ptr;
        CHECK(grid && grid->GetVertexCount() >= 16 && grid->GetVertexData());
        const auto* bytes = static_cast<const unsigned char*>(grid->GetVertexData());
        float maxX = 0;
        for (unsigned i = 0; i < grid->GetVertexCount(); ++i)
        {
            float pos[3];
            std::memcpy(pos, bytes + i * grid->GetVertexStrideBytes(), sizeof(pos));
            CHECK(std::abs(pos[1] - .5f * pos[0] - .025f) < .001f);
            maxX = std::max(maxX, pos[0]);
        }
        CHECK(std::abs(maxX - 4.f * scale) < .001f);
    }
    const auto lights = app.GetRenderer()->GetLightingManager();
    const auto original = lights->GetDirectionalLight();
    const auto intensity = lights->GetSunIntensity();
    lights->SetSunIntensity(1.f);
    lights->SetLightDiffuseColor(Vector3::One);
    data.shadowMode = SimpleShadowMode::Directional;
    data.maxStretch = 3.f;
    ApplyObjectShadow(actor, data, bounds, false);
    auto checkProjection = [&](Vector3 source, float minX, float maxX) {
        lights->SetLightDirection(source, Vector3::Zero);
        queue.Clear();
        shadow->GatherRenderItems(queue);
        const auto& item = queue.Items().at(0);
        const auto* grid = item.geometry.ptr;
        const auto* bytes = static_cast<const unsigned char*>(grid->GetVertexData());
        float left = 0, right = 0;
        bool center = false;
        for (unsigned i = 0; i < grid->GetVertexCount(); ++i)
        {
            float v[3];
            std::memcpy(v, bytes + i * grid->GetVertexStrideBytes(), sizeof(v));
            CHECK(std::abs(v[1] - .5f * v[0] - .025f) < .001f);
            center |= std::abs(v[0]) < .001f && std::abs(v[2]) < .001f;
            left = std::min(left, v[0]);
            right = std::max(right, v[0]);
        }
        CHECK(center && std::abs(left - minX) < .001f && std::abs(right - maxX) < .001f);
        return queue.GetUnlitQuadPayload(item.payloadIndex).opacity;
    };
    const float noon = checkProjection(Vector3::UnitY, -2, 2);
    CHECK(checkProjection(Vector3(-1,1,0), -2, 4) < noon);
    // 位置も長さも同じまま光の向きを反転して、頂点の再計算を確認する。
    checkProjection(Vector3(1,1,0), -4, 2);
    checkProjection(Vector3(-10,1,0), -2, 6);
    checkProjection(Vector3(-1,0,0), -2, 2);
    lights->SetSunIntensity(0.f);
    CHECK(checkProjection(Vector3(-10,1,0), -2, 2) < noon * .5f);
    lights->SetSunIntensity(1.f);
    data.shadowMode = SimpleShadowMode::Contact;
    ApplyObjectShadow(actor, data, bounds, false);
    CHECK(checkProjection(Vector3(1,1,0), -2, 2) == data.shadowAlpha);
    lights->SetDirectionalLight(original);
    lights->SetSunIntensity(intensity);
    data.simpleShadow = false;
    ApplyObjectShadow(actor, data, bounds, false);
    queue.Clear();
    shadow->GatherRenderItems(queue);
    CHECK(queue.Items().empty());
    physics->Terrain().SetPolygons({});
}

void CheckCharacterLights(toy::Application& app)
{
    const auto& registered = app.GetRenderer()->GetLightingManager()->GetPointLights();
    const auto initial = registered.size();
    {
        auto master = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Master.json");
        // 移動に追従する真下向きのライトをテスト用に設定する。
        master.appearance.lights = {{.light = {.name = "MasterSpot", .type = LocalLightType::Spot,
                                              .position = Vector3(0, 5, 0), .castShadow = true}}};
        Character body(&app, character::MakeNPCCreateInfo(master));
        body.SetPosition(Vector3(2, 3, 4));
        auto* spot = body.GetActorHandle().Resolve()->GetComponent<toy::SpotLightComponent>();
        CHECK(spot && spot->GetCastShadow() && spot->IsEnabled() && registered.size() == initial + 1);
        namespace rt = toy::kit::runtime;
        rt::CharacterRegistry registry;
        registry.Standard(master);
        rt::ActionController controller;
        registry.RegisterBinding("Test.Light", "SetLight");
        controller.actions.emplace("Test.Light", registry.actions.at("Test.Light"));
        rt::BehaviorContext ctx{body, {}, controller};
        ctx.allowed = {"Test.Light"};
        auto script = rt::MakeLuaStateBehavior({}, "Lights", std::make_shared<const std::string>(R"lua(
            return {
                onEnter=function(self, ctx)
                    assert(ctx:request("Test.Light", {name="missing", enabled=true}) == "Rejected")
                    assert(ctx:request("Test.Light", {name="MasterSpot", enabled=false}) == "Started")
                end,
                onExit=function(self, ctx)
                    ctx:request("Test.Light", {name="MasterSpot", enabled=true})
                end
            }
        )lua"));
        CHECK(script->PrepareEnter().empty());
        script->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(script->Diagnostic().empty() && !spot->IsEnabled());
        script->Lifecycle(ctx, rt::Phase::Exit);
        CHECK(script->Diagnostic().empty() && spot->IsEnabled() && registered.size() == initial + 1);
        auto invalid = rt::MakeLuaStateBehavior({}, "Invalid", std::make_shared<const std::string>(R"lua(
            return {onEnter=function(self,ctx)
                ctx:request("Test.Light", {name="MasterSpot", enabled="false"})
            end}
        )lua"));
        CHECK(invalid->PrepareEnter().empty());
        invalid->Lifecycle(ctx, rt::Phase::Enter);
        CHECK(!invalid->Diagnostic().empty() && spot->IsEnabled());
        CHECK(spot->GetPosition() == Vector3(2, 8, 4));
        CHECK(spot->GetDirection() == Vector3(0, -1, 0));
        body.SetVisible(false);
        CHECK(!spot->IsEnabled());
    }
    app.GetActorManager()->Finalize();
    CHECK(registered.size() == initial);

    {
        auto momotaro = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
        auto& entries = momotaro.appearance.lights;
        entries = {{.bone = "hand_R", .light = {.name = "Torch"}},
                   {.bone = "hand_R", .light = {.name = "Beam", .type = LocalLightType::Spot,
                                               .position = Vector3(0, .2f, 0), .target = Vector3::UnitZ}}};
        Character body(&app, character::MakePlayerCreateInfo(momotaro));
        auto* actor = body.GetActorHandle().Resolve();
        auto* skin = actor->GetComponent<toy::SkeletalMeshComponent>();
        auto* point = actor->GetComponent<toy::PointLightComponent>();
        auto* spot = actor->GetComponent<toy::SpotLightComponent>();
        CHECK(skin && point && spot && point != spot);
        skin->Animation()->Play(momotaro.ResolveMotions().idle);
        auto pose = [&] {
            Matrix4 joint;
            CHECK(skin->BoneWorld("hand_R", joint));
            CHECK(point->IsEnabled() && spot->IsEnabled());
            const auto origin = Vector3::Transform(entries[1].light.position, joint);
            const auto target = Vector3::Transform(entries[1].light.target, joint);
            CHECK((point->GetPosition() - joint.GetTranslation()).Length() < .0001f);
            CHECK((spot->GetPosition() - origin).Length() < .0001f);
            CHECK((spot->GetDirection() - Vector3::Normalize(target - origin)).Length() < .0001f);
            return origin;
        };
        skin->Animation()->Update(.01f);
        const auto first = pose();
        CHECK(body.SetLightEnabled("Torch", false) && !point->IsEnabled() && spot->IsEnabled());
        CHECK(body.SetLightEnabled("Torch", true));
        skin->Animation()->Update(.25f);
        CHECK((pose() - first).Length() > .00001f);
        body.SetPosition(Vector3(4, 2, 3));
        body.SetRotation(Quaternion(Vector3::UnitY, Math::ToRadians(55)));
        skin->SetLocalScale(1.5f);
        pose();

        toy::Actor preview(&app);
        auto* model = preview.CreateComponent<toy::SkeletalMeshComponent>();
        model->SetMesh(skin->GetMesh());
        model->Animation()->Play(momotaro.ResolveMotions().idle);
        model->Animation()->Update(.1f);
        character_designer::LightPanel panel;
        panel.Load(*model, entries);
        panel.Load(*model, entries);
        CHECK(registered.size() == initial + 4 && panel.Issue(entries).empty());
        DrawPreview([&] { panel.Draw(*model, entries); });
        entries[0].bone = "missing_joint";
        panel.Load(*model, entries);
        CHECK(!panel.Issue(entries).empty());
        CHECK(!preview.GetComponent<toy::PointLightComponent>()->IsEnabled());
        panel.Load(*model, {});
        CHECK(registered.size() == initial + 2);
        pose();
    }
    app.GetActorManager()->Finalize();
    CHECK(registered.size() == initial);
}

void CheckLocalLights(toy::Application& app)
{
    auto manager = app.GetRenderer()->GetLightingManager();
    const auto& lights = manager->GetPointLights();
    const auto initial = lights.size();
    {
        toy::Actor owner(&app);
        owner.SetPosition(Vector3(1, 2, 3));
        owner.SetRotation(Quaternion(Vector3::UnitY, Math::ToRadians(90)));
        owner.SetScale(2);
        LocalLightDesc d{.type = LocalLightType::Spot, .position = Vector3(0, 1, 0), .target = Vector3::Zero};
        auto* lamp = ApplyLocalLight(owner, d);
        CHECK(lamp->GetPosition() == Vector3(1, 4, 3));
        CHECK(dynamic_cast<toy::SpotLightComponent*>(lamp)->GetDirection() == Vector3(0,-1,0));
        CHECK(ApplyLocalLight(owner, d, lamp) == lamp);
        d.type = LocalLightType::Point;
        ApplyLocalLight(owner, d, lamp);
        CHECK(lights.size() == initial + 1);

        auto fx = LoadParticle(DefinitionPaths(*app.GetAssetManager()), "FireBall");
        fx.light = LocalLightDesc{};
        auto* effect = AttachParticle(owner, fx, {.offset = Vector3::UnitX});
        CHECK(effect && lights.size() == initial + 2);
        auto* light = lights.back();
        CHECK(light->IsEnabled() && light->GetPosition() == effect->GetEmitterPosition());
        effect->Pause();
        CHECK(light->IsEnabled());
        effect->Resume();
        effect->Stop();
        CHECK(light->IsEnabled());
        effect->OnUpdate(fx.desc.particle.lifetime + .1f);
        CHECK(!light->IsEnabled());
        app.GetRenderer()->WaitIdle();
        effect->Restart();
        CHECK(light->IsEnabled());
        effect->Clear();
        CHECK(!light->IsEnabled());
        app.GetRenderer()->WaitIdle();
        CHECK(AttachParticle(owner, fx, {}, effect) == effect && lights.back() == light && light->IsEnabled());
        app.GetRenderer()->WaitIdle();
        fx.light->type = LocalLightType::Spot;
        CHECK(AttachParticle(owner, fx, {}, effect) == effect && lights.size() == initial + 2);
        CHECK(dynamic_cast<toy::SpotLightComponent*>(lights.back()));
        app.GetRenderer()->WaitIdle();
        CHECK(AttachParticle(owner, fx, {.useLight = false}, effect) == effect && lights.size() == initial + 1);
        std::vector<toy::PointLightComponent*> slots;
        SyncLocalLights(owner, std::vector<LocalLightDesc>(toy::kMaxScenePointLights), slots);
        CHECK(manager->BuildLightData(Matrix4::Identity).numPointLights == toy::kMaxScenePointLights);
        SyncLocalLights(owner, {}, slots);
        CHECK(lights.size() == initial + 1);
        app.GetRenderer()->WaitIdle();
    }
    CHECK(lights.size() == initial);
    {
        ProjectileCreateInfo desc;
        desc.effect.particle = LoadParticle(DefinitionPaths(*app.GetAssetManager()), "FireBall");
        CHECK(desc.effect.particle->light.has_value());
        desc.effect.light = LocalLightDesc{.type = LocalLightType::Spot};
        TestProjectile ball(&app, desc);
        CHECK(lights.size() == initial + 1 && !lights.back()->IsEnabled());
        ball.SetVisible(true);
        CHECK(lights.back()->IsEnabled() && dynamic_cast<toy::SpotLightComponent*>(lights.back()));
        ball.SetVisible(false);
        CHECK(!lights.back()->IsEnabled());
        app.GetRenderer()->WaitIdle();
    }
    app.GetActorManager()->Finalize();
    CHECK(lights.size() == initial);
}

namespace
{
void CheckFlightEditor(toy::Application& app)
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("ProjectileEditor_" + std::to_string(SDL_GetTicksNS()));
    const auto projection = app.GetRenderer()->GetProjectionMatrix();
    const auto view = app.GetRenderer()->GetViewMatrix();
    studio::projectile_editor::Editor editor(app);
    editor.paths = game_entry::ProjectData("Game/OniTaiji");
    const auto project = root / "Game/Test";
    fs::create_directories(project / "KitGear");
    const game_entry::ProjectData paths(project);
    editor.particles = ListParticleIds(editor.paths);
    editor.Open("Game/OniTaiji/KitGear/Projectiles/Heal.json");
    CHECK(editor.draft.particle == "Heal" && editor.draft.LifeTime() == 2.f);
    editor.Start();
    CHECK(editor.effect && editor.effect->Count() == 1 && editor.effect->IsGrouped());
    const auto& glow = editor.effect->Shot(0);
    CHECK(!glow.GetActorHandle().Resolve()->GetComponent<toy::ColliderComponent>());
    CHECK((glow.GetPosition() - Vector3(0, 5, 2)).LengthSq() < .00001f);
    for (int frame = 1; frame <= 16; ++frame)
    {
        const float time = frame * .125f;
        editor.center = Vector3(time, 1, -time);
        editor.Update(.125f);
        CHECK(editor.effect && editor.diagnostic.empty());
        const float angle = Math::ToRadians(480.f * time);
        const auto offset = Vector3(2 * std::sin(angle), 5 - time * 2.5f, 2 * std::cos(angle));
        CHECK((glow.GetPosition() - editor.center - offset).LengthSq() < .00001f);
    }
    // 同じ演出を複数弾にしても、中心と高度を共有し、位相差を維持する。
    editor.draft.orbit->count = 4;
    editor.Start();
    editor.Update(.25f);
    CHECK(editor.effect->Count() == 4);
    const auto opposite = editor.effect->Shot(0).GetPosition() + editor.effect->Shot(2).GetPosition();
    CHECK((opposite - (editor.center + Vector3(0,4.375f,0))*2).LengthSq() < .00001f);
    DrawPreview([&] { editor.Draw(); });
    editor.Open("Game/OniTaiji/KitGear/Projectiles/OrbitVolley.json");
    editor.Start();
    editor.Update(.016f);
    CHECK(editor.effect->Count() == 8 && editor.Lock() && editor.diagnostic.empty());
    const auto impact = editor.draft.impact.value();
    CHECK(impact.particle == "Explosion" && impact.damage == 6 && impact.lingerSec == .6f);
    const auto position = editor.effect->Shot(0).GetPosition();
    editor.PreviewImpact(false);
    CHECK(!editor.effect && editor.lingering && editor.impactEffect);
    CHECK(editor.impactEffect->GetPosition() == position);
    editor.PreviewImpact(true);
    CHECK(editor.impactEffect && editor.lingering);
    editor.Open("Game/OniTaiji/KitGear/Projectiles/FireBall.json");
    CHECK(editor.draft.particle == "FireBall" && editor.draft.impact == impact);
    // 保存先の作品だけで粒子、テクスチャ、命中音を解決できるようにする。
    for (const auto& id : {editor.draft.particle, impact.particle})
    {
        auto particle = LoadParticle(editor.paths, id);
        SaveParticle(paths, paths.Directory(DefinitionPaths::Particles) / (id + ".json"), particle);
        fs::create_directories(paths.Resolve(particle.texture).parent_path());
        fs::copy_file(editor.paths.Resolve(particle.texture), paths.Resolve(particle.texture), fs::copy_options::skip_existing);
    }
    fs::create_directories(paths.Resolve(impact.hitSE).parent_path());
    fs::copy_file(editor.paths.Resolve(impact.hitSE), paths.Resolve(impact.hitSE));
    editor.paths = paths;
    editor.id = "Volley";
    editor.draft.orbit = OrbitDesc{8, 2, .25f, .125f, 30, 120, true};
    editor.draft.motion = {4, 0, 3};
    editor.draft.groupScript = "Release.lua";
    editor.asset.groupSource = "return {onTick=function(self,ctx) if ctx.elapsed >= .25 then return 'Release' end return 'Orbit' end}";
    editor.draft.individualScript = "Straight.lua";
    editor.asset.individualSource = "return {onTick=function(self,ctx) if ctx.elapsed < .125 then return 'Stop' end return 'Straight' end}";
    editor.Save();
    const auto file = editor.document.File();
    editor.Open(file);
    CHECK(editor.scripts.size() == 2);
    const auto source = editor.asset.individualSource;
    editor.asset.individualSource += "\n-- edited";
    // JSON の保存を失敗させ、先に更新した Lua が元に戻ることを確認する。
    const auto blocker = file.string() + ".tmp";
    std::ofstream(blocker) << "busy";
    bool rejected = false;
    try { editor.Save(); } catch (const std::runtime_error&) { rejected = true; }
    CHECK(rejected && toy::kit::runtime::ResolveProjectile(paths, file).individualSource == source);
    fs::remove(blocker);
    editor.Save();
    CHECK(toy::kit::runtime::ResolveProjectile(paths, file).individualSource == editor.asset.individualSource);
    const auto original = toy::kit::runtime::ResolveProjectile(paths, file);
    editor.id = "VolleyCopy";
    editor.beforeSave = [](const fs::path&) { throw std::runtime_error("Destination open"); };
    rejected = false;
    try { editor.Save(); } catch (const std::runtime_error&) { rejected = true; }
    CHECK(rejected && editor.document.File() == file && editor.Dirty());
    CHECK(!fs::exists(ProjectileDocument::Destination(game_entry::ProjectData(root), "VolleyCopy")));
    CHECK(!fs::exists(paths.ProjectileScript("VolleyCopyIndividual.lua")));
    editor.beforeSave = {};
    editor.asset.individualSource += "\n-- independent copy";
    editor.Save();
    CHECK(toy::kit::runtime::ResolveProjectile(paths, file) == original);
    CHECK(toy::kit::runtime::ResolveProjectile(paths, editor.document.File()) == editor.asset);
    CHECK(editor.draft.individualScript == "VolleyCopyIndividual.lua");
    CHECK(editor.draft.groupScript == "VolleyCopyGroup.lua");
    editor.Open(file);
    editor.id = "VolleyShared";
    editor.shareLua = true;
    editor.Save();
    CHECK(toy::kit::runtime::ResolveProjectile(paths, editor.document.File()) == original);
    studio::projectile_editor::Editor peer(app);
    peer.paths = paths;
    peer.Open(file);
    editor.scriptSaved = [&](const auto& name, const auto& code) { CHECK(peer.AcceptScript(name, code)); };
    editor.asset.individualSource += "\n-- shared update";
    editor.Save();
    CHECK(!peer.Dirty() && peer.asset == toy::kit::runtime::ResolveProjectile(paths, file));
    peer.asset.individualSource += "\n-- local change";
    CHECK(!peer.AcceptScript(peer.draft.individualScript, source));
    CHECK(peer.Dirty() && peer.asset.individualSource.ends_with("-- local change"));
    editor.scriptSaved = {};
    editor.Open(file);
    editor.aiming = false;
    editor.Start();
    CHECK(editor.effect->Count() == 8 && editor.effect->IsGrouped());
    DrawPreview([&] { editor.Draw(); });

    const auto flight = toy::kit::runtime::ResolveProjectile(paths, file);
    auto pattern = MakeGroupBehavior(flight);
    ProjectileGroup group(pattern);
    const auto data = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Momotaro.json");
    Character shooter(&app, character::MakePlayerCreateInfo(data));
    const auto catalog = std::make_shared<ParticleCatalog>(ReadParticleCatalog(paths));
    const auto particles = ResolveProjectileParticles(*catalog, flight.desc);
    CHECK(particles.impact && particles.impact->id == impact.particle);
    EnvironmentDesc weather;
    weather.particles = {{.type = "FireBall"}, {.type = "FireBall", .offset = Vector3::UnitY}};
    auto environment = ResolveEnvironment(*catalog, weather);
    CHECK(environment.particles.size() == 1 && environment.particles.at("FireBall").light);
    {
        auto& assets = *app.GetAssetManager();
        const DefinitionPaths originalPaths(assets);
        paths.DefinitionPaths::Mount(assets);
        struct PresetScene final : IScene
        {
            PresetScene() : IScene("PresetTest") {}
        } scene;
        const auto dir = paths.Resolve(DefinitionPaths::Scene(scene.GetSceneID()));
        const auto presets = paths.Resolve(DefinitionPaths::EnvironmentPresets(scene.GetSceneID()));
        fs::create_directories(presets);
        std::ofstream(DefinitionPaths::SceneFileIn(dir, DefinitionPaths::SceneFile::Environment)) << EnvironmentJson({});
        std::ofstream(presets / "Flame.json") << EnvironmentJson(weather);
        std::ofstream(presets / "Broken.json") << "invalid";
        scene.Init({&app});
        CHECK(scene.Particles().contains("FireBall"));
        auto& env = scene.Editing().Environment();
        env.Runtime().Settings().time.hour = 7;
        CHECK(env.Save());
        env.Runtime().Settings().time.hour = 18;
        CHECK(env.CreatePreset("Evening"));
        env.Runtime().Settings().time.hour = 19;
        CHECK(scene.ReloadDefinitions(SceneReloadScope::CurrentEnvironment));
        CHECK(env.Document().PresetID() == "Evening" && env.Runtime().Settings().time.hour == 18);
        env.Runtime().Settings().time.hour = 19;
        CHECK(env.Save());
        fs::remove_all(paths.Directory(DefinitionPaths::Particles));
        fs::remove_all(dir);
        CHECK(scene.EnsureEnvironment().SwitchPreset("Default") && env.Runtime().Settings().time.hour == 7);
        CHECK(scene.EnsureEnvironment().SwitchPreset("Evening") && env.Runtime().Settings().time.hour == 19);
        CHECK(!env.HasUnsavedChanges() && scene.EnsureEnvironment().SwitchPreset("Default"));
        const auto& sceneLights = app.GetRenderer()->GetLightingManager()->GetPointLights();
        const auto initialLights = sceneLights.size();
        auto select = scene.EnvironmentHandler();
        CHECK(select("Flame"));
        CHECK(env.Document().PresetID() == "Flame" && !env.HasUnsavedChanges());
        CHECK(sceneLights.size() == initialLights + 2);
        CHECK(!select("Broken") && !select("Unknown"));
        CHECK(env.Document().PresetID() == "Flame");
        CHECK(select("Default") && sceneLights.size() == initialLights);
        const auto defaultFile = DefinitionPaths::SceneFileIn(dir, DefinitionPaths::SceneFile::Environment);
        CHECK(fs::path(env.Document().Path()) == defaultFile);
        CHECK(!env.OpenPresetForEditing("Flame"));
        CHECK(select("Flame") && select("Default"));
        auto* first = scene.PlayParticle("FireBall", Vector3::Zero);
        auto* second = scene.PlayParticle("FireBall", Vector3::UnitY);
        CHECK(first && second && first != second);
        env.Runtime().Settings().time.hour = 9;
        CHECK(!scene.ReloadDefinitions(SceneReloadScope::CurrentEnvironment));
        CHECK(scene.ReloadDefinitions(SceneReloadScope::SpawnAssets));
        CHECK(env.HasUnsavedChanges() && env.Runtime().Settings().time.hour == 9);
        env.Reset();
        CHECK(!scene.PlayParticle("FireBall", Vector3::Zero));
        CHECK(!scene.Particles().contains("FireBall"));
        // 再生済みの 2 個は維持し、更新後のプリセットは古い光源を追加しない。
        CHECK(sceneLights.size() == initialLights + 2);
        CHECK(select("Flame"));
        CHECK(sceneLights.size() == initialLights + 2);
        CHECK(select("Default"));
        scene.Unload();
        originalPaths.Mount(assets);
    }
    const auto& lights = app.GetRenderer()->GetLightingManager()->GetPointLights();
    const auto before = lights.size();
    {
        EnvironmentRuntime runtime(app);
        runtime.SetSettings(std::move(environment));
        CHECK(lights.size() == before + 2);
        runtime.RestartParticles();
        CHECK(lights.size() == before + 2);
        app.GetRenderer()->WaitIdle();
    }
    CHECK(lights.size() == before);
    const auto info = ProjectileShot::MakeCreateInfo(particles, flight.desc, shooter, {});
    CHECK(info.colliderFlags == (toy::C_PLAYER_TEAM | toy::C_HITBOX));
    {
        const auto orc = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
        Character enemy(&app, character::MakeEnemyCreateInfo(orc, character::EnemyTargeting::Fixed));
        const auto hostile = ProjectileShot::MakeCreateInfo(particles, flight.desc, enemy, {});
        CHECK(hostile.colliderFlags == (toy::C_ENEMY_TEAM | toy::C_HITBOX));
        toy::Actor actor(&app);
        auto* part = actor.CreateComponent<toy::ColliderComponent>();
        ProjectileShots<> shots;
        int hits{};
        auto& shot = shots.Spawn([&] { ++hits; }, &app, Vector3::Zero, Vector3::UnitZ, nullptr, enemy, flight, hostile);
        part->SetFlags(toy::C_ENEMY_TEAM | toy::C_HURTBOX);
        shot.Body().OnCollision().Emit({part});
        CHECK(!shot.Body().HasHit());
        part->SetFlags(toy::C_PLAYER_TEAM | toy::C_HURTBOX);
        shot.Body().OnCollision().Emit({part});
        shots.Update(.01f, nullptr);
        CHECK(hits == 1 && !shots.Empty());
        app.GetActorManager()->Update(.4f, false);
        shots.Update(1.f, nullptr);
        CHECK(hits == 1 && shots.Empty());
    }
    CHECK(info.effect.particle && info.effect.particle->id == flight.desc.particle);
    CHECK(info.lifeTime == flight.desc.LifeTime() && info.colliderHalfSize == .5f);
    CHECK(info.hitParameters.GetInt("damage") == 6 && info.knockback == shooter.GetAttackKnockback());
    auto custom = flight.desc;
    custom.impact->inheritKnockback = false;
    custom.impact->colliderHalfSize = .75f;
    const auto changed = ProjectileShot::MakeCreateInfo(particles, custom, shooter, {{"damage", 12}});
    CHECK(!changed.knockback.enabled && changed.colliderHalfSize == .75f && changed.hitParameters.GetInt("damage") == 12);
    for (bool hurtbox : {false, true})
    {
        toy::Actor other(&app);
        auto* collider = other.CreateComponent<toy::ColliderComponent>();
        collider->SetFlags(hurtbox ? toy::C_ENEMY_TEAM | toy::C_HURTBOX : toy::C_WALL);
        ProjectileShot shot(&app, Vector3::Zero, Vector3::UnitZ, nullptr, shooter, flight, info);
        shot.Body().OnCollision().Emit({collider});
        CHECK(shot.Update(.01f, nullptr) == hurtbox);
        CHECK(shot.ImpactEffect() && !shot.IsFinished());
        const auto* explosion = shot.ImpactEffect();
        shot.Body().OnCollision().Emit({collider});
        CHECK(!shot.Update(.1f, nullptr) && shot.ImpactEffect() == explosion);
        app.GetActorManager()->Update(.4f, false);
        shot.Update(.3f, nullptr);
        CHECK(!shot.ImpactEffect() && !shot.IsFinished());
        shot.Update(.21f, nullptr);
        CHECK(shot.IsFinished());
    }
    std::vector<std::unique_ptr<ProjectileShot>> volley;
    for (int i = 0; i < pattern.Count(); ++i)
    {
        auto& ball = volley.emplace_back(std::make_unique<ProjectileShot>(&app, pattern.Slot(i).offset,
            Vector3::UnitZ, nullptr, shooter, flight, info));
        group.Attach(i, ball->Body());
    }
    for (int frame = 0; frame < 11; ++frame)
    {
        editor.Update(.125f);
        group.Update(.125f, Vector3::Zero);
        for (size_t i = 0; i < volley.size(); ++i)
        {
            volley[i]->Update(.125f, nullptr);
            CHECK(volley[i]->Body().GetPosition() == editor.effect->Shot(i).GetPosition());
        }
    }
    CHECK(group.Empty() && !editor.effect->IsGrouped());
    CHECK(editor.trails[0][2] == editor.trails[0][3]);
    CHECK(editor.trails[0].back().LengthSq() > 9);
    app.GetRenderer()->WaitIdle();
    app.GetCameraManager()->SetManualView(view);
    app.GetRenderer()->SetProjectionMatrix(projection);
    fs::remove_all(root);
}
}

void CheckProjectile(toy::Application& app)
{
    CheckFlightEditor(app);
    ProjectileCreateInfo desc;
    desc.colliderHalfSize = .5f;
    desc.colliderFlags = toy::C_PLAYER_TEAM | toy::C_HITBOX;
    desc.lifeTime = 1.f;
    toy::Actor wall(&app);
    auto* obstacle = wall.CreateComponent<toy::ColliderComponent>();
    obstacle->SetFlags(toy::C_WALL);

    {
        auto& terrain = app.GetPhysWorld()->Terrain();
        CHECK(terrain.PolygonCount() == 0);
        terrain.SetPolygons({{Vector3(-1, -1, 1), Vector3(1, -1, 1), Vector3(0, 1, 1.05f)}});
        TestProjectile crossing(&app, desc);
        crossing.StartMotion(Vector3::UnitZ, {.speed = 20});
        crossing.UpdateMotion(.1f);
        CHECK(crossing.HasHit() && !crossing.HasHitHurtbox());
        CHECK(std::abs(crossing.GetPosition().z - 1.025f) < .001f);
        terrain.SetPolygons({});
    }
    TestProjectile ball(&app, desc);
    auto* collider = ball.GetActor()->GetComponent<toy::ColliderComponent>();
    CHECK(!ball.GetActor()->GetComponent<toy::AgentMoveComponent>());
    ball.StartMotion(Vector3::UnitZ, {.speed = 4, .chargeSec = .5f});
    auto* move = ball.GetActor()->GetComponent<toy::AgentMoveComponent>();
    CHECK(move);
    ball.StartMotion(Vector3::UnitZ, {.speed = 4, .chargeSec = .5f});
    CHECK(ball.GetActor()->GetAllComponents<toy::AgentMoveComponent>().size() == 1);
    ball.UpdateMotion(.25f);
    ball.OnUpdate(.25f);
    ball.OnCollision().Emit({obstacle});
    CHECK(!ball.HasHit() && !collider->GetEnabled() && ball.GetPosition() == Vector3::Zero);
    ball.UpdateMotion(.25f);
    ball.OnUpdate(.25f);
    CHECK(collider->GetEnabled() && ball.GetPosition() == Vector3::Zero);
    move->SetIsMovable(false);
    ball.UpdateMotion(.25f);
    CHECK(ball.GetPosition() == Vector3::Zero);
    move->SetIsMovable(true);
    ball.UpdateMotion(.25f);
    CHECK(ball.GetPosition() == Vector3::UnitZ);

    ball.OnCollision().Emit({obstacle});
    ball.UpdateMotion(.25f);
    CHECK(ball.HasHit() && !ball.HasHitCharacter() && !collider->GetEnabled());
    CHECK(ball.GetPosition() == Vector3::UnitZ);

    desc.hitParameters = {{"damage", 7}, {"fire", 2}};
    const auto orc = character::ReadCharacter("Game/OniTaiji/KitGear/Characters/Orc.json");
    const auto status = runtime::CharacterResolver::ForProject(game_entry::ProjectData("Game/OniTaiji"), orc).registry.status;
    // Actor の生成順だけを変える。複数接触では必ず最初の接触先だけが被弾する。
    for (int count : {1, 2})
    for (int shotIndex = 0; shotIndex <= count; ++shotIndex)
    {
        int received = 0;
        EventBus bus;
        Character shooter(&app, character::MakeNPCCreateInfo(orc));
        std::vector<Event> hits;
        auto slot = bus.ConnectSlot("Attack.Hit", [&](const Event& event) { hits.push_back(event); });
        std::unique_ptr<TestProjectile> shot;
        std::vector<std::unique_ptr<Character>> targets;
        for (int i = 0; i <= count; ++i)
        {
            if (i == shotIndex)
            {
                shot = std::make_unique<TestProjectile>(&app, desc);
                continue;
            }
            auto& target = *targets.emplace_back(std::make_unique<Character>(
                &app, character::MakeEnemyCreateInfo(orc, character::EnemyTargeting::Fixed)));
            target.BindStatus(status);
            target.OnDamaged().Connect([&bus, &target](const DamageEvent& hit) {
                toy::kit::detail::EmitDamageEvents(bus, target, "Enemy", hit);
            });
            target.OnAttackReceived().Connect([&](const AttackReceivedEvent& e) {
                CHECK(e.parameters == desc.hitParameters);
                ++received;
            });
            target.SetHitReceiver([](Character& body, const toy::IntParameters& hit) {
                body.SetInt("hp", body.GetStatus()->hp - hit.GetInt("damage").value() - hit.GetInt("fire").value());
            });
        }
        shot->SetShooter(shooter);
        shot->StartMotion(Vector3::UnitX, {.speed = 1});
        app.GetActorManager()->Update(.016f, false);
        auto* projectile = shot->GetActor()->GetComponent<toy::ColliderComponent>();
        CHECK(projectile->GetEnabled());
        // 物理判定と同じく双方に記録し、後から生成した敵を先に接触させる。
        for (auto it = targets.rbegin(); it != targets.rend(); ++it)
        {
            auto* hurt = (*it)->Hurtboxes().front();
            CHECK(hurt != (*it)->GetBodyCollider() && hurt->IsTrigger());
            projectile->Collided(hurt);
            hurt->Collided(projectile);
        }
        app.GetActorManager()->Update(.016f, false);
        CHECK(shot->HasHitCharacter() && !projectile->GetEnabled());
        app.GetActorManager()->Update(.016f, false);
        CHECK(received == 1 && hits.empty());
        bus.Dispatch();
        CHECK(hits.size() == 1 && hits.front().source.instanceId == shooter.GetTargetHandle().InstanceId());
        CHECK(hits.front().source.definitionId == orc.id && std::get<int64_t>(hits.front().payload.at("amount")) == 9);
        CHECK(std::get<std::string>(hits.front().payload.at("victimInstanceId")) ==
              std::to_string(targets.back()->GetTargetHandle().InstanceId()));
        for (const auto& target : targets)
        {
            const int damage = target == targets.back() ? 9 : 0;
            CHECK(target->GetStatus()->hp == orc.parameters.GetInt("maxHp").value() - damage);
        }
    }

    // 同一バッチの複数命中と致死打。失効した発射者と直接ダメージには攻撃成功を付けない。
    {
        EventBus bus;
        std::vector<std::string> delivered;
        std::vector<Connection> connections;
        for (const auto name : {"Character.Damaged", "Character.Died", "Attack.Hit"})
            connections.push_back(bus.ConnectSlot(name, [&](const Event& e) { delivered.push_back(e.name); }));
        Character victim(&app, character::MakeEnemyCreateInfo(orc, character::EnemyTargeting::Fixed));
        victim.BindStatus(status);
        auto shooter = std::make_unique<Character>(&app, character::MakeNPCCreateInfo(orc));
        const auto owner = shooter->GetTargetHandle();
        auto damage = [&] {
            toy::kit::detail::EmitDamageEvents(bus, victim, "Enemy", {1, victim.GetStatus()->hp, {}, owner});
        };
        damage();
        victim.SetInt("hp", 0);
        damage();
        shooter.reset();
        damage();
        bus.Dispatch();
        CHECK((delivered == std::vector<std::string>{"Character.Damaged", "Attack.Hit",
            "Character.Damaged", "Character.Died", "Attack.Hit", "Character.Damaged", "Character.Died"}));
    }

    // Character と通常の Prefab が重なった場合も、型に関係なく接触順で決める。
    for (bool objectFirst : {true, false})
    {
        Character enemyBody(&app, character::MakeEnemyCreateInfo(orc, character::EnemyTargeting::Fixed));
        TestProjectile shot(&app, desc);
        tests::Body object(app);
        auto* box = object.AddTarget(0, 0);
        auto* enemyBox = enemyBody.Hurtboxes().front();
        auto* attack = shot.GetActor()->GetComponent<toy::ColliderComponent>();
        int enemyHits = 0;
        enemyBody.OnAttackReceived().Connect([&](const auto&) { ++enemyHits; });
        app.GetActorManager()->Update(.016f, false);
        for (auto* target : {objectFirst ? box : enemyBox, objectFirst ? enemyBox : box})
        {
            attack->Collided(target);
            target->Collided(attack);
        }
        app.GetActorManager()->Update(.016f, false);
        CHECK(shot.HasHitHurtbox());
        CHECK(enemyHits == (objectFirst ? 0 : 1));
        CHECK(object.hits.size() == (objectFirst ? 1u : 0u));
    }

    toy::Actor enemy(&app);
    auto* hurt = enemy.CreateComponent<toy::ColliderComponent>();
    hurt->SetFlags(toy::C_ENEMY_TEAM | toy::C_HURTBOX);
    TestProjectile hit(&app, desc);
    hit.OnUpdate(.1f);
    hit.OnCollision().Emit({hurt});
    CHECK(hit.HasHitCharacter() && !hit.GetActor()->GetComponent<toy::ColliderComponent>()->GetEnabled());

    // グループの欠員、命中と離脱の競合、接線方向への引き継ぎを実アクターで確認する。
    for (bool lua : {false, true})
    {
        const OrbitDesc orbit{8, 2.f, 1.f, .125f};
        int ticks = 0;
        ProjectileBehavior controller = lua
            ? LuaProjectileBehavior("return {onTick=function(self,ctx) if ctx.elapsed >= 1 then return 'Release' end return 'Orbit' end}")
            : ProjectileBehavior([](const FlightContext& ctx) { return ctx.elapsed >= 1 ? "Release" : "Orbit"; });
        ProjectileGroup group(GroupBehavior(orbit, 4, [&](const FlightContext& ctx) {
            ++ticks;
            return controller(ctx);
        }));
        std::vector<std::unique_ptr<TestProjectile>> shots;
        desc.lifeTime = 3;
        for (int i = 0; i < 8; ++i)
        {
            auto& shot = shots.emplace_back(std::make_unique<TestProjectile>(&app, desc));
            shot->StartMotion(Vector3::UnitZ, {.speed = 4});
            group.Attach(i, *shot);
        }
        shots[3].reset();
        auto step = [&] {
            group.Update(.125f, Vector3::Zero);
            for (auto& shot : shots)
            {
                if (!shot) continue;
                shot->UpdateMotion(.125f);
                shot->OnUpdate(.125f);
            }
        };
        for (int i = 0; i < 7; ++i) step();
        shots[1]->OnCollision().Emit({hurt});
        const auto impact = shots[1]->GetPosition();
        step();
        const auto last = shots[0]->GetPosition();
        CHECK(ticks == 8 && !group.Empty() && std::abs(last.LengthSq() - 4.f) < .0001f);
        CHECK((shots[4]->GetPosition() + last).LengthSq() < .0001f);
        step();
        const auto delta = shots[0]->GetPosition() - last;
        CHECK(std::abs(delta.LengthSq() - .25f) < .0001f && std::abs(Vector3::Dot(delta, last)) < .0001f);
        CHECK(shots[1]->HasHit() && shots[1]->GetPosition() == impact);
        for (int i = 0; i < 6; ++i) step();
        CHECK(group.Empty() && ticks == 8 && shots[0]->GetElapsed() == 1.875f);
    }
    desc.lifeTime = 1;
    TestProjectile orphan(&app, desc);
    orphan.StartMotion(Vector3::UnitX, {.speed = 4}, nullptr, [](const FlightContext&) { return "Stop"; });
    {
        ProjectileGroup group(GroupBehavior({}, 4));
        group.Attach(0, orphan);
    }
    orphan.UpdateMotion(.25f);
    CHECK(orphan.GetPosition() == Vector3::UnitZ);

    TestProjectile expired(&app, desc);
    expired.StartMotion(Vector3::UnitX, {.speed = 1});
    expired.OnUpdate(1.f);
    expired.UpdateMotion(.1f);
    CHECK(!expired.GetActor()->GetComponent<toy::ColliderComponent>()->GetEnabled());
    expired.OnCollision().Emit({hurt});
    CHECK(expired.IsExpired() && !expired.HasHit() && expired.GetPosition() == Vector3::Zero);
}
}
