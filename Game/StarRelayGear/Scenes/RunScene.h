#pragma once

#include "KitCharacter/CharacterRuntime.h"
#include "SceneChecks.h"
#include "ToyKit.h"
#include "ToyLib.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include <vector>
#include <cmath>

namespace game_entry { struct RelayProbe; }

namespace game_entry::StarRelayGear
{
using namespace toy::kit;

// Layout で保存した Stars が OnLayoutLoaded で実体になり、UpdateStars で回収されます。
// MagnetRadius は引き寄せを始める距離、CollectRadius は星を取得する距離です。
inline constexpr float MagnetRadius = 6.f;
inline constexpr float CollectRadius = 1.5f;
inline constexpr float SpikeRadius = 1.45f;

inline const Vector3 Gold(1.f, .83f, .16f);
inline const Vector3 Mint(.24f, 1.f, .84f);
inline const Vector3 Pink(1.f, .32f, .65f);
inline constexpr float PulseCooldownSec = 5.f;
inline constexpr float PulseDurationSec = 1.5f;
inline constexpr float HitProtectionSec = 1.3f;

// 星とトゲの形を作ります。ゲームのルールを先に読みたいときは、この関数は飛ばして構いません。
// 外側の頂点と内側の頂点を交互に並べ、中心と隣り合う 2 点を結ぶと、三角形が 1 枚できます。
enum class Token { Star, Spike };

inline void MakeToken(toy::Actor& actor, Token token)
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

// ToyKit がシーンの準備や更新に合わせて override の付いた関数を呼びます。
class RunScene final : public toy::kit::IScene
{
public:
    // シーン登録と HUD の ID に使う名前です。
    static constexpr auto SceneID = "Run";
    RunScene() : IScene(SceneID) {}

private:
    void DefineUI() override;
    friend struct game_entry::RelayProbe;
    struct Star
    {
        float initialX{}; // 磁石で動いた後も、星ごとの揺れのタイミングを保ちます。
        toy::Actor* actor{};
    };
    struct Patrol
    {
        toy::Actor* actor{};
        Vector3 start{}, end{};
        float angularSpeed{}, phase{}; // 角速度はラジアン毎秒、開始角はラジアンです。
    };
    std::vector<Star> stars;
    std::vector<Patrol> spikes;
    toy::kit::Character* hero{};
    // 磁石の再使用待ち、磁石の効果、被弾後の無敵を別々に数えます。
    toy::kit::Cooldown pulseCooldown, pulse, protection;
    size_t collected{};
    static constexpr float TimeLimit = 25.f;
    toy::kit::TimedRound round{TimeLimit};

    void ValidateLayout(const toy::kit::SceneLayoutDesc& scene, toy::kit::SceneDiagnostics& report) const override;
    void ValidateHud(const toy::kit::HudLayoutDesc& hud, toy::kit::SceneDiagnostics& report) const override;
    void OnLayoutLoaded() override;
    void MoveSpikes();
    void CheckSpikeHits(const Vector3& pos);
    void UpdateStars(const Vector3& pos, float dt);
    // ここでは時間と星の数を確認します。師匠との距離は SpawnCharacters で指定した radius で判定します。
    bool CanDeliver() const { return round.Playing() && !stars.empty() && collected == stars.size(); }

