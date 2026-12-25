#include "RunScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitCore/ProjectPaths.h"
#include "SceneChecks.h"
#include "ToyKit.h"
#include "ToyLib.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include <vector>
#include <cmath>

namespace game_entry::StarRelay
{
using namespace toy::kit;

// 星とトゲの配置は MakeRunLayout、表示枠は MakeRunHud で決まります。
// まず OnLayoutLoaded で星を配置し、UpdateStars で拾い、DefineUI で個数を表示する流れを追ってみましょう。

namespace {

// まずはここで判定の広さを変えてみましょう。磁石の半径を広げると、遠くの星も引き寄せられます。
constexpr float MagnetRadius = 6.f;
constexpr float CollectRadius = 1.5f;
constexpr float SpikeRadius = 1.45f;

const Vector3 Gold(1.f, .83f, .16f);
const Vector3 Mint(.24f, 1.f, .84f);
const Vector3 Pink(1.f, .32f, .65f);
constexpr float PulseCooldownSec = 5.f;
constexpr float PulseDurationSec = 1.5f;
constexpr float HitProtectionSec = 1.3f;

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
} // namespace

void RunScene::DefineEnvironment()
{
    // 晴れた午後の光に固定し、前のシーンの曲は引き継がない。
    auto env = defaults.environment;
    env.time.hour = 14;
    env.time.minute = 43;
    env.time.scale = 0;
    env.time.running = false;
    env.lighting.sun.Position = Vector3(0, 10, -20);
    env.lighting.sun.DiffuseColor = Vector3(.8f, .8f, .8f);
    env.fog.base.MaxDist = 200.f;
    env.fog.base.MinDist = .001f;
    env.fog.base.Color = Vector3(.4f, .4f, .4f);
    SetEnvironment(std::move(env));

    auto audio = defaults.audio;
    audio.mode = BGMMode::Stop;
    SetAudio(std::move(audio));
}

SceneLayoutDesc MakeRunLayout(SceneLayoutDesc layout)
{
    // 星の高さは OnLayoutLoaded で地形に合わせる。
    auto star = [](const char* id, float x, float z) {
        return MarkerDesc{.id = id, .position = Vector3(x, 0, z), .group = "Stars"};
    };
    layout.markers.insert(layout.markers.end(), {
        star("Star01", -13,  7), star("Star02", -4,  7),
        star("Star03",   6,  6), star("Star04", 13,  2),
        star("Star05",  11, -6), star("Star06",  3, -7),
        star("Star07",  -7, -6), star("Star08", -13, -1)
    });
    layout.nameBoard = {.maxDistance = 30.f, .fadeDistance = 5.f};
    layout.grounds.push_back({.model = "ToyKit/Terrain/Field.glb"});
    layout.playArea = PlayArea{Vector3(-16, 0, -9), Vector3(16, 0, 9)};
    layout.player = PlacementDesc{.type = "Toby", .position = Vector3(0, 0, -3), .onTop = true};
    layout.npcs.push_back({.type = "Master", .rotation = Quaternion(Vector3::UnitY, Math::Pi), .onTop = true, .targetId = "Master"});
    layout.postEffect[0].effect = {toy::PostEffectType::Sepia, .3f};

    auto spike = [&](const std::string& id, Vector3 start, Vector3 end, float period,
                     float phase = MarkerRoute{}.phase) {
        layout.markers.push_back({.id = id + "A", .position = start, .group = "Spikes",
                                  .route = MarkerRoute{id + "B", period, phase}});
        layout.markers.push_back({.id = id + "B", .position = end});
    };
    spike("Spike1", Vector3(-9, 0, -7), Vector3(-9, 0, 7), 5.235988f);
    spike("Spike2", Vector3( 9, 0, -7), Vector3( 9, 0, 7), 4.188790f, 90);
    spike("Spike3", Vector3(-13, 0, 4), Vector3(13, 0, 4), 6.283185f);
    return layout;
}

CharacterDesc MakeToby(CharacterDesc toby)
{
    toby.model = "ToyKit/Models/Hero/hero_f.gltf";
    toby.markers.push_back({"Camera", {0, 2.3f, 0}});
    toby.footstepSound = "ToyKit/SE/Walk.wav";
    toby.id = "Toby";
    toby.name = "桃太郎";
    toby.body.scale = {.5f, 1.f, .4f};
    toby.vision.distance = 40;
    toby.vision.nearDistance = 20;
    toby.motions.idle = 17;
    toby.motions.flee = 11;
    toby.appearance.font = StandardUI::FontPath;
    toby.appearance.nameHeight = 3.5f;
    toby.appearance.toon = true;
    toby.appearance.contour = 1.01f;
    toby.appearance.showHpOnNameBoard = false;
    toby.role = CharacterRole::Player;
    // 非戦闘時の走りは flee を使う。死亡はクリップ 0 を明示する。
    auto& motions = toby.player ? toby.player->motions : toby.player.emplace().motions;
    motions.jump = 4;
    motions.lockOnMove = 19;
    motions.attack = 13;
    motions.hitReact = 2;
    motions.death = 0;
    return toby;
}

CharacterDesc MakeMaster(CharacterDesc master)
{
    master.model = "ToyKit/Models/RPGCharacters/Wizard.gltf";
    master.markers.push_back({"Camera", {0, 2.5f, 0}});
    master.id = "Master";
    master.name = " 師匠";
    master.body.offset = {0, .36f, -.22f};
    master.body.scale = {.37f, .86f, .46f};
    master.motions.idle = 1;
    master.motions.wander = 14;
    master.appearance.font = StandardUI::FontPath;
    master.appearance.showHpOnNameBoard = false;
    master.role = CharacterRole::NPC;
    return master;
}

// 星を集める間は師匠を配置せず、最後の星を拾ったら受け渡しへ進みます。
PhaseDocument MakeRunPhases(int starCount)
{
    PhaseDocument phases;
    phases.initial = "Collect";
    phases.phases["Collect"].transitions.push_back({"Deliver", {Events::Item::Collected, {{"itemId","Star"}}, starCount}});
    phases.phases["Deliver"].npcs["Master"] = NPCState::Present;
    return phases;
}

void RunScene::DefineWorld()
{
    RegisterPlayer(MakeToby(defaults.character));
    RegisterNPC("Master", [master = MakeMaster(defaults.character)](toy::Application* app, const Vector3& position, Prefab* player) {
        return character::CreateNPC(master, app, position, player);
    });
    auto layout = MakeRunLayout(defaults.layout);
    const auto count = std::ranges::distance(layout.Markers().Group("Stars"));
    SetPhases(MakeRunPhases(static_cast<int>(count)));
    SetLayout(std::move(layout));
}

void RunScene::ValidateLayout(const SceneLayoutDesc& scene, SceneDiagnostics& report) const
{
    // 配置の検査に加え、ゲーム中にコードから読み込む素材もチェック対象にします。
    CheckRunLayout(scene, GetTerrainArea(), report);
    if (!NPCs().contains("Master"))
    {
        report.BlockLayout("Master", "delivery NPC definition required");
    }
    const auto game = ProjectPaths::Base(report.assets);
    const auto welcome = character::BehaviorScriptPath(game, WelcomeScript);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(welcome, ec))
    {
        report.Report("StarRelay/Scenes/Delivery.cpp", "Welcome", std::string("missing script: ") + WelcomeScript);
    }
    report.Asset("StarRelay/Scenes/RunScene.cpp", "Menu", StandardUI::FontPath);
    report.Asset("StarRelay/Scenes/RunScene.cpp", "Pulse", std::string(toy::Mount::ToyKit) + "/" + PulseSound);
    report.Asset("StarRelay/Scenes/RunScene.cpp", "Hit", std::string(toy::Mount::ToyKit) + "/" + HitSound);
    report.Asset("StarRelay/Scenes/RunScene.cpp", "Collect", std::string(toy::Mount::ToyKit) + "/" + CollectSound);
}

