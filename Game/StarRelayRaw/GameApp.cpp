#include "Entry.h"
#include "ToyLib.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "Asset/Geometry/VertexArray.h"

namespace game_entry::StarRelayRaw {
using namespace toy;
namespace {

const Vector3 Gold(1.f, .83f, .16f);
const Vector3 Mint(.24f, 1.f, .84f);
const Vector3 Pink(1.f, .32f, .65f);

// カメラに向いた星とトゲ。中心から交互に色を変えて稜線を出す。
void MakeToken(toy::Actor& actor, bool hazard)
{
    const int tips = hazard ? 9 : 5;
    auto vertex = [=](int i) {
        const float angle = i * Math::Pi / tips;
        const float radius = i % 2 ? (hazard ? .63f : .4f) : 1.f;
        const float up = radius * std::cos(angle);
        return Vector3(radius * std::sin(angle), .6f * up, .8f * up);
    };
    for (int side = 0; side < 2; ++side)
    {
        std::vector<Vector3> points;
        for (int i = side; i < 2 * tips; i += 2)
            points.insert(points.end(), {Vector3::Zero, vertex(i), vertex(i + 1)});
        auto* mesh = actor.CreateComponent<toy::UnlitMeshComponent>();
        mesh->SetStyle({.color = hazard ? (side ? Pink : Vector3(.42f, .04f, .55f))
                                       : (side ? Gold : Vector3(1.f, .47f, .03f))});
        mesh->SetTriangles(points);
    }
}

const Vector2 locations[] = {Vector2(-13,7), Vector2(-4,7), Vector2(6,6), Vector2(13,2), Vector2(11,-6), Vector2(3,-7), Vector2(-7,-6), Vector2(-13,-1)};

bool Near(Vector3 a, Vector3 b, float radius)
{
    a.y = b.y = 0;
    return (a - b).LengthSq() <= radius * radius;
}
}

Vector3 Application::Ground(float x, float z, float height) const
{
    GroundHit hit;
    if (GetPhysWorld()->Terrain().HighestAt(Vector3(x,0,z), hit)) height += hit.y;
    return Vector3{x,height,z};
}

void Application::InitGame()
{
    auto* assets = GetAssetManager();
    auto actor = [this] { return GetActorManager()->Create<Actor>(); };
    auto terrain = assets->GetMesh(toy::Mount::ToyKit, "Terrain/Field.glb");
    if (!terrain) throw std::runtime_error("StarRelayRaw: Field.glb is missing");
    auto* field = actor()->CreateComponent<MeshComponent>();
    field->SetMesh(terrain);
    field->SetToonRender(false);
    field->SetEnableShadow(false);
    std::vector<Polygon> polygons;
    for (auto& part : terrain->GetVertexArray())
    {
        auto faces = part->GetWorldPolygons(Matrix4::Identity);
        polygons.insert(polygons.end(), faces.begin(), faces.end());
    }
    GetPhysWorld()->Terrain().SetPolygons(polygons);
    GetTimeOfDaySystem()->SetTime(14,43);
    GetTimeOfDaySystem()->SetRunning(false);
    EnvironmentSettings environment;
    environment.fog.base = {.MaxDist = 200.f, .MinDist = .001f, .Color = Vector3(.4f,.4f,.4f)};
    GetEnvironmentSystem()->Configure(environment);
    CreateBoundary();
    GetRenderer()->SetPostEffect({.stage0 = {PostEffectType::Sepia, .3f}});
    auto* camera = actor()->CreateComponent<FixedCameraComponent>();
    auto center = Ground(0,0);
    camera->LookAt(center + Vector3(0,26,-19), center);
    GetCameraManager()->Activate(camera->Handle());

    master = actor();
    master->SetPosition(center);
    master->SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
    auto* wizard = master->CreateComponent<SkeletalMeshComponent>();
    wizard->SetMesh(assets->GetMesh(toy::Mount::ToyKit, "Models/RPGCharacters/Wizard.gltf"));
    wizard->SetToonRender(false);
    wizard->SetYawOffset(Math::Pi);
    if (auto* player = wizard->Animation()) player->Play(1);
    auto* obstacle = master->CreateComponent<ColliderComponent>();
    obstacle->GetBoundingVolume()->ComputeFromMeshComponent(wizard);
    obstacle->GetBoundingVolume()->AdjustBoundingBox(Vector3(0,.36f,-.22f), Vector3(.37f,.86f,.46f));
    obstacle->SetFlags(C_GROUND | C_WALL | C_FOOT);
    obstacle->SetEnabled(true);
    master->CreateComponent<GravityComponent>()->SetGravityAccel(-60.f);

    hero = actor();
    hero->SetPositionBoundsXZ(Vector3{-16,0,-9}, Vector3{16,0,9});
    move = hero->CreateComponent<DirMoveComponent>();
    model = hero->CreateComponent<SkeletalMeshComponent>();
    model->SetMesh(assets->GetMesh(toy::Mount::ToyKit, "Models/Hero/hero_f.gltf"));
    model->SetYawOffset(Math::Pi);
    model->SetToonRender(true);
    model->SetContourFactor(1.01f);
    auto* body = hero->CreateComponent<ColliderComponent>();
    body->GetBoundingVolume()->ComputeFromMeshComponent(model);
    body->GetBoundingVolume()->AdjustBoundingBox(Vector3::Zero, Vector3(.5f, 1.f, .4f));
    body->SetFlags(C_FOOT | C_BODY | C_PLAYER_TEAM);
    body->SetEnabled(true);
    footsteps = hero->CreateComponent<SoundComponent>();
    footsteps->SetSound(toy::Mount::ToyKit, "SE/Walk.wav");
    footsteps->SetVolume(1.f);
    footsteps->SetLoop(true);
    footsteps->Enable3DSound(true);

    auto name = [&](Actor* owner, const char* label, float height) {
        auto* labelActor = actor();
        auto* board = labelActor->CreateComponent<TextBillboardComponent>(101);
        board->SetFont(assets->GetFont(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf", 40));
        board->SetText(label);
        board->SetScale(.01f);
        board->SetColor(Vector3(1,0,0));
        labelActor->SetPosition(owner->GetPosition() + Vector3(0,height,0));
        board->SetDistanceFade(30,5);
        return labelActor;
    };
    name(master, "師匠", 4);
    heroLabel = name(hero, "桃太郎", 3.5f);
    for (auto& spike : spikes)
    {
        spike = actor();
        MakeToken(*spike, true);
    }
    CreateHUD();
    Reset();
}

void Application::CreateBoundary()
{
    auto* owner = GetActorManager()->Create<Actor>();
    auto edge = [&](Vector3 start, Vector3 axis, Vector3 inward, float length) {
        for (float offset = 0; offset < length; offset += 8)
        {
            const float end = std::min(offset + 8, length);
            std::vector<Vector3> triangles;
            for (float d = offset; d < end; d += 2)
            {
                const auto a = start + axis * (d + .25f) + inward * .04f;
                const auto b = a + axis * 1.25f;
                const auto strip = inward * .28f;
                for (auto p : {a,b,b+strip,a,b+strip,a+strip})
                    triangles.push_back(Ground(p.x,p.z,.08f));
            }
            auto* mesh = owner->CreateComponent<UnlitMeshComponent>();
            mesh->SetStyle({.color = Mint, .depthWrite = false, .useFog = true});
            mesh->SetTriangles(triangles);
            boundary.push_back({mesh, start + axis * offset, start + axis * end});
        }
    };
    edge(Vector3(-16,0,-9), Vector3::UnitX, Vector3::UnitZ, 32);
    edge(Vector3(-16,0,9), Vector3::UnitX, Vector3::UnitZ * -1.f, 32);
    edge(Vector3(-16,0,-9), Vector3::UnitZ, Vector3::UnitX, 18);
    edge(Vector3(16,0,-9), Vector3::UnitZ, Vector3::UnitX * -1.f, 18);
}

void Application::Reset()
{
    static_assert(std::size(locations) == Round::StarCount);
    round = {};
    footsteps->Stop();
    // 空中でやり直した場合も、前のラウンドの鉛直速度や接地情報を残さない。
    if (gravity) hero->RemoveComponent(gravity);
    gravity = hero->CreateComponent<GravityComponent>();
    gravity->SetEnableGroundPose(false);
    gravity->SetGravityAccel(-60.f);
    gravity->SetJumpSpeed(22.f);
    previousPosition = Ground(0,-3);
    hero->SetPosition(previousPosition);
    heroLabel->SetPosition(hero->GetPosition() + Vector3(0,3.5f,0));
    hero->SetRotation(Quaternion(Vector3::UnitY, 0));
    move->SetForwardSpeed(0);
    move->SetRightSpeed(0);
    motion = 17;
    if (auto* player = model->Animation()) player->Play(motion);
    for (size_t i = 0; i < stars.size(); ++i)
    {
        if (!stars[i])
        {
            stars[i] = GetActorManager()->Create<Actor>();
            MakeToken(*stars[i], false);
        }
        stars[i]->SetPosition(Ground(locations[i].x, locations[i].y, 1));
    }
    MoveSpikes();
    RefreshHUD();
}

void Application::MoveSpikes()
{
    const float t = static_cast<float>(round.elapsed);
    spikes[0]->SetPosition(Ground(-9, 7 * std::sin(1.2f*t), 1));
    spikes[1]->SetPosition(Ground(9, 7 * std::cos(1.5f*t), 1));
    spikes[2]->SetPosition(Ground(13 * std::sin(t), 4, 1));
}

bool Application::CanDeliver() const
{
    return round.CanDeliver(Near(hero->GetPosition(), master->GetPosition(), 3.5f));
}

void Application::TogglePause()
{
    if (pauseMenu->IsOpen())
    {
        pauseMenu->Hide();
        return;
    }
    footsteps->Stop();
    move->SetForwardSpeed(0);
    move->SetRightSpeed(0);
    pauseMenu->Show({"再開", "やり直す"}, [this](int index) {
        if (index == 1) Reset();
    });
}

void Application::ProcessCapturedInput(const InputState& input)
{
    if (!round.Finished() && pauseMenu->IsOpen() && input.Pressed(Button::Start)) TogglePause();
}

void Application::ProcessInput(const InputState& input)
{
    if (round.Finished()) return;
    if (input.Pressed(Button::Start)) return TogglePause();
    // メニューを閉じたフレームの決定ボタンをジャンプに使わない。
    if (GetUIStack()->IsInputCaptured()) return;
    const bool confirm = input.Pressed(Button::A);
    if (confirm && CanDeliver())
    {
        round.state = Round::State::Clear;
        return;
    }
    if (confirm && gravity->GetVelocityY() == 0.f) gravity->Jump();
    if (input.Pressed(Button::Y) && round.Activate())
        GetAudioSystem()->PlaySE(toy::Mount::ToyKit, "SE/FireCast.wav", {.volume = .5f});
}

void Application::UpdateGame(float dt)
{
    if (GetUIStack()->IsGamePaused()) return;
    if (!round.Finished())
    {
        UpdateRound(dt);
    }
    RefreshHUD();
    if (round.Finished())
    {
        footsteps->Stop();
        auto* result = round.state == Round::State::Clear ? clearMenu : timeoutMenu;
        const auto key = GetInputSystem()->ButtonLabel(Button::A);
        result->Show({key.empty() ? "再挑戦" : "再挑戦   " + key}, [this](int) { Reset(); });
    }
}

void Application::UpdateRound(float dt)
{
    const bool moving = move->GetForwardSpeed() != 0 || move->GetRightSpeed() != 0;
    if (moving) round.Start();
    const auto pos = hero->GetPosition();
    heroLabel->SetPosition(pos + Vector3(0,3.5f,0));
    for (const auto& [mesh, a, b] : boundary)
    {
        const float dx = pos.x - std::clamp(pos.x, a.x, b.x);
        const float dz = pos.z - std::clamp(pos.z, a.z, b.z);
        const float t = std::clamp((22.f - std::hypot(dx,dz)) / 16.f, 0.f, 1.f);
        mesh->SetAlphaMultiplier(t*t*(3-2*t));
    }
    const int clip = gravity->GetVelocityY() != 0.f ? 4 : moving ? 11 : 17;
    if (motion != clip)
    {
        motion = clip;
        if (auto* player = model->Animation()) player->Play(motion);
    }
    const auto delta = pos - previousPosition;
    previousPosition = pos;
    const bool walking = delta.x * delta.x + delta.z * delta.z > 1e-8f
        && move->GetIsMovable() && gravity->IsGrounded();
    if (walking && !footsteps->IsPlaying()) footsteps->Play();
    else if (!walking && footsteps->IsPlaying()) footsteps->Stop();
    round.Tick(dt);
    if (round.state != Round::State::Playing) return;
    MoveSpikes();
    for (auto* spike : spikes)
        if (Near(pos, spike->GetPosition(), 1.45f) && round.Hit())
            GetAudioSystem()->PlaySE(toy::Mount::ToyKit, "SE/Hit.wav", {.volume = .6f});
    if (round.Finished()) return;
    for (size_t i = 0; i < stars.size(); ++i)
    {
        auto*& star = stars[i];
        if (!star) continue;
        auto point = star->GetPosition();
        if (round.pulse > 0 && Near(pos, point, 6))
            point += (pos - point) * std::min(1.f, 10 * dt);
        star->SetPosition(Ground(point.x, point.z, 1 + .2f * std::sin(float(round.elapsed)*4 + locations[i].x)));
        if (!Near(pos, point, 1.5f)) continue;
        star->DestroyActor();
        star = nullptr;
        ++round.collected;
        GetAudioSystem()->PlaySE(toy::Mount::ToyKit, "SE/Cast.wav", {.volume = .4f});
    }
}

void Application::CreateHUD()
{
    auto* ui = GetActorManager()->Create<Actor>();
    const Vector3 navy(.035f,.055f,.14f);
    auto rect = [&](float x, float y, float w, float h, Vector3 color, int order) {
        auto* s = ui->CreateComponent<SpriteComponent>(order, VisualLayer::UI);
        s->SetTexture(GetAssetManager()->GetWhite1x1Texture());
        s->SetOffset(Vector3(x,y,0));
        s->SetScale(w,h);
        s->SetColor(color);
        s->SetAlpha(.92f);
        return s;
    };
    auto text = [&](float x, float y, Vector3 color, int order = 110) {
        auto* t = ui->CreateComponent<TextSpriteComponent>(order);
        t->SetFont(GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf", 22));
        t->SetOffset(Vector3(x,y,0));
        t->SetColor(color);
        return t;
    };
    rect(0,0,1280,68,navy,100);
    rect(0,650,1280,70,navy,100);
    score = text(28,18,Gold);
    goal = text(500,18,Mint);
    text(968,18,Mint)->SetText("磁石");
    rect(1030,29,145,12,Vector3(.2f,.25f,.35f),101);
    bar = rect(1030,29,145,12,Mint,102);
    charge = text(1185,18,Mint);
    auto* input = GetInputSystem();
    text(28,669,Vector3(1,1,1))->SetFormat(
        "矢印 / 左スティック  移動     {}  磁石＋無敵     {}  ジャンプ・渡す     {}  ポーズ     トゲに触れると －3秒",
        input->ButtonLabel(Button::Y), input->ButtonLabel(Button::A), input->ButtonLabel(Button::Start));
    hint = text(515,570,Vector3(1,1,1));
    hint->SetFormat("{}   師匠に星を渡す", input->ButtonLabel(Button::A));

    ChoiceListActor::Desc list;
    list.defaultFontPath = "ToyKit/Font/rounded-mplus-1c-bold.ttf";
    list.defaultFontSize = 22;
    list.layout.size = Vector2(300, 0);
    list.frame.bgColor = Vector3(.045f, .075f, .14f);
    list.frame.bgAlpha = .92f;
    list.frame.lineColor = Vector3(.45f, .74f, .92f);
    list.cursorColor = Vector3(.12f, .45f, .76f);
    list.cursorAlpha = .8f;
    list.textColor = Vector3(.76f, .83f, .92f);
    list.decideSound = "ToyKit/SE/MenuDecide.wav";
    list.cancelSound = "ToyKit/SE/MenuCancel.wav";
    list.pauseGame = true;
    list.allowCancel = true;
    pauseMenu = GetActorManager()->Create<ChoiceListActor>(list);
    list.allowCancel = false;
    list.heading = "CLEAR!";
    clearMenu = GetActorManager()->Create<ChoiceListActor>(list);
    list.heading = "TIME UP";
    timeoutMenu = GetActorManager()->Create<ChoiceListActor>(list);
}

void Application::RefreshHUD()
{
    const bool cleared = round.state == Round::State::Clear;
    score->SetFormat("STAR RELAY     星  {} / {}     残り  {:02} 秒", round.collected, stars.size(),
                     static_cast<int>(std::ceil(round.Remaining())));
    const float progress = 1 - round.cooldown / 5;
    bar->SetScale(145 * progress,12);
    charge->SetFormat("{}%", int(100 * progress));
    const auto color = (round.Finished() ? !cleared : round.protection > 0) ? Pink : Mint;
    if (goal->GetColor() != color) goal->SetColor(color);
    auto* input = GetInputSystem();
    if (cleared) goal->SetFormat("お届け成功！　記録  {:.2f} 秒", round.Score());
    else if (round.Finished()) goal->SetText("時間切れ！　もう一度挑戦しよう");
    else if (round.state == Round::State::Ready) goal->SetText("移動でスタート！　金色の星を集めよう");
    else if (round.protection > 0) goal->SetText("トゲに接触！　－3 秒");
    else if (round.collected == stars.size()) goal->SetFormat("師匠に届けよう！　{}", input->ButtonLabel(Button::A));
    else if (round.pulse > 0) goal->SetText("磁石発動中！　トゲも無効");
    else goal->SetText("星を全部集めて師匠へ");
    hint->SetVisible(CanDeliver());
}
}
