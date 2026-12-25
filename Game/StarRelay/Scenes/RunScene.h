#pragma once

#include "ToyKit.h"
#include <vector>

namespace game_entry::StarRelay {

toy::kit::CharacterDesc MakeToby(toy::kit::CharacterDesc initial = {});
toy::kit::CharacterDesc MakeMaster(toy::kit::CharacterDesc initial = {});
toy::kit::SceneLayoutDesc MakeRunLayout(toy::kit::SceneLayoutDesc initial = {});
toy::kit::PhaseDocument MakeRunPhases(int starCount);
toy::kit::HudLayoutDesc MakeRunHud(toy::kit::HudLayoutDesc initial = {});

// 配達で使うキャラクターの定義。磁石の実行時サービスは RunScene から受け取る。
class Delivery final : public toy::kit::CharacterModule
{
    void RegisterActions() override;
    void RegisterBehaviors() override;
    void RegisterConditions() override;
    void RegisterStates() override;
};

// 配達ステージの開始から終了まで、登場人物とゲームの進行を管理する。
class RunScene final : public toy::kit::IScene
{
public:
    explicit RunScene(toy::kit::ProjectDefaults initial = {}) : defaults(std::move(initial)) {}

    // シーン登録と HUD の ID に使う名前です。
    static constexpr auto SceneID = "Run";
    const char* GetSceneID() const override { return SceneID; }

private:
    toy::kit::ProjectDefaults defaults;
    friend struct RelayProbe;
    struct Star
    {
        float initialX; // 磁石で動いた後も、星ごとの揺れのタイミングを保ちます。
        toy::Actor* actor = nullptr;
    };
    struct Patrol
    {
        toy::Actor* actor;
        Vector3 start, end;
        float angularSpeed, phase; // 角速度はラジアン毎秒、開始角はラジアンです。
    };
    std::vector<Star> stars;
    std::vector<Patrol> spikes;
    toy::kit::Character* hero = nullptr;
    // 磁石の再使用待ち、磁石の効果、被弾後の無敵を別々に数えます。
    toy::kit::Cooldown pulseCooldown, pulse, protection;
    size_t collected = 0;
    static constexpr float TimeLimit = 25.f;
    toy::kit::TimedRound round{TimeLimit};

    void DefineEnvironment() override;
    void DefineWorld() override;
    void ValidateLayout(const toy::kit::SceneLayoutDesc& scene, toy::kit::SceneDiagnostics& report) const override;
    void ValidateHud(const toy::kit::HudLayoutDesc& hud, toy::kit::SceneDiagnostics& report) const override;
    void OnLayoutLoaded() override;
    void MoveSpikes();
    void CheckSpikeHits(const Vector3& pos);
    void UpdateStars(const Vector3& pos, float dt);
    // 師匠との距離は RegisterNPCInteraction の radius で判定します。
    bool CanDeliver() const { return round.Playing() && !stars.empty() && collected == stars.size(); }

    void ConfigureRuntime(toy::kit::runtime::CharacterRegistry&) override;
    void SpawnCharacters() override;
    void DefineUI() override;
    void ProcessInput(const toy::InputState& input) override;
    void UpdateGoal(toy::TextSpriteComponent& goal) const;
    void Update(float dt) override;
    void UpdatePaused(float) override;
    void Finish();
};

} // namespace game_entry::StarRelay
