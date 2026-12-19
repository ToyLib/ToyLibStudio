#pragma once

#include "ToyKit.h"
#include "PlayerActions.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace onitaiji {

class FireBall;
class HealEffect;

// 移動と初期姿勢を ToyKit に任せ、L2 を使う攻撃、魔法 を管理する。
class PlayerControlBehavior : public toy::kit::character::StandardPlayerBehavior
{
public:
    PlayerControlBehavior(toy::Application* app, const toy::kit::character::PlayerMotions& motions);
    ~PlayerControlBehavior() override;
    const auto& Mp() const { return mMp; }
    float MagicProgress() const { return mMagicCooldown.Progress(); }

    void OnUpdate(toy::kit::Prefab& body, float deltaTime) override;
    void OnInput(toy::kit::Prefab& body, const toy::InputState& state) override;

private:
    void OnPlayerStart() override;
    void OnHit() override {} // 被弾だけでは詠唱や攻撃を中断しない。
    void OnDefeated() override;

    static constexpr float kFireHeight      = 1.6f; // 胸の高さ（仮値）
    static constexpr float kMaxMp           = 100.0f; // MP 関連はすべて仮値
    static constexpr float kFireForwardOffset = 0.4f; // 体の前方への距離（仮値）

    void HandleAttackHit(const toy::kit::AttackHitEvent& hit);
    void HandleAttackReceived(const toy::kit::AttackReceivedEvent& hit);

    void Attack(PlayerAction action);
    void CastHealNow(int amount);
    void ShootFireBall(float speed, int damage);
    using Reaction = toy::kit::LuaBehavior::Reaction;
    using Sound = toy::kit::LuaBehavior::Sound;
    Reaction React(const char* event, std::initializer_list<int> args = {}, Sound fallback = {"", 1.f});

    toy::Application* mApp;
    toy::kit::LuaBehavior mScript;
    SpellRequests mSpells;

    std::vector<std::unique_ptr<FireBall>> mFireBalls;
    uint64_t mCastTargetId  = 0;

    std::unique_ptr<HealEffect> mHealEffect;

    toy::kit::ResourcePool mMp{kMaxMp};
    toy::kit::Cooldown mMagicCooldown;
};

} // namespace onitaiji
