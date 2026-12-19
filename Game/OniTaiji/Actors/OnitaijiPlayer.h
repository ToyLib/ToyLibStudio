#pragma once

#include "ToyKit.h"
#include "PlayerActions.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace onitaiji {

class FireBall;
class HealEffect;

// 個体ごとに一つ。状態遷移では破棄せず、Agent の終了時に通知も解除する。
class PlayerCombat
{
public:
    PlayerCombat(toy::Application* app, const toy::kit::character::PlayerMotions& motions);
    ~PlayerCombat();
    void Attack(PlayerAction action);
    const auto& Mp() const { return mMp; }
    float MagicProgress() const { return mMagicCooldown.Progress(); }
    const toy::kit::Character* Body() const;

private:
    friend class PlayerControlBehavior;
    void Start(toy::kit::Character& body);
    void Update(float dt);
    PlayerAction ReadInput(const toy::InputState& input, toy::kit::LuaBehavior* script);
    void OnDefeated();

    toy::kit::character::PlayerMotions mMotions;
    toy::kit::Character* mBody = nullptr;
    toy::kit::TargetHandle mHandle;
    std::vector<std::shared_ptr<void>> mSubscriptions;
    static constexpr float kFireHeight      = 1.6f; // 胸の高さ（仮値）
    static constexpr float kFireForwardOffset = 0.4f; // 体の前方への距離（仮値）

    void HandleAttackHit(const toy::kit::AttackHitEvent& hit);
    void HandleAttackReceived(const toy::kit::AttackReceivedEvent& hit);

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

    float mAnimationSpeed = 1.5f;
    toy::kit::ResourcePool mMp{100.f};
    toy::kit::Cooldown mMagicCooldown;
};

// 本編と PlayerTest で同じ入力と戦闘処理を生成する。Scene は HUD 用に弱参照だけを受け取る。
std::unique_ptr<toy::kit::IBehavior> MakePlayerControls(toy::Application* app,
    const toy::kit::character::PlayerControlDesc& control, std::weak_ptr<PlayerCombat>* observer = nullptr);

// 戦闘更新の所有権は初回入場で Agent に渡す。
class PlayerControlBehavior final : public toy::kit::character::PlayerLuaControls
{
public:
    explicit PlayerControlBehavior(std::shared_ptr<PlayerCombat> combat)
        : mInitial(std::move(combat)), mCombat(mInitial) {}
    void OnEnter(toy::kit::AgentContext& ctx) override;
    void OnInput(toy::kit::Prefab&, const toy::InputState& input) override;
    void OnLuaInput(toy::kit::LuaBehavior& script, toy::kit::Character&, const toy::InputState& input) override;

private:
    bool mSingle = true;
    std::shared_ptr<PlayerCombat> mInitial;
    std::weak_ptr<PlayerCombat> mCombat;
};

} // namespace onitaiji