void RunScene::ValidateHud(const HudLayoutDesc& hud, SceneDiagnostics& report) const
{
    CheckRunHud(hud, report);
}

void RunScene::OnLayoutLoaded()
{
    CreatePlayAreaBoundary(Mint);
    // MakeRunLayout の Stars グループにマーカーを 1 個足すと、必要な星も 1 個増えます。
    // X と Z はマーカーから読み、Y はその場所の地面から 1 だけ上に合わせます。
    for (const auto& marker : Markers().Group("Stars"))
    {
        auto* actor = CreateActor<toy::Actor>();
        MakeToken(*actor, Token::Star);
        actor->SetPosition(TerrainPoint(marker.position.x, marker.position.z, 1));
        stars.push_back({marker.position.x, actor});
    }
    for (const auto& route : Markers().Routes("Spikes"))
    {
        auto* actor = CreateActor<toy::Actor>();
        MakeToken(*actor, Token::Spike);
        // 1 往復で角度が 2π 進みます。配置データの周期（秒）を角速度に変換しておきます。
        spikes.push_back({actor, route.start, route.end,
                          2.f * Math::Pi / route.period, Math::ToRadians(route.phase)});
    }
    MoveSpikes();
}

void RunScene::MoveSpikes()
{
    for (const auto& spike : spikes)
    {
        // sin の範囲を −1〜1 から 0〜1 に移すと、始点と終点の間を往復する割合になります。
        const float t = .5f + .5f * std::sin(spike.angularSpeed * round.Elapsed() + spike.phase);
        const auto p = spike.start + (spike.end - spike.start) * t;
        spike.actor->SetPosition(TerrainPoint(p.x, p.z, 1));
    }
}

