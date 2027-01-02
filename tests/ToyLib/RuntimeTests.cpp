#include "Environment/WeatherTransition.h"
#include "Camera/CameraFloorComponent.h"
#include "Environment/TimeOfDaySystem.h"
#include "../../ToyLib/src/Graphics/Effect/ParticleCPU.h"
#include "TestSupport.h"
#include <SDL3/SDL_log.h>
#include <vector>
#include "ToyLib.h"
#include "Render/VK/VKRenderer.h"
#include "Physics/BoundingVolumeComponent.h"
#include <cmath>
#include "Input/Shortcuts.h"
#include <optional>
#include "Utils/JsonHelper.h"
#include <fstream>

namespace tests {
namespace {

void LogLevels()
{
    using Entry = std::pair<SDL_LogPriority, std::string>;
    std::vector<Entry> messages;
    SDL_LogOutputFunction previous;
    void* userdata;
    SDL_GetLogOutputFunction(&previous, &userdata);
    const auto priority = SDL_GetLogPriority(SDL_LOG_CATEGORY_APPLICATION);
    SDL_SetLogOutputFunction([](void* data, int category, SDL_LogPriority level, const char* text) {
        if (category == SDL_LOG_CATEGORY_APPLICATION)
        {
            static_cast<std::vector<Entry>*>(data)->emplace_back(level, text);
        }
    }, &messages);
    toy::SetLogLevel(toy::LogLevel::Debug);
    toy::LogDebug("frame %d", 42);
    toy::Log("load %s", "100%");
    toy::SetLogLevel(toy::LogLevel::Warn);
    toy::LogDebug("hidden");
    toy::Log("hidden");
    toy::LogWarn("fallback");
    toy::LogError("failed");
    toy::LogAt(toy::LogLevel::Warn, "validation %d", 7);
    SDL_SetLogOutputFunction(previous, userdata);
    SDL_SetLogPriority(SDL_LOG_CATEGORY_APPLICATION, priority);
    const std::vector<Entry> expected{
        {SDL_LOG_PRIORITY_DEBUG, "frame 42"}, {SDL_LOG_PRIORITY_INFO, "load 100%"},
        {SDL_LOG_PRIORITY_WARN, "fallback"}, {SDL_LOG_PRIORITY_ERROR, "failed"},
        {SDL_LOG_PRIORITY_WARN, "validation 7"}};
    CHECK(messages == expected);
}

void TweenTiming()
{
    using toy::Ease;
    using toy::Tween;
    CHECK(toy::ApplyEase(Ease::SmoothStep, -1.f) == 0.f);
    CHECK(toy::ApplyEase(Ease::SmoothStep, 2.f) == 1.f);
    Tween instant(0.f);
    CHECK(instant.IsFinished() && instant.GetProgress() == 1.f && instant.GetValue() == 1.f);
    instant.Retarget(-2.f, -1.f);
    CHECK(instant.IsFinished() && instant.GetValue() == -2.f);

    Tween linear(2.f);
    linear.Update(.5f);
    linear.Update(-1.f);
    CHECK(linear.GetValue() == .25f && !linear.IsFinished());
    linear.Update(3.f);
    linear.Update(1.f);
    CHECK(linear.IsFinished() && linear.GetValue() == 1.f);
    Tween back(1.f, Ease::OutBack);
    back.Update(.75f);
    CHECK(back.GetProgress() == .75f && back.GetValue() > 1.f);

    // 師匠との会話を途中で閉じても、カメラと向きはそれぞれの現在値から同時に戻る。
    Tween camera(.6f, Ease::SmoothStep), facing(.3f, Ease::SmoothStep);
    camera.Update(.15f);
    facing.Update(.15f);
    CHECK(camera.GetValue() == .15625f && facing.GetValue() == .5f);
    const float seconds = .6f * std::sqrt(camera.GetValue());
    camera.Retarget(0.f, seconds);
    facing.Retarget(0.f, seconds);
    CHECK(camera.GetValue() == .15625f && facing.GetValue() == .5f);
    camera.Update(seconds * .5f);
    facing.Update(seconds * .5f);
    CHECK(camera.GetValue() == .078125f && facing.GetValue() == .25f);
    camera.Update(seconds * .5f);
    facing.Update(seconds * .5f);
    CHECK(camera.IsFinished() && facing.IsFinished());
    CHECK(camera.GetValue() == 0.f && facing.GetValue() == 0.f);
}

void QuitShortcut()
{
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_Q;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_LCTRL;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_LSHIFT;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_LCTRL | SDL_KMOD_RSHIFT;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_RCTRL | SDL_KMOD_LSHIFT;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_CTRL | SDL_KMOD_RSHIFT;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_RCTRL | SDL_KMOD_SHIFT;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_RCTRL | SDL_KMOD_RSHIFT;
    CHECK(toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_RCTRL | SDL_KMOD_RSHIFT | SDL_KMOD_CAPS;
    CHECK(toy::IsQuitShortcut(event));
    event.key.repeat = true;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.repeat = false;
    event.type = SDL_EVENT_KEY_UP;
    CHECK(!toy::IsQuitShortcut(event));
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.mod = SDL_KMOD_RCTRL | SDL_KMOD_RSHIFT | SDL_KMOD_RALT;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_RCTRL | SDL_KMOD_RSHIFT | SDL_KMOD_LGUI;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_LGUI | SDL_KMOD_LSHIFT;
    CHECK(!toy::IsQuitShortcut(event));
    event.key.mod = SDL_KMOD_LGUI;
#if defined(__APPLE__)
    CHECK(toy::IsQuitShortcut(event));
#else
    CHECK(!toy::IsQuitShortcut(event));
#endif
    event.key.key = SDLK_ESCAPE;
    event.key.mod = SDL_KMOD_NONE;
    CHECK(!toy::IsQuitShortcut(event));
}

void DeveloperModeSettings()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("DeveloperMode_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(dir);
    const auto defaults = (dir / "defaults.json").string();
    const auto user = (dir / "user.json").string();
    std::ofstream(defaults) << R"({"developerMode":{"enabled":true,"editorWindow":false}})";
    std::ofstream(user) << R"({"developerMode":{"enabled":false,"editorWindow":true}})";
    nlohmann::json data;
    CHECK(JsonHelper::LoadWithUserOverride(defaults, user, data));
    CHECK(!data.contains("debug"));
    CHECK(data["developerMode"]["enabled"] == false);
    CHECK(data["developerMode"]["editorWindow"] == true);
    toy::Application app;
    const auto buttons = (dir / "buttons.json").string();
    std::ofstream(buttons) << R"({"buttons":{"South":{"keyboard":["C","Z"],"gamepad":["East"]},"East":{"keyboard":["X"]}}})";
    auto* input = app.GetInputSystem();
    CHECK(input->LoadButtonConfig(buttons, (dir / "custom.json").string()));
    CHECK(input->ButtonLabel(toy::Button::South) == "C");
    CHECK(input->ButtonLabel(toy::Button::East) == "X");
    CHECK(input->ButtonLabel(toy::Button::North).empty());
    app.SetDeveloperMode(true);
    CHECK(app.IsDeveloperMode());
    app.SetDeveloperMode(false);
    CHECK(!app.IsDeveloperMode() && !app.UsesEditorWindow());
    fs::remove_all(dir);
}

void ActorHandleLifetime()
{
    toy::ActorHandle handle;
    CHECK(!handle.Resolve());
    {
        toy::Application app;
        std::optional<toy::Actor> slot;
        auto& first = slot.emplace(&app);
        handle = first.GetHandle();
        first.SetState(toy::Actor::State::Paused);
        CHECK(handle.Resolve() == &first);
        slot.reset();
        slot.emplace(&app);
        CHECK(!handle.Resolve()); // 同じ記憶域の別個体を指さない
        handle = app.GetActorManager()->Create<toy::Actor>()->GetHandle();
        CHECK(handle.Resolve());
    }
    CHECK(!handle.Resolve());
}

void ActorFrameOrder()
{
    struct Probe : toy::Actor
    {
        using Actor::Actor;
        int inputs = 0;
        int updates = 0;
        void OnInput(const toy::InputState&) override { ++inputs; }
        void OnUpdate(float) override { ++updates; }
    };
    struct Parent : toy::Actor
    {
        using Actor::Actor;
        Probe* fromInput = nullptr;
        Probe* fromUpdate = nullptr;
        void OnInput(const toy::InputState&) override
        {
            if (!fromInput)
            {
                fromInput = GetApp()->GetActorManager()->Create<Probe>();
            }
        }
        void OnUpdate(float) override
        {
            if (!fromUpdate)
            {
                fromUpdate = GetApp()->GetActorManager()->Create<Probe>();
            }
        }
    };
    toy::Application app;
    auto* manager = app.GetActorManager();
    auto* parent = manager->Create<Parent>();
    auto* observer = manager->Create<Probe>();
    observer->SetAlwaysReceiveInput(true);
    observer->SetUpdateWhilePaused(true);
    const toy::InputState input{};
    manager->ProcessInput(input, true);
    CHECK(!parent->fromInput && observer->inputs == 1);
    manager->ProcessInput(input, false);
    CHECK(parent->fromInput && parent->fromInput->inputs == 0 && observer->inputs == 2);
    manager->Update(0.1f, false);
    CHECK(parent->fromInput->updates == 1);
    CHECK(parent->fromUpdate && parent->fromUpdate->updates == 0 && manager->GetCount() == 3);
    manager->Finalize();
    CHECK(manager->GetCount() == 4);
    parent->fromInput->SetEnvironmentEffect(true);
    manager->Update(0.1f, true);
    CHECK(observer->updates == 2 && parent->fromInput->updates == 1);
    manager->Finalize();
    manager->Update(0.1f, false);
    CHECK(parent->fromUpdate->updates == 1);
    manager->Update(0.1f, true, 0.1f);
    CHECK(parent->fromInput->updates == 3 && parent->fromUpdate->updates == 1);
    CHECK(observer->updates == 4);
    const auto handle = observer->GetHandle();
    manager->Destroy(observer);
    CHECK(!handle.Resolve() && manager->GetCount() == 4);
    manager->Finalize();
    CHECK(!handle.Resolve() && manager->GetCount() == 3);
}

void CameraTransitionPath()
{
    auto eyeAt = [](Matrix4 view) {
        view.Invert();
        return view.GetTranslation();
    };
    auto same = [](const Matrix4& a, const Matrix4& b, float tolerance) {
        for (int row = 0; row < 4; ++row)
        {
            for (int col = 0; col < 4; ++col)
            {
                CHECK(std::abs(a.mat[row][col] - b.mat[row][col]) <= tolerance);
            }
        }
    };
    const auto start = Matrix4::CreateLookAt(Vector3(0, 0, -8), Vector3::Zero, Vector3::UnitY);
    const Vector3 eye(4, 2, 0);
    const toy::CameraTransition path(start, eye, Vector3::Zero);
    same(path.ViewAt(-1.f), start, 0.f);
    same(path.ViewAt(0.f), start, 0.f);
    same(path.ViewAt(1.f), Matrix4::CreateLookAt(eye, Vector3::Zero, Vector3::UnitY), .00001f);
    same(path.ViewAt(2.f), path.ViewAt(1.f), 0.f);
    const auto middle = eyeAt(path.ViewAt(.5f));
    const float diagonal = 6.f / std::sqrt(2.f);
    CHECK((middle - Vector3(diagonal, 1, -diagonal)).Length() < .0001f);

    // ±180 度をまたぐ場合、背後を大回りせず -Z 側を通る。
    const auto nearPi = Matrix4::CreateLookAt(Vector3(.1f, 0, -5), Vector3::Zero, Vector3::UnitY);
    const toy::CameraTransition across(nearPi, Vector3(-.1f, 0, -5), Vector3::Zero);
    CHECK(eyeAt(across.ViewAt(.5f)).z < -4.99f);

    // 鉛直方向を含む経路で、ビューの各軸が正規直交していることを確認する。
    const auto above = Matrix4::CreateLookAt(Vector3(0, 5, 0), Vector3::Zero, Vector3::UnitZ);
    for (float x : {0.f, .0000001f, .001f})
    {
        const toy::CameraTransition vertical(above, Vector3(x, -5, 0), Vector3::Zero);
        for (float t : {0.f, .25f, .5f, .75f, 1.f})
        {
            auto view = vertical.ViewAt(t);
            auto world = view;
            world.Invert();
            same(view * world, Matrix4::Identity, .0001f);
            CHECK(std::abs(Vector3::Dot(world.GetXAxis(), world.GetZAxis())) < .0001f);
        }
    }
}

void CameraOutput()
{
    toy::VKRenderer renderer;
    toy::Application app;
    auto& manager = *app.GetCameraManager();
    manager.BindOutput(&renderer);
    toy::Actor actor(&app);
    auto* fixed = actor.CreateComponent<toy::FixedCameraComponent>();
    const Vector3 eye(0, 8, 0);
    fixed->LookAt(eye, Vector3::Zero);
    CHECK(manager.Activate(fixed->Handle()));
    fixed->OnUpdate(0.f);
    CHECK((renderer.GetCameraPosition() - eye).Length() < .0001f);
    const auto view = renderer.GetViewMatrix();
    fixed->LookAt(eye, eye);
    fixed->OnUpdate(0.f);
    CHECK((renderer.GetCameraPosition() - eye).Length() < .0001f);
    const auto id = manager.BeginTemporaryView(Vector3::UnitX, Vector3::Zero, 0.f);
    CHECK(id && !manager.SetManualView(view));
    fixed->UpdateCamera(0.f);
    CHECK((renderer.GetCameraPosition() - Vector3::UnitX).Length() < .0001f);
    CHECK(manager.CancelTemporaryView(id));
    CHECK(manager.SetManualView(view));
    CHECK((renderer.GetInvViewMatrix().GetTranslation() - eye).Length() < .0001f);
}

// 一時的に描画視点を変更した後、通常のカメラが使う状態に戻ることを検証する。
void TemporaryCameraView()
{
    struct Camera : toy::CameraComponent
    {
        using CameraComponent::CameraComponent;
        int updates = 0, activations = 0;
        void UpdateCamera(float) override { ++updates; }
        Vector3 previousEye, previousTarget;
        void OnActivated(const Vector3& eye, const Vector3& target) override
        {
            ++activations;
            previousEye = eye;
            previousTarget = target;
        }
        void Seed() { mCameraPosition = Vector3::UnitX; mCameraTarget = Vector3::UnitY; }
    };
    using State = toy::CameraManager::ViewState;
    toy::Application app;
    toy::VKRenderer renderer;
    auto& manager = *app.GetCameraManager();
    const auto start = Matrix4::CreateLookAt(Vector3(0, 1, -8), Vector3::Zero, Vector3::UnitY);
    app.GetCameraManager()->BindOutput(&renderer);
    app.GetCameraManager()->SetManualView(start);
    auto restored = [&] {
        const auto view = renderer.GetViewMatrix();
        for (int i = 0; i < 4; ++i)
        {
            for (int j = 0; j < 4; ++j)
            {
                CHECK(view.mat[i][j] == start.mat[i][j]);
            }
        }
    };
    auto begin = [&](float seconds) {
        return manager.BeginTemporaryView(Vector3(4, 2, 0), Vector3::Zero, seconds);
    };
    toy::CameraManager::ViewID last;
    toy::CameraHandle stale;
    {
        toy::Actor actor(&app);
        auto* camera = actor.CreateComponent<Camera>();
        auto* other = actor.CreateComponent<Camera>();
        stale = camera->Handle();
        CHECK(manager.CameraCount() == 2);
        manager.Activate(other->Handle());
        other->Seed();
        manager.Activate(camera->Handle());
        manager.Activate(camera->Handle());
        CHECK(camera->previousEye == Vector3::UnitX && camera->previousTarget == Vector3::UnitY);
        CHECK(!other->GetIsEnabled() && camera->GetIsEnabled());
        camera->SetIsEnabled(false);
        camera->OnUpdate(.1f);
        CHECK(camera->updates == 0);
        camera->SetIsEnabled(true);
        const auto id = begin(1.f);
        CHECK(id && !begin(1.f));
        camera->OnUpdate(.1f);
        CHECK(camera->updates == 0 && manager.GetActiveCamera() == camera);
        CHECK(manager.UpdateTemporaryView(id, .5f) == State::Moving);
        CHECK(manager.TemporaryViewWeight(id) == .5f);
        CHECK(manager.ReturnTemporaryView(id, .5f));
        CHECK(!manager.ReturnTemporaryView(id, .5f));
        CHECK(manager.UpdateTemporaryView(id, .25f) == State::Returning);
        CHECK(manager.TemporaryViewWeight(id) == .25f);
        CHECK(manager.UpdateTemporaryView(id, .25f) == State::Restored);
        CHECK(manager.UpdateTemporaryView(id, 1.f) == State::Inactive);
        restored();
        camera->OnUpdate(.1f);
        CHECK(camera->updates == 1 && camera->activations == 1);

        const auto second = begin(0.f);
        CHECK(second && second != id && !manager.CancelTemporaryView(id));
        CHECK(manager.UpdateTemporaryView(second, 0.f) == State::Holding);
        CHECK((renderer.GetCameraPosition() - Vector3(4, 2, 0)).Length() < .0001f);
        CHECK(manager.ReturnTemporaryView(second, 1.f));
        CHECK(manager.CancelTemporaryView(second));
        CHECK(manager.UpdateTemporaryView(second, 2.f) == State::Inactive);
        restored();
        const auto cut = begin(1.f);
        const Vector3 eye(2, 3, -2);
        CHECK(!manager.RetargetTemporaryView(second, eye, Vector3::Zero, 0.f));
        CHECK(manager.RetargetTemporaryView(cut, eye, Vector3::Zero, 0.f));
        CHECK((renderer.GetCameraPosition() - eye).Length() < .0001f);
        CHECK(manager.RetargetTemporaryView(cut, Vector3(4, 1, 2), Vector3::Zero, 1.f));
        CHECK(manager.UpdateTemporaryView(cut, .5f) == State::Moving);
        const auto midway = renderer.GetCameraPosition();
        CHECK((midway - eye).Length() > .1f);
        CHECK(manager.ReturnTemporaryView(cut, .5f));
        CHECK(!manager.RetargetTemporaryView(cut, eye, Vector3::Zero, 0.f));
        CHECK(manager.UpdateTemporaryView(cut, 0.f) == State::Returning);
        CHECK((renderer.GetCameraPosition() - midway).Length() < .0001f);
        CHECK(manager.UpdateTemporaryView(cut, .5f) == State::Restored);
        restored();
        const auto follow = begin(1.f);
        CHECK(!manager.FollowTemporaryView(cut, eye, Vector3::Zero));
        CHECK(manager.UpdateTemporaryView(follow, .5f) == State::Moving);
        const auto beforeFollow = renderer.GetCameraPosition();
        CHECK(manager.FollowTemporaryView(follow, eye, Vector3::Zero));
        CHECK((renderer.GetCameraPosition() - beforeFollow).Length() > .01f);
        CHECK(std::abs(manager.TemporaryViewWeight(follow) - .5f) < .0001f);
        CHECK(manager.UpdateTemporaryView(follow, .5f) == State::Holding);
        CHECK((renderer.GetCameraPosition() - eye).Length() < .0001f);
        CHECK(manager.FollowTemporaryView(follow, eye + Vector3::UnitX, Vector3::Zero));
        CHECK((renderer.GetCameraPosition() - eye - Vector3::UnitX).Length() < .0001f);
        CHECK(manager.ReturnTemporaryView(follow, .5f));
        CHECK(!manager.FollowTemporaryView(follow, eye, Vector3::Zero));
        CHECK(manager.UpdateTemporaryView(follow, .5f) == State::Restored);
        restored();
        const auto hold = begin(1.f);
        CHECK(manager.UpdateTemporaryView(hold, .4f) == State::Moving);
        const auto held = renderer.GetCameraPosition();
        CHECK(!manager.ReleaseTemporaryView(cut) && manager.HasTemporaryView());
        CHECK(manager.ReleaseTemporaryView(hold) && !manager.HasTemporaryView());
        CHECK((renderer.GetCameraPosition() - held).Length() < .0001f);
        CHECK(manager.SetManualView(start));
        last = begin(.5f);
    }
    CHECK(!manager.GetActiveCamera());
    CHECK(!manager.Resolve(stale) && !manager.Activate(stale) && manager.CameraCount() == 0);
    CHECK(manager.UpdateTemporaryView(last, 1.f) == State::Holding);
    CHECK(manager.ReturnTemporaryView(last, 0.f));
    CHECK(manager.UpdateTemporaryView(last, 0.f) == State::Restored);
    CHECK(!manager.HasTemporaryView());
    restored();
}

void CameraPlaneFloor()
{
    toy::Application app;
    toy::Actor player(&app);
    auto* follow = player.CreateComponent<toy::FollowCameraComponent>();
    auto* orbit = player.CreateComponent<toy::OrbitCameraComponent>();
    {
        toy::Actor surface(&app);
        surface.SetPosition(Vector3(0, 6, -10));
        surface.CreateComponent<toy::CameraFloorComponent>(40.f);
        follow->SnapToIdeal();
        CHECK(follow->GetCameraPosition() == Vector3(0, 6.1f, -10));
        follow->UpdateCamera(1.f / 60);
        orbit->UpdateCamera(1.f / 60);
        CHECK(follow->GetCameraPosition().y >= 6.1f);
        CHECK(orbit->GetCameraPosition().y >= 6.1f);

        surface.SetPosition(Vector3(21, 6, -10));
        follow->SnapToIdeal();
        CHECK(follow->GetCameraPosition().y == 4);
        surface.SetPosition(Vector3(0, 6, -10));
        toy::Actor lower(&app);
        lower.SetPosition(Vector3(0, 5, -10));
        lower.CreateComponent<toy::CameraFloorComponent>(4.f);
        follow->SnapToIdeal();
        CHECK(follow->GetCameraPosition().y == 6.1f);
    }
    follow->SnapToIdeal();
    CHECK(follow->GetCameraPosition().y == 4);
}

void CameraFloorNearPlane()
{
    toy::VKRenderer renderer;
    toy::Application app;
    auto& manager = *app.GetCameraManager();
    manager.BindOutput(&renderer);
    toy::Actor player(&app), sea(&app);
    sea.SetPosition(Vector3(0, -7, 0));
    sea.CreateComponent<toy::CameraFloorComponent>(2000.f);
    player.SetPosition(Vector3(0, -11, 0));
    auto* follow = player.CreateComponent<toy::FollowCameraComponent>();
    auto* orbit = player.CreateComponent<toy::OrbitCameraComponent>();

    for (float fov : {45.f, 70.f})
    {
        renderer.SetProjectionMatrix(Matrix4::CreatePerspectiveFOV(Math::ToRadians(fov), 16, 9, 1, 2000));
        // 水平に近い視線では、手前の水面が切れない範囲で低い構図を保つ。
        Vector3 eye(0, -6.9f, -10);
        const Vector3 target(0, -6.9f, 0);
        manager.ApplyCameraFloor(eye, target);
        CHECK(eye.y > -6.9f && eye.y < -6.f);
        const auto corrected = eye;
        manager.ApplyCameraFloor(eye, target);
        CHECK(eye == corrected);

        auto checkCorners = [&] {
            auto inverse = renderer.GetViewProjMatrix();
            inverse.Invert();
            for (float x : {-1.f, 1.f})
            {
                for (float y : {-1.f, 1.f})
                {
                    CHECK(Vector3::TransformWithPerspDiv(Vector3(x, y, 0), inverse).y > -7.f);
                }
            }
        };
        CHECK(manager.Activate(follow->Handle()));
        follow->SnapToIdeal();
        checkCorners();
        follow->UpdateCamera(1.f / 60);
        checkCorners();
        CHECK(manager.Activate(orbit->Handle()));
        orbit->UpdateCamera(1.f / 60);
        checkCorners();
    }
}

void CameraWallCollision()
{
    toy::Application app;
    toy::Actor player(&app), obstacle(&app);
    auto* follow = player.CreateComponent<toy::FollowCameraComponent>();
    auto* wall = obstacle.CreateComponent<toy::ColliderComponent>();
    wall->SetFlags(toy::C_WALL);
    wall->SetEnabled(true);
    const auto box = wall->GetBoundingVolume()->GetOBB();
    box->radius = Vector3(3, 10, 0.5f);
    box->axisX = Vector3::UnitX;
    box->axisY = Vector3::UnitY;
    box->axisZ = Vector3::UnitZ;

    CHECK(!follow->IsWallCollisionEnabled());
    box->pos = Vector3(0, 0, -4);
    follow->SnapToIdeal();
    follow->UpdateCamera(1.0f / 60);
    CHECK(follow->GetCameraPosition() == Vector3(0, 4, -10));
    follow->SetWallCollisionEnabled(true);

    // 前方の注視点と本体の間にある壁では視点を移動しない。
    box->pos = Vector3(0, 0, 5);
    follow->SnapToIdeal();
    const auto ideal = follow->GetCameraPosition();
    CHECK(ideal == Vector3(0, 4, -10));
    const auto target = follow->GetCameraTarget();

    box->pos.z = -4;
    follow->SnapToIdeal();
    CHECK(follow->GetCameraPosition().z > -3.5f && follow->GetCameraPosition().z < 0);
    const auto snapped = follow->GetCameraPosition();
    follow->OnActivated(ideal, target);
    for (int i = 0; i < 60; ++i)
    {
        follow->UpdateCamera(1.0f / 60);
        CHECK(follow->GetCameraPosition().z > -3.5f && follow->GetCameraPosition().z < 0);
        CHECK(follow->GetCameraTarget() == target);
        CHECK((follow->GetCameraPosition() - snapped).Length() < 0.01f);
    }

    const auto blocked = follow->GetCameraPosition();
    wall->SetEnabled(false);
    follow->UpdateCamera(1.0f / 60);
    CHECK(follow->GetCameraPosition().z < blocked.z && follow->GetCameraPosition().z > ideal.z);
    for (int i = 0; i < 120; ++i)
    {
        follow->UpdateCamera(1.0f / 60);
    }
    CHECK((follow->GetCameraPosition() - ideal).Length() < 0.001f);

    // 近距離でも壁の向こうに出ない。床だけのコライダーは対象外。
    wall->SetEnabled(true);
    box->pos.z = -0.8f;
    follow->SnapToIdeal();
    CHECK(follow->GetCameraPosition().z > -0.3f && follow->GetCameraPosition().z < 0);
    follow->SetWallCollisionEnabled(false);
    follow->SnapToIdeal();
    CHECK(follow->GetCameraPosition() == ideal);
    follow->SetWallCollisionEnabled(true);
    wall->SetFlags(toy::C_GROUND);
    follow->SnapToIdeal();
    CHECK(follow->GetCameraPosition() == ideal);

    wall->SetFlags(toy::C_WALL);
    box->pos.z = -3;
    auto* orbit = player.CreateComponent<toy::OrbitCameraComponent>();
    for (int i = 0; i < 60; ++i)
    {
        orbit->UpdateCamera(1.0f / 60);
    }
    CHECK(orbit->GetCameraPosition().z > -5 && orbit->GetCameraPosition().z < 0);
    CHECK(std::isfinite(orbit->GetCameraPosition().y));
    CHECK(orbit->IsWallCollisionEnabled());
    orbit->SetWallCollisionEnabled(false);
    for (int i = 0; i < 120; ++i)
    {
        orbit->UpdateCamera(1.0f / 60);
    }
    CHECK(orbit->GetCameraPosition().z < -5);
    orbit->SetWallCollisionEnabled(true);
    for (int i = 0; i < 60; ++i)
    {
        orbit->UpdateCamera(1.0f / 60);
    }
    CHECK(orbit->GetCameraPosition().z > -5);

    orbit->SetWallCollisionEnabled(false);
    auto settle = [&]
    {
        for (int i = 0; i < 240; ++i)
        {
            orbit->UpdateCamera(1.f / 60);
        }
        return (orbit->GetCameraPosition() - orbit->GetCameraTarget()).Length();
    };
    const float originalDistance = settle();
    orbit->SetDistanceScale(1.1f);
    CHECK(std::abs(settle() - originalDistance * 1.1f) < .01f);

    // ロック解除後、操作しない間は前の視点と注視点を維持する。
    const auto eye = player.GetPosition() + Vector3(11, 5.5f, 0);
    const auto aim = player.GetPosition() - Vector3(11, 0, 0);
    orbit->OnActivated(eye, aim);
    orbit->InheritView(eye, aim);
    for (int i = 0; i < 60; ++i)
    {
        orbit->UpdateCamera(1.f / 60);
        CHECK((orbit->GetCameraPosition() - eye).Length() < .001f);
        CHECK((orbit->GetCameraTarget() - aim).Length() < .001f);
    }
    orbit->SetYawSpeed(1.f);
    for (int i = 0; i < 30; ++i)
    {
        orbit->UpdateCamera(1.f / 60);
    }
    CHECK(std::abs(orbit->GetCameraPosition().z) > 1.f);
}
} // namespace

static void ParticlePlayback()
{
    using namespace toy;
    ParticleEmitter emitter;
    auto settings = ParticlePreset::SnowField();
    settings.emission.duration = 1.f;
    settings.particle.lifetime = .5f;
    struct Sample { float px, py, pz, life, vx, vy, vz; };
    std::vector<Sample> snow(1);
    snow.front().life = .5f;
    particle::StepCPU(std::span{snow}, settings, {.1f, .1f, Vector3::Zero, false});
    CHECK(snow.front().life == .5f);
    particle::StepCPU(std::span{snow}, settings, {.1f, .2f, Vector3::Zero, true});
    CHECK(snow.front().life == 0.f && snow.front().vy < settings.motion.wind.y);
    CHECK(emitter.Configure(settings) && !emitter.Visible());
    emitter.Restart();
    CHECK(emitter.Advance(.75f) && emitter.Emitting());
    emitter.Pause();
    CHECK(!emitter.Advance(3.f) && emitter.Visible() && emitter.Elapsed() == .75f);
    emitter.Resume();
    CHECK(emitter.Advance(.375f) && emitter.State() == ParticleState::Draining);
    emitter.Stop();
    CHECK(!emitter.Advance(.375f) && emitter.State() == ParticleState::Stopped);
    emitter.Restart();
    emitter.Stop();
    CHECK(emitter.Advance(.25f) && !emitter.Emitting());
    emitter.Pause();
    CHECK(!emitter.Advance(2.f));
    emitter.Resume();
    CHECK(!emitter.Advance(.25f));
    emitter.Restart();
    settings.emission.capacity = 0;
    CHECK(!emitter.Configure(settings) && emitter.Emitting());
    emitter.Clear();
    CHECK(!emitter.Visible() && emitter.Elapsed() == 0.f);
}

void WeatherFades()
{
    using toy::WeatherType;
    const toy::GameTime noon{.hour = 12};
    auto near = [](float a, float b)
    {
        return std::abs(a - b) < .0001f;
    };
    for (int i = 0; i < 6; ++i)
    {
        for (int j = 0; j < 6; ++j)
        {
            if (i == j)
            {
                continue;
            }
            toy::EnvironmentSettings settings;
            settings.weather.type = static_cast<WeatherType>(i);
            settings.fog.base.MaxDist = 200.f;
            settings.fog.weatherDistance = true;
            toy::detail::WeatherTransition fade;
            const auto from = fade.Advance(settings, noon, 0.f);
            fade.Begin(settings, from, static_cast<WeatherType>(j), 1.f, 4.f);
            const auto to = toy::EvaluateEnvironment(settings, noon);
            const auto start = fade.Advance(settings, noon, 0.f);
            CHECK(near(start.dome.hazeHeight, from.dome.hazeHeight));
            auto split = fade;
            split.Advance(settings, noon, .25f);
            const auto middle = fade.Advance(settings, noon, 2.f);
            CHECK(near(middle.dome.coverage, split.Advance(settings, noon, 1.75f).dome.coverage));
            CHECK(near(middle.dome.lightning, (from.dome.lightning + to.dome.lightning) * .5f));
            CHECK(near(middle.dome.celestial, (from.dome.celestial + to.dome.celestial) * .5f));
            CHECK(near(middle.dome.gradient.x, (from.dome.gradient.x + to.dome.gradient.x) * .5f));
            CHECK(middle.dome.thresholdLow < middle.dome.thresholdHigh);
            CHECK(near(middle.ambient.x, (from.ambient.x + to.ambient.x) * .5f));
            CHECK(near(middle.fog.MaxDist, (from.fog.MaxDist + to.fog.MaxDist) * .5f));
            CHECK(near(middle.overlay.rain, (from.overlay.rain + to.overlay.rain) * .5f));
            fade.Begin(settings, middle, settings.weather.type, 1.f, 0.f);
            CHECK(near(fade.Advance(settings, noon, 0.f).fog.MaxDist, middle.fog.MaxDist));
            const auto end = fade.Advance(settings, noon, 3.f);
            CHECK(end.fog.MaxDist == to.fog.MaxDist && end.dome.hazeHeight == to.dome.hazeHeight);
        }
    }

    toy::EnvironmentSettings settings;
    toy::detail::WeatherTransition fade;
    fade.Begin(settings, toy::EvaluateEnvironment(settings, noon), WeatherType::STORM, 1.f, 5.f);
    const auto storm = fade.Advance(settings, {.hour = 23, .minute = 59}, 2.5f);
    CHECK(near(storm.dome.lightning, .4f) && near(storm.overlay.flare, .5f));
    CHECK(fade.RemainingSeconds() == 2.5f);
    settings.sky = toy::SkyMode::Space;
    const auto hidden = fade.Advance(settings, noon, 0.f);
    CHECK(hidden.overlay.rain == 0.f && hidden.overlay.flare == 0.f);
    settings.sky = toy::SkyMode::Weather;
    CHECK(near(fade.Advance(settings, noon, 0.f).overlay.flare, .5f));
    fade.Begin(settings, storm, WeatherType::SNOW, 1.f, 2.f);
    const auto midnight = fade.Advance(settings, {.hour = 0}, 0.f);
    CHECK(midnight.timeOfDay == 0.f && near(midnight.dome.lightning, storm.dome.lightning));
    CHECK(near(midnight.overlay.rain, storm.overlay.rain));
    const auto snow = fade.Advance(settings, noon, 1.f);
    CHECK(near(snow.dome.lightning, .2f) && near(snow.overlay.snow, .4f));
    CHECK(near(snow.ambient.x, .7f * (.25f + .25f * .3f + .5f * .6f)));
    fade.Begin(settings, snow, WeatherType::CLEAR, 1.f, 1.f);
    CHECK(near(fade.Advance(settings, noon, 0.f).ambient.x, snow.ambient.x));
    const auto clear = fade.Advance(settings, noon, 1.f);
    fade.Begin(settings, clear, WeatherType::RAIN, 1.f, 0.f);
    const auto rain = fade.Advance(settings, noon, 0.f);
    CHECK(rain.overlay.rain == .4f);
    fade.Begin(settings, rain, WeatherType::RAIN, 0.f, 2.f);
    CHECK(near(fade.Advance(settings, noon, 1.f).overlay.rain, .2f));
    fade = {};
    settings.weather.overlay = false;
    settings.lighting.mode = toy::LightingMode::Manual;
    const auto manual = fade.Advance(settings, noon, 0.f);
    fade.Begin(settings, manual, WeatherType::STORM, 1.f, 2.f);
    const auto fixed = fade.Advance(settings, noon, 1.f);
    CHECK(fixed.ambient.x == manual.ambient.x && fixed.fog.MaxDist == manual.fog.MaxDist);
    CHECK(fixed.overlay.rain == 0.f && fixed.overlay.mist == 0.f);
}

void RunRuntimeTests()
{
    WeatherFades();
    for (int i = 0; i < 6; ++i)
    {
        toy::EnvironmentSettings d;
        d.weather.type = static_cast<toy::WeatherType>(i);
        const auto noon = toy::EvaluateEnvironment(d, {.hour = 12});
        const auto night = toy::EvaluateEnvironment(d, {.hour = 0});
        constexpr float kDim[]{1.f, 1.f, .7f, .5f, .3f, .6f};
        constexpr float kRain[]{0, 0, 0, .4f, .7f, 0};
        constexpr float kMist[]{0, 0, .1f, .3f, .4f, .6f};
        CHECK(std::abs(noon.ambient.x - .7f * kDim[i]) < .0001f);
        CHECK(std::abs(night.sun.DiffuseColor.x - .25f * kDim[i]) < .0001f);
        CHECK(noon.overlay.rain == kRain[i] && noon.overlay.mist == kMist[i]);
        CHECK(noon.overlay.snow == (i == 5 ? .8f : 0.f));
        CHECK(noon.overlay.flare == (i == 1 ? 1.f : 0.f));
        d.fog.base.MaxDist = 200.f;
        d.fog.weatherDistance = true;
        const auto dawn = toy::EvaluateEnvironment(d, {.hour = 6});
        CHECK(dawn.fog.MaxDist == 200.f * toy::WeatherFogFactor(d.weather.type));
        CHECK(std::isfinite(dawn.skyColor.LengthSq() + dawn.cloudColor.LengthSq()));
        CHECK(noon.sunIntensity == 1 && night.sunIntensity == 0);
        CHECK(noon.sunDirection.y < 0 && night.sunDirection.y > 0);
        CHECK(std::abs(noon.moonDirection.LengthSq() - 1) < .0001f);
        CHECK(noon.sun.ShadowStrength == 1 && night.sun.ShadowStrength == 1);
        const auto shadow = [&](int h, int m) {
            return toy::EvaluateEnvironment(d, {.hour = h, .minute = m}).sun.ShadowStrength;
        };
        CHECK(shadow(4, 47) == 0 && shadow(19, 13) == 0);
        CHECK(0 < shadow(5, 45) && shadow(5, 45) < shadow(6, 0));
        CHECK(shadow(6, 0) < 1 && shadow(6, 30) == 1);
        CHECK(std::abs(shadow(5, 45) - shadow(18, 15)) < .0001f);
        d.lighting.mode = toy::LightingMode::Manual;
        CHECK(shadow(4, 47) == 1);
        d.lighting.intensity = .25f;
        CHECK(toy::EvaluateEnvironment(d, {}).sunIntensity == .25f);
    }
    toy::TimeOfDaySystem clock;
    const auto day = clock.GetGameTime().day;
    clock.SetTime(23, 59, 59.5f);
    clock.SetTimeScale(2);
    clock.Update(.5f);
    CHECK(clock.GetGameTime().day == day + 1 && clock.GetGameTime().second == .5f);
    clock.SetRunning(false);
    clock.Update(10);
    CHECK(clock.GetGameTime().second == .5f);
    LogLevels();
    TweenTiming();
    QuitShortcut();
    DeveloperModeSettings();
    ActorHandleLifetime();
    ActorFrameOrder();
    CameraTransitionPath();
    CameraOutput();
    TemporaryCameraView();
    CameraPlaneFloor();
    CameraFloorNearPlane();
    CameraWallCollision();
    ParticlePlayback();
}
} // namespace tests
