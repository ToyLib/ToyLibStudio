#pragma once

#include "ToyKit.h"
#include "PlayerActions.h"
#include "KitCharacter/CharacterRuntime.h"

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
    PlayerCombat(toy::Application* app, const toy::kit::character::PlayerMotions& motions,
                 const std::filesystem::path& assets);
    ~PlayerCombat();
    bool Attack(PlayerAction action);
    void Interrupt() noexcept;
    const auto& Mp() const { return mMp; }
    float MagicProgress() const { return mMagicCooldown.Progress(); }
    const toy::kit::Character* Body() const;


    void Start(toy::kit::Character& body);
    void Update(float dt);
private:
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

void RegisterPlayer(toy::kit::runtime::CharacterRegistry& registry, const std::filesystem::path& assets,
                    std::weak_ptr<PlayerCombat>* observer = nullptr);

} // namespace onitaiji