void RunScene::SpawnCharacters()
{
    hero = SpawnLayoutPlayer();
    if (hero)
    {
        hero->SetFootstepLoop(true);
    }
    // 師匠の近くで全ての星を持っているときだけ、受け渡しの案内と決定操作を有効にします。
    // [this] は、操作した時点のシーンの状態を読むために使います。
    RegisterNPCInteraction("Master", {
        .radius = DeliveryRadius, .prompt = ButtonLabel(toy::Button::A) + "   師匠に星を渡す",
        .available = [this] { return CanDeliver(); },
        .onInteract = [this] { Finish(); }
    });

    const auto center = TerrainPoint(0, 0);
    if (!UseFixedCamera("CameraEye", "CameraTarget"))
    {
        UseFixedCamera(center + Vector3(0, 26, -19), center);
    }
}

HudLayoutDesc MakeRunHud(HudLayoutDesc hud)
{
    // 子の位置は親パネルの左上から測る。文字は Kit 標準のフォントとサイズを使う。
    const HudWidgetStyle panel{.color = Vector3(.035f, .055f, .14f), .alpha = .92f};
    auto rect = [](float x, float y, float width, float height) {
        return toy::UILayout{.offset = Vector2(x, y), .size = Vector2(width, height)};
    };
    auto text = [](const char* id, toy::UILayout layout, HudWidgetStyle style = {}) {
        return HudSlotDesc{.id = id, .type = HudSlotType::Text, .layout = layout, .widget = style};
    };
    hud.id = RunScene::SceneID;
    hud.slots.insert(hud.slots.end(), {
        {.id = "Header", .layout = rect(0, 0, 1280, 68), .children = {
            text("Score", rect(28, 18, 470, 34), {.color = Gold}),
            text("Goal", rect(500, 18, 455, 34), {.color = Mint}),
            {.id = "Pulse", .type = HudSlotType::Gauge, .layout = rect(968, 18, 285, 32),
             .label = "磁石", .widget = HudWidgetStyle{.color = Mint}}
        }, .widget = panel},
        {.id = "Footer", .layout = rect(0, 650, 1280, 70),
         .children = {text("Controls", rect(28, 19, 1220, 34))}, .widget = panel},
        text("Deliver", rect(515, 570, 360, 40))
    });
    return hud;
}

void RunScene::DefineUI()
{
    SetHudLayout(MakeRunHud(defaults.hud));
    // HUD の ID に「何を表示するか」を結び付けます。
    // 例えば Score の関数は表示を更新するときに呼ばれ、回収済みの星と配置総数を読み取ります。
    CreateInteractionHint("Deliver");
    Hud().BindText("Score", [this](auto& score, const Vector3&) {
        score.SetFormat("STAR RELAY     星  {} / {}     残り  {:02} 秒", collected, stars.size(),
                        static_cast<int>(std::ceil(round.Remaining())));
    });
    Hud().BindGauge("Pulse", [this](HudGauge& gauge, const Vector3&) {
        const float progress = pulseCooldown.Progress();
        gauge.SetRatio(progress);
        gauge.SetText(std::to_string(static_cast<int>(100 * progress)) + "%");
    });
    Hud().BindText("Goal", [this](auto& goal, const Vector3& normal) {
        const bool timedOut = round.Status() == TimedRound::State::TimedOut;
        const bool recentlyHit = !round.Finished() && protection.IsActive();
        const auto color = (timedOut || recentlyHit) ? Pink : normal;
        if (goal.GetColor() != color)
        {
            goal.SetColor(color);
        }
        UpdateGoal(goal);
    });
    Hud().BindText("Controls", [this](auto& text, const Vector3&) {
        text.SetFormat("矢印 / 左スティック  移動     {}  磁石＋無敵     {}  ジャンプ・渡す     {}  ポーズ     トゲに触れると －3秒",
                       ButtonLabel(toy::Button::Y), ButtonLabel(toy::Button::A), ButtonLabel(toy::Button::Start));
    });
}

void RunScene::ProcessInput(const toy::InputState& input)
{
    if (LayoutBlocked() || round.Finished() || !hero)
    {
        return;
    }
    // 先に師匠への受け渡しを処理します。ここでクリアした場合、同じ入力で磁石は起動しません。
    IScene::ProcessInput(input);
}

void RunScene::ConfigureRuntime(runtime::CharacterRegistry& registry)
{
    registry.services.emplace("StarRelay.Pulse", [this](Character&, const runtime::ActionRequest&) {
        if (round.Finished() || !pulseCooldown.IsReady())
        {
            return false;
        }
        round.Start();
        pulseCooldown.Start(PulseCooldownSec);
        pulse.Start(PulseDurationSec);
        PlaySE(GetApp(), toy::Mount::ToyKit, PulseSound, {.volume = .5f});
        return true;
    });
}