    void ConfigureRuntime(toy::kit::runtime::CharacterRegistry&) override;
    void SpawnCharacters() override;
    void ProcessInput(const toy::InputState& input) override;
    void UpdateGoal(toy::TextSpriteComponent& goal) const;
    void Update(float dt) override;
    void UpdatePaused(float) override;
    void Finish();
};

inline void RunScene::ValidateLayout(const SceneLayoutDesc& scene, SceneDiagnostics& report) const
{
    // 配置の検査に加え、ゲーム中にコードから読み込む素材もチェック対象にします。
    CheckRunLayout(scene, GetTerrainArea(), report);
    if (!NPCs().contains("Master"))
    {
        report.BlockLayout("Master", "delivery NPC definition required");
    }
    report.Asset("StarRelayGear/Scenes/RunScene.h", "Menu", StandardUI::FontPath);
    report.Asset("StarRelayGear/Scenes/RunScene.h", "Pulse", std::string(toy::Mount::ToyKit) + "/" + PulseSound);
    report.Asset("StarRelayGear/Scenes/RunScene.h", "Hit", std::string(toy::Mount::ToyKit) + "/" + HitSound);
    report.Asset("StarRelayGear/Scenes/RunScene.h", "Collect", std::string(toy::Mount::ToyKit) + "/" + CollectSound);
}

inline void RunScene::ValidateHud(const HudLayoutDesc& hud, SceneDiagnostics& report) const
{
    CheckRunHud(hud, report);
}

inline void RunScene::OnLayoutLoaded()
{
    CreatePlayAreaBoundary(Mint);
    // Layout の Stars グループにマーカーを 1 個足すと、必要な星も 1 個増えます。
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

inline void RunScene::MoveSpikes()
{
    for (const auto& spike : spikes)
    {
        // sin の範囲を −1〜1 から 0〜1 に移すと、始点と終点の間を往復する割合になります。
        const float t = .5f + .5f * std::sin(spike.angularSpeed * round.Elapsed() + spike.phase);
        const auto p = spike.start + (spike.end - spike.start) * t;
        spike.actor->SetPosition(TerrainPoint(p.x, p.z, 1));
    }
}

inline void RunScene::SpawnCharacters()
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

inline void RunScene::DefineUI()
{
    // HUD Designer で設定した KitGear/HUDs/Run.json の ID と表示値を結び付けます。
    // 例えば Score の関数は表示を更新するときに呼ばれ、回収済みの星と配置総数を読み取ります。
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

inline void RunScene::ProcessInput(const toy::InputState& input)
{
    if (LayoutBlocked() || round.Finished() || !hero)
    {
        return;
    }
    // ToyKit は A ボタンで師匠に渡せるかを先に確認します。渡せたら同じ入力でジャンプや磁石は発動しません。
    IScene::ProcessInput(input);
}

inline void RunScene::ConfigureRuntime(runtime::CharacterRegistry& registry)
{
    // Toby.json の ApplyEffect が参照するサービスです。Courier.lua からの要求をここで判定します。
    // 待ち時間中は false を返し、残り時間も効果音も更新しません。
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

inline void RunScene::UpdateGoal(toy::TextSpriteComponent& goal) const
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

inline void RunScene::Update(float dt)
{
    if (LayoutBlocked() || round.Finished() || !hero)
    {
        return;
    }
    // dt は今回の更新で進める秒数です。移動か磁石で計測を始め、以降は Start を呼んでも時計は戻りません。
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

inline void RunScene::CheckSpikeHits(const Vector3& pos)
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

inline void RunScene::UpdateStars(const Vector3& pos, float dt)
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
        // 各回収の通知と、フェーズを進める全回収の通知を区別します。
        EmitSignal(Events::Item::Collected, {{"itemId","Star"}});
        // KitGear/Scenes/Run/Phases.json がこの合図で Deliver に入り、Master が登場します。
        if (collected == stars.size())
        {
            EmitSignal("StarRelayGear.AllStarsCollected");
        }
        PlaySE(GetApp(), toy::Mount::ToyKit, CollectSound, {.volume = .4f});
    }
}

inline void RunScene::UpdatePaused(float)
{
    // ポーズ中は移動の判定も止まります。ループ音だけが鳴り続けないよう、ここで止めます。
    if (hero)
    {
        hero->StopFootsteps();
    }
}

inline void RunScene::Finish()
{
    if (hero)
    {
        hero->StopFootsteps();
    }
    // 時間切れが確定していれば Clear() は結果を変えません。成功と失敗で同じ表示処理を使えます。
    round.Clear();
    ShowResult({.title = round.Status() == TimedRound::State::Cleared ? "CLEAR!" : "TIME UP"});
}

} // namespace game_entry::StarRelayGear
