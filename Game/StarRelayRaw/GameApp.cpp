#include "Entry.h"
#include "ToyLib.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "Asset/Geometry/VertexArray.h"

namespace game_entry::StarRelayRaw {
using namespace toy;

// ToyLib 版の読み方
// InitGame で舞台を作り、ProcessInput でボタンを調べ、UpdateGame で時間と画面を更新します。
// 星を拾ってから配達するまでを追うときは、UpdateStars → SpawnMaster → CanDeliver の順に読みます。
namespace {

// まずはここで判定の広さを変えてみましょう。磁石の半径を広げると、遠くの星も引き寄せられます。
constexpr float MagnetRadius = 6.f;
constexpr float CollectRadius = 1.5f;
constexpr float SpikeRadius = 1.45f;
constexpr float DeliveryRadius = 3.5f;

// hero_f.gltf のモーション番号です。モデルを変えたら、ここで対応を確認します。
constexpr int JumpClip = 4;
constexpr int WalkClip = 11;
constexpr int IdleClip = 17;

const Vector3 Gold(1.f, .83f, .16f);
const Vector3 Mint(.24f, 1.f, .84f);
const Vector3 Pink(1.f, .32f, .65f);

// 星とトゲの形を作ります。ゲームのルールを先に読みたいときは、この関数は飛ばして構いません。
// 外側の頂点と内側の頂点を交互に並べ、中心と隣り合う 2 点を結ぶと、三角形が 1 枚できます。
enum class Token { Star, Spike };

void MakeToken(toy::Actor& actor, Token token)
{
    const bool hazard = token == Token::Spike;
    const float innerRadius = hazard ? .63f : .4f;
    const Vector3 dark = hazard ? Vector3(.42f, .04f, .55f) : Vector3(1.f, .47f, .03f);
    const Vector3 light = hazard ? Pink : Gold;
    const int tips = hazard ? 9 : 5;
    auto vertex = [=](int i) {
        const float angle = i * Math::Pi / tips;
        const float radius = i % 2 == 0 ? 1.f : innerRadius;
        const float up = radius * std::cos(angle);
        return Vector3(radius * std::sin(angle), .6f * up, .8f * up);
    };
    // 偶数番と奇数番の三角形を別々に描くと、2 色で折り目を表現できます。
    for (int side = 0; side < 2; ++side)
    {
        std::vector<Vector3> points;
        for (int i = side; i < 2 * tips; i += 2)
        {
            points.insert(points.end(), {Vector3::Zero, vertex(i), vertex(i + 1)});
        }
        auto* mesh = actor.CreateComponent<toy::UnlitMeshComponent>();
        mesh->SetStyle({.color = side == 0 ? dark : light});
        mesh->SetTriangles(points);
    }
}

// 星の配置表です。各組の数値は地面の X（左右）と Z（奥行き）です。
// Reset がこの表から星を1個ずつ作ります。Round.h の StarCount と要素数が違うと static_assert で検出します。
const Vector2 locations[] = {
    Vector2(-13, 7), Vector2(-4, 7), Vector2(6, 6), Vector2(13, 2),
    Vector2(11, -6), Vector2(3, -7), Vector2(-7, -6), Vector2(-13, -1)
};

// 上から見た距離で判定します。星が上下に揺れても、拾える範囲は変わりません。
bool Near(Vector3 a, Vector3 b, float radius)
{
    a.y = b.y = 0;
    return (a - b).LengthSq() <= radius * radius;
}
}

Vector3 Application::Ground(float x, float z, float height) const
{
    // 地形の高さに、星や境界線を浮かせたい分だけ足します。地形がない場所の基準は Y = 0 です。
    GroundHit hit;
    if (GetPhysWorld()->Terrain().HighestAt(Vector3(x,0,z), hit))
    {
        height += hit.y;
    }
    return Vector3{x,height,z};
}

void Application::InitGame()
{
    auto* assets = GetAssetManager();
    // 1. 作品の Assets から地形を読み込み、地面を描きます。
    auto terrain = assets->GetMesh(toy::Mount::Assets, "Terrain/Field.glb");
    if (!terrain)
    {
        throw std::runtime_error("StarRelayRaw: Field.glb is missing");
    }
    auto* fieldActor = GetActorManager()->Create<Actor>();
    auto* field = fieldActor->CreateComponent<MeshComponent>();
    field->SetMesh(terrain);
    field->SetToonRender(false);
    field->SetEnableShadow(false);

    // 2. 同じモデルの三角形を物理ワールドに渡すと、Ground で足元の高さを調べられます。
    std::vector<Polygon> polygons;
    for (auto& part : terrain->GetVertexArray())
    {
        auto faces = part->GetWorldPolygons(Matrix4::Identity);
        polygons.insert(polygons.end(), faces.begin(), faces.end());
    }
    GetPhysWorld()->Terrain().SetPolygons(polygons);

    // 3. 空の時刻を固定します。制限時間は Round で別に計測するので、こちらを止めても遊べます。
    GetTimeOfDaySystem()->SetTime(14,43);
    GetTimeOfDaySystem()->SetRunning(false);
    EnvironmentSettings environment;
    environment.fog.base = {.MaxDist = 200.f, .MinDist = .001f, .Color = Vector3(.4f,.4f,.4f)};
    GetEnvironmentSystem()->Configure(environment);
    CreateBoundary();
    GetRenderer()->SetPostEffect({.stage0 = {PostEffectType::Sepia, .3f}});
    auto* cameraActor = GetActorManager()->Create<Actor>();
    auto* camera = cameraActor->CreateComponent<FixedCameraComponent>();
    auto center = Ground(0,0);
    camera->LookAt(center + Vector3(0,26,-19), center);
    GetCameraManager()->Activate(camera->Handle());

    // 4. ここまでで舞台ができました。登場人物と画面を用意し、最初のラウンドを始めます。
    CreateHero();
    CreateSpikes();
    CreateHUD();
    Reset();
}

Actor* Application::CreateNameLabel(Actor* owner, const char* label, float height)
{
    auto* assets = GetAssetManager();
    auto* labelActor = GetActorManager()->Create<Actor>();
    auto* board = labelActor->CreateComponent<TextBillboardComponent>(101);
    board->SetFont(assets->GetFont(toy::Mount::Assets, "Font/rounded-mplus-1c-bold.ttf", 40));
    board->SetText(label);
    board->SetScale(.01f);
    board->SetColor(Vector3(1,0,0));
    labelActor->SetPosition(owner->GetPosition() + Vector3(0,height,0));
    board->SetDistanceFade(30,5);
    return labelActor;
}

void Application::CreateHero()
{
    auto* assets = GetAssetManager();
    // Actor は位置や向きを持つ本体です。移動、見た目、当たり判定、足音を Component として取り付けます。
    hero = GetActorManager()->Create<Actor>();
    hero->SetPositionBoundsXZ(Vector3{-16,0,-9}, Vector3{16,0,9});
    move = hero->CreateComponent<DirMoveComponent>();
    model = hero->CreateComponent<SkeletalMeshComponent>();
    model->SetMesh(assets->GetMesh(toy::Mount::Assets, "Models/Hero/hero_f.gltf"));
    model->SetYawOffset(Math::Pi);
    model->SetToonRender(true);
    model->SetContourFactor(1.01f);
    auto* body = hero->CreateComponent<ColliderComponent>();
    body->GetBoundingVolume()->ComputeFromMeshComponent(model);
    body->GetBoundingVolume()->AdjustBoundingBox(Vector3::Zero, Vector3(.5f, 1.f, .4f));
    body->SetFlags(C_FOOT | C_BODY | C_PLAYER_TEAM);
    body->SetEnabled(true);
    footsteps = hero->CreateComponent<SoundComponent>();
    footsteps->SetSound(toy::Mount::Assets, "SE/Walk.wav");
    footsteps->SetVolume(1.f);
    footsteps->SetLoop(true);
    footsteps->Enable3DSound(true);
    // 名札は別の Actor です。UpdateHero で主人公の頭上に移動させます。
    heroLabel = CreateNameLabel(hero, "Toby", 3.5f);
}

void Application::SpawnMaster()
{
    if (master)
    {
        return;
    }
    auto* assets = GetAssetManager();
    // 師匠の見た目と当たり判定を、同じ Actor に取り付けます。
    master = GetActorManager()->Create<Actor>();
    master->SetPosition(Ground(0, 0));
    master->SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
    auto* wizard = master->CreateComponent<SkeletalMeshComponent>();
    wizard->SetMesh(assets->GetMesh(toy::Mount::Assets, "Models/RPGCharacters/Wizard.gltf"));
    wizard->SetToonRender(false);
    wizard->SetYawOffset(Math::Pi);
    if (auto* player = wizard->Animation())
    {
        player->Play(1);
    }
    auto* obstacle = master->CreateComponent<ColliderComponent>();
    obstacle->GetBoundingVolume()->ComputeFromMeshComponent(wizard);
    obstacle->GetBoundingVolume()->AdjustBoundingBox(Vector3(0,.36f,-.22f), Vector3(.37f,.86f,.46f));
    obstacle->SetFlags(C_GROUND | C_WALL | C_FOOT);
    obstacle->SetEnabled(true);
    master->CreateComponent<GravityComponent>()->SetGravityAccel(-60.f);
    masterLabel = CreateNameLabel(master, "師匠", 4);
}

void Application::DespawnMaster()
{
    if (master)
    {
        // 名札は別の Actor なので、本体と一緒に片付けます。
        masterLabel->DestroyActor();
        master->DestroyActor();
        masterLabel = nullptr;
        master = nullptr;
    }
}

void Application::CreateSpikes()
{
    for (auto& spike : spikes)
    {
        spike = GetActorManager()->Create<Actor>();
        MakeToken(*spike, Token::Spike);
    }
}

void Application::CreateBoundary()
{
    auto* owner = GetActorManager()->Create<Actor>();
    // 境界線を短い区間に分けておくと、主人公に近い部分だけを濃く表示できます。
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
                {
                    triangles.push_back(Ground(p.x,p.z,.08f));
                }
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
    // 配置した星の数とクリアに必要な数が違うと、ビルド時にここで気づけます。
    static_assert(std::size(locations) == Round::StarCount);
    DespawnMaster();
    round = {};
    footsteps->Stop();
    // 空中でやり直しても地面から始められるように、重力を担当する部品を作り直します。
    if (gravity)
    {
        hero->RemoveComponent(gravity);
    }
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
    motion = IdleClip;
    if (auto* player = model->Animation())
    {
        player->Play(motion);
    }
    for (size_t i = 0; i < stars.size(); ++i)
    {
        // 拾った星だけ作り直し、残っていた星も磁石で動く前の座標へ戻します。
        if (!stars[i])
        {
            stars[i] = GetActorManager()->Create<Actor>();
            MakeToken(*stars[i], Token::Star);
        }
        stars[i]->SetPosition(Ground(locations[i].x, locations[i].y, 1));
    }
    MoveSpikes();
    RefreshHUD();
}

void Application::MoveSpikes()
{
    // 最初の 2 個は Z 方向、最後の 1 個は X 方向に往復します。sin の外の係数で移動幅を変えられます。
    const float t = static_cast<float>(round.elapsed);
    spikes[0]->SetPosition(Ground(-9, 7 * std::sin(1.2f*t), 1));
    spikes[1]->SetPosition(Ground(9, 7 * std::cos(1.5f*t), 1));
    spikes[2]->SetPosition(Ground(13 * std::sin(t), 4, 1));
}

bool Application::CanDeliver() const
{
    // 師匠がまだいないときは、&& の右側を実行しないので位置を調べずに済みます。
    return master && round.CanDeliver(Near(hero->GetPosition(), master->GetPosition(), DeliveryRadius));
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
    // [this] から始まる関数は、プレイヤーが項目を選んだときに呼ばれます。「再開」は 0、「やり直す」は 1 です。
    pauseMenu->Show({"再開", "やり直す"}, [this](int index) {
        if (index == 1)
        {
            Reset();
        }
    });
}

void Application::ProcessCapturedInput(const InputState& input)
{
    // メニューが入力を受け取っている間は、この関数で Start による再開を受け付けます。
    if (!round.Finished() && pauseMenu->IsOpen() && input.Pressed(Button::Start))
    {
        TogglePause();
    }
}

void Application::ProcessInput(const InputState& input)
{
    if (round.Finished())
    {
        return;
    }
    if (input.Pressed(Button::Start))
    {
        return TogglePause();
    }
    // メニューを閉じたときの決定ボタンで、同時にジャンプしてしまうのを防ぎます。
    if (GetUIStack()->IsInputCaptured())
    {
        return;
    }
    // 同じ A ボタンを使うので、まず星を渡せるか確認し、渡せなかったときだけジャンプします。
    const bool confirm = input.Pressed(Button::A);
    if (confirm && CanDeliver())
    {
        round.state = Round::State::Clear;
        return;
    }
    if (confirm && gravity->GetVelocityY() == 0.f)
    {
        gravity->Jump();
    }
    if (input.Pressed(Button::Y) && round.Activate())
    {
        GetAudioSystem()->PlaySE(toy::Mount::Assets, "SE/FireCast.wav", {.volume = .5f});
    }
}

void Application::UpdateGame(float dt)
{
    // RAW 版ではポーズ中も UpdateGame が呼ばれます。制限時間が進まないようにここで戻ります。
    if (GetUIStack()->IsGamePaused())
    {
        return;
    }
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
    // 移動を始めると計測開始です。先に磁石を使った場合は Round::Activate が計測を始めます。
    const bool moving = move->GetForwardSpeed() != 0 || move->GetRightSpeed() != 0;
    if (moving)
    {
        round.Start();
    }
    const auto pos = hero->GetPosition();
    UpdateHero(pos, moving);

    // 先に時間切れを確認します。トゲで残り時間がなくなった場合も、このフレームの回収は行いません。
    round.Tick(dt);
    if (round.state != Round::State::Playing)
    {
        return;
    }
    MoveSpikes();
    CheckSpikeHits(pos);
    if (round.Finished())
    {
        return;
    }
    UpdateStars(pos, dt);
}

void Application::UpdateHero(const Vector3& pos, bool moving)
{
    heroLabel->SetPosition(pos + Vector3(0,3.5f,0));
    for (const auto& [mesh, a, b] : boundary)
    {
        const float dx = pos.x - std::clamp(pos.x, a.x, b.x);
        const float dz = pos.z - std::clamp(pos.z, a.z, b.z);
        const float t = std::clamp((22.f - std::hypot(dx,dz)) / 16.f, 0.f, 1.f);
        mesh->SetAlphaMultiplier(t*t*(3-2*t));
    }

    // 空中のモーションを優先します。番号が変わったときだけ再生を指示します。
    int clip = IdleClip;
    if (gravity->GetVelocityY() != 0.f)
    {
        clip = JumpClip;
    }
    else if (moving)
    {
        clip = WalkClip;
    }
    if (motion != clip)
    {
        motion = clip;
        if (auto* player = model->Animation())
        {
            player->Play(motion);
        }
    }

    // 壁に向かってキーを押し続けても、実際に地面の上を動いたときだけ足音を鳴らします。
    const auto delta = pos - previousPosition;
    previousPosition = pos;
    const bool walking = delta.x * delta.x + delta.z * delta.z > 1e-8f
        && move->GetIsMovable() && gravity->IsGrounded();
    if (walking && !footsteps->IsPlaying())
    {
        footsteps->Play();
    }
    else if (!walking && footsteps->IsPlaying())
    {
        footsteps->Stop();
    }
}

void Application::CheckSpikeHits(const Vector3& pos)
{
    for (auto* spike : spikes)
    {
        if (!Near(pos, spike->GetPosition(), SpikeRadius))
        {
            continue;
        }
        if (round.Hit())
        {
            GetAudioSystem()->PlaySE(toy::Mount::Assets, "SE/Hit.wav", {.volume = .6f});
        }
    }
}

void Application::UpdateStars(const Vector3& pos, float dt)
{
    for (size_t i = 0; i < stars.size(); ++i)
    {
        // 参照で受け取るので、下で nullptr を代入すると配列の中身も変わります。
        auto*& star = stars[i];
        if (!star)
        {
            continue;
        }
        auto point = star->GetPosition();
        if (round.pulse > 0 && Near(pos, point, MagnetRadius))
        {
            // 残りの距離の一部だけ進めます。移動率を 1 以下にすると、主人公を通り過ぎません。
            point += (pos - point) * std::min(1.f, 10 * dt);
        }
        const float bob = .2f * std::sin(static_cast<float>(round.elapsed) * 4 + locations[i].x);
        star->SetPosition(Ground(point.x, point.z, 1 + bob));
        if (!Near(pos, point, CollectRadius))
        {
            continue;
        }
        // 削除はフレームの後で行われます。ここで参照を空にして、同じ星を二度数えないようにします。
        star->DestroyActor();
        star = nullptr;
        ++round.collected;
        if (round.AllStarsCollected())
        {
            // 最後の星を拾った時点で師匠を作ります。クリアは師匠の近くで A を押したときです。
            SpawnMaster();
        }
        GetAudioSystem()->PlaySE(toy::Mount::Assets, "SE/Cast.wav", {.volume = .4f});
    }
}

// HUD は星の数や残り時間を表示する部分です。ここで表示枠を作り、RefreshHUD で中身を更新します。
void Application::CreateHUD()
{
    auto* ui = GetActorManager()->Create<Actor>();
    const Vector3 navy(.035f,.055f,.14f);
    // 白い画像を引き伸ばして色を付けると、パネルとゲージを同じ方法で描けます。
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
        t->SetFont(GetAssetManager()->GetFont(toy::Mount::Assets, "Font/rounded-mplus-1c-bold.ttf", 22));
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

    // 一時停止と結果画面で見た目を共有します。結果画面はキャンセルでゲームに戻れないようにします。
    ChoiceListActor::Desc list;
    list.defaultFontPath = "Assets/Font/rounded-mplus-1c-bold.ttf";
    list.defaultFontSize = 22;
    list.layout.size = Vector2(300, 0);
    list.frame.bgColor = Vector3(.045f, .075f, .14f);
    list.frame.bgAlpha = .92f;
    list.frame.lineColor = Vector3(.45f, .74f, .92f);
    list.cursorColor = Vector3(.12f, .45f, .76f);
    list.cursorAlpha = .8f;
    list.textColor = Vector3(.76f, .83f, .92f);
    list.decideSound = "Assets/SE/MenuDecide.wav";
    list.cancelSound = "Assets/SE/MenuCancel.wav";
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
    // 残り秒数を 0〜1 の充電率に変換し、ゲージの幅とパーセント表示の両方に使います。
    const float progress = 1 - round.cooldown / Round::PulseCooldownSec;
    bar->SetScale(145 * progress,12);
    charge->SetFormat("{}%", int(100 * progress));
    const bool timedOut = round.state == Round::State::Timeout;
    const bool recentlyHit = !round.Finished() && round.protection > 0;
    const auto color = (timedOut || recentlyHit) ? Pink : Mint;
    if (goal->GetColor() != color)
    {
        goal->SetColor(color);
    }
    auto* input = GetInputSystem();
    if (cleared)
    {
        const auto centiseconds = std::lround(round.Score() * 100);
        goal->SetFormat("お届け成功！　記録  {}.{:02} 秒", centiseconds / 100, centiseconds % 100);
    }
    else if (round.Finished())
    {
        goal->SetText("時間切れ！　もう一度挑戦しよう");
    }
    else if (round.state == Round::State::Ready)
    {
        goal->SetText("移動でスタート！　金色の星を集めよう");
    }
    else if (round.protection > 0)
    {
        goal->SetText("トゲに接触！　－3 秒");
    }
    else if (round.AllStarsCollected())
    {
        goal->SetFormat("中央の師匠に届けよう！　{}", input->ButtonLabel(Button::A));
    }
    else if (round.pulse > 0)
    {
        goal->SetText("磁石発動中！　トゲも無効");
    }
    else
    {
        goal->SetText("星を全部集めて師匠へ");
    }
    hint->SetVisible(CanDeliver());
}
}