void RunScene::UpdateGoal(toy::TextSpriteComponent& goal) const
{
    if (round.Finished())
    {
        if (round.Status() == TimedRound::State::Cleared)
        {
            const auto centiseconds = std::lround(round.ScoreTime() * 100);
            goal.SetFormat("お届け成功！　記録  {}.{:02} 秒", centiseconds / 100, centiseconds % 100);
        }
        else
        {
            goal.SetText("時間切れ！　もう一度挑戦しよう");
        }
        return;
    }
    if (!hero)
    {
        goal.SetText("Layout の Player 設定を確認してください");
    }
    else if (stars.empty())
    {
        goal.SetText("Layout の Stars 設定を確認してください");
    }
    else if (LayoutBlocked())
    {
        goal.SetText("Layout と Master の設定を確認してください");
    }
    else if (!round.Playing())
    {
        goal.SetText("移動でスタート！　金色の星を集めよう");
    }
    else if (protection.IsActive())
    {
        goal.SetText("トゲに接触！　－3 秒");
    }
    else if (CanDeliver())
    {
        goal.SetText("中央の師匠に届けよう！　" + ButtonLabel(toy::Button::A));
    }
    else if (pulse.IsActive())
    {
        goal.SetText("磁石発動中！　トゲも無効");
    }
    else
    {
        goal.SetText("星を全部集めて師匠へ");
    }
}

void RunScene::Update(float dt)
{
    if (LayoutBlocked() || round.Finished() || !hero)
    {
        return;
    }
    // 移動か磁石の初回使用で計測開始。Start はプレイ中に呼んでも時計をリセットしません。
    if (hero->IsMoving())
    {
        round.Start();
    }
    if (!round.Playing())
    {
        return;
    }
    round.Update(dt);
    if (round.Finished())
    {
        return Finish();
    }
    pulseCooldown.Update(dt);
    pulse.Update(dt);
    protection.Update(dt);
    MoveSpikes();

    // 同時にトゲと星に触れたときは、先にペナルティを反映します。
    const auto pos = hero->GetPosition();
    CheckSpikeHits(pos);
    if (round.Finished())
    {
        return Finish();
    }
    UpdateStars(pos, dt);
}

void RunScene::CheckSpikeHits(const Vector3& pos)
{
    if (pulse.IsActive() || protection.IsActive())
    {
        return;
    }
    for (const auto& spike : spikes)
    {
        if (!NearXZ(pos, spike.actor->GetPosition(), SpikeRadius))
        {
            continue;
        }
        round.Penalize(3);
        protection.Start(HitProtectionSec);
        PlaySE(GetApp(), toy::Mount::ToyKit, HitSound, {.volume = .6f});
        return; // トゲが重なっていても 1 回分だけ時間を引きます。
    }
}

void RunScene::UpdateStars(const Vector3& pos, float dt)
{
    for (auto& star : stars)
    {
        if (!star.actor)
        {
            continue;
        }
        auto p = star.actor->GetPosition();
        if (pulse.IsActive() && NearXZ(pos, p, MagnetRadius))
        {
            // 残りの距離の一部だけ進めます。移動率を 1 以下にすると、主人公を通り過ぎません。
            p += (pos - p) * std::min(1.f, 10 * dt);
        }
        const float bob = .2f * std::sin(static_cast<float>(round.Elapsed()) * 4 + star.initialX);
        p.y = TerrainPoint(p.x, p.z, 1.f + bob).y;
        star.actor->SetPosition(p);
        if (!NearXZ(pos, p, CollectRadius))
        {
            continue;
        }
        // 削除はフレームの後で行われます。ここで参照を空にして、同じ星を二度数えないようにします。
        star.actor->DestroyActor();
        star.actor = nullptr;
        ++collected;
        EmitSignal(Events::Item::Collected, {{"itemId","Star"}});
        PlaySE(GetApp(), toy::Mount::ToyKit, CollectSound, {.volume = .4f});
    }
}

void RunScene::UpdatePaused(float)
{
    // ポーズ中は移動の判定も止まります。ループ音だけが鳴り続けないよう、ここで止めます。
    if (hero)
    {
        hero->StopFootsteps();
    }
}

void RunScene::Finish()
{
    if (hero)
    {
        hero->StopFootsteps();
    }
    // 時間切れが確定していれば Clear() は結果を変えません。成功と失敗で同じ表示処理を使えます。
    round.Clear();
    ShowResult({.title = round.Status() == TimedRound::State::Cleared ? "CLEAR!" : "TIME UP"});
}

} // namespace game_entry::StarRelay
