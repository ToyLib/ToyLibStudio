#include "OnitaijiPlayer.h"
#include "PlayerBehavior.h"
#include "FireBall.h"
#include "HealEffect.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "KitCharacter/ResidentActions.h"
#include "KitCore/Audio.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/ColliderComponent.h"

namespace onitaiji {
namespace rt = toy::kit::runtime;
namespace {
using toy::kit::Character;
using toy::kit::PlaySE;

// Individual casts end with their Action. Resources and spawned effects outlive a state.
struct PlayerState
{
    toy::Application* app;
    Character& body;
    toy::kit::character::PlayerMotions motions;
    rt::AbilityResource magic{toy::kit::ResourcePool(100), {}};
    std::vector<std::unique_ptr<FireBall>> shots;
    std::unique_ptr<HealEffect> heal;

    PlayerState(toy::Application* app, Character& body, const toy::kit::character::PlayerMotions& motions)
        : app(app), body(body), motions(motions)
    {
        body.SetAnimationSpeed(1.5f);
        body.OnDamaged().Connect([&body, death = motions.death](const auto& event) {
            if (event.remainingHp != 0) return;
            body.SetAnimationSpeed(1.f);
            body.SetAttackColliderActive(false);
            body.ReleaseTarget();
            body.PlayAnimationOnce(death, -1);
        });
    }

    void Update(float dt)
    {
        magic.cooldown.Update(dt);
        if (!body.IsDefeated())
        {
            magic.pool.Restore(4.f * dt);
            if (!body.IsHitStopping()) body.SetAnimationSpeed(1.5f);
        }
        if (heal)
        {
            heal->Update(body.GetPosition());
            if (heal->IsFinished()) heal.reset();
        }
        for (auto& shot : shots)
            if (shot->Update(dt, body.GetLockedTarget()))
                PlaySE(app, toy::Mount::ToyKit, "SE/Hit.wav", {.volume = 1.f});
        std::erase_if(shots, [](const auto& shot) { return shot->IsFinished(); });
    }
};

class SlashAction final : public rt::AttackAction
{
    PlayerState& player;
    std::shared_ptr<void> hit;
public:
    explicit SlashAction(PlayerState& p)
        : AttackAction({p.motions.attack, p.motions.idle, {.30f, .55f, 3.f, 2.5f}, true, toy::AnimFlags::Trail}),
          player(p) {}

    void OnStarted(Character& body) override
    {
        PlaySE(player.app, toy::Mount::Studio, "SE/Shake.wav", {.volume = .5f});
        hit = body.OnAttackHit().Subscribe([&body, app = player.app](const auto&) {
            body.StartHitStop(.08f);
            PlaySE(app, toy::Mount::Studio, "SE/Attack.wav", {.volume = 1.f});
        });
    }
};

constexpr toy::kit::AttackTiming castTiming{.35f, .55f, 0.f, 0.f, 1.f, false};

class HealAction final : public rt::MagicAction
{
    PlayerState& player;
public:
    explicit HealAction(PlayerState& p)
        : MagicAction({14, p.motions.idle, castTiming}, p.magic, 25.f, 4.f), player(p) {}

    void OnStarted(Character&) override
    {
        PlaySE(player.app, toy::Mount::ToyKit, "SE/Cast.wav", {.volume = .5f});
    }
    void OnActivate(Character& body) override
    {
        body.Heal(30);
        player.heal = std::make_unique<HealEffect>(player.app, body.GetPosition());
    }
};

class FireAction final : public rt::MagicAction
{
    PlayerState& player;
    uint64_t targetId = 0;
public:
    explicit FireAction(PlayerState& p)
        : MagicAction({15, p.motions.idle, castTiming, true, toy::AnimFlags::Trail}, p.magic, 10.f, 2.f),
          player(p) {}

    void OnStarted(Character& body) override
    {
        const auto* target = body.GetLockedTarget();
        targetId = toy::kit::Prefab::TargetId(target);
        toy::kit::FaceTowardPointXZ(body, target->GetCenterPosition());
        PlaySE(player.app, toy::Mount::ToyKit, "SE/FireCast.wav", {.volume = .5f});
    }
    void OnActivate(Character& body) override
    {
        const Vector3 origin = body.GetPosition() + body.GetForward() * .4f + Vector3(0, 1.6f, 0);
        // A lost or changed target means a straight shot, never a retargeted cast.
        const auto* target = body.GetLockedTarget();
        if (!targetId || toy::kit::Prefab::TargetId(target) != targetId) target = nullptr;
        Vector3 direction = target ? target->GetCenterPosition() - origin : body.GetForward();
        if (direction.LengthSq() < Math::NearZeroEpsilon) direction = body.GetForward();
        direction.Normalize();
        player.shots.push_back(std::make_unique<FireBall>(player.app, origin, direction, target, body, 25.f, 6));
    }
};

const bool published = [] {
    rt::CharacterRegistry::Publish("OniTaiji", [](auto& registry, const auto&) { RegisterPlayer(registry); });
    return true;
}();
} // namespace

void RegisterPlayer(rt::CharacterRegistry& registry, MagicObserver* hud)
{
    rt::ActionSpec select{"OniTaiji.SelectTarget", "L1 / R1 で対象切替",
        [](Character& body, const rt::ActionRequest& r) {
            toy::kit::character::SelectPlayerTarget(body, *r.input);
            return true;
        }, true, true};
    select.allowWhileBusy = true;
    registry.RegisterAction(std::move(select));
    rt::ActionSpec release{"OniTaiji.Release", "ロック解除", [](Character& body, const auto&) {
        body.ReleaseTarget();
        return true;
    }, true};
    release.allowWhileBusy = release.allowDuringHitStop = true;
    registry.RegisterAction(std::move(release));

    rt::ResidentActions<PlayerState> skills(registry);
    const rt::ActionPolicy policy{{"Movement", "UpperBody"}, 1, false, false, true};
    skills.Add<SlashAction>({.id = "OniTaiji.Slash", .description = "剣攻撃", .playerOnly = true, .policy = policy});
    skills.Add<FireAction>({.id = "OniTaiji.Fire", .description = "火球", .playerOnly = true, .policy = policy});
    skills.Add<HealAction>({.id = "OniTaiji.Heal", .description = "回復", .playerOnly = true, .policy = policy});
    skills.Install([hud](auto* app, Character& body, const auto& data) -> std::shared_ptr<PlayerState> {
        if (data.role != toy::kit::character::CharacterRole::Player) return {};
        auto player = std::make_shared<PlayerState>(app, body, data.player.motions);
        if (hud) *hud = std::shared_ptr<const rt::AbilityResource>(player, &player->magic);
        return player;
    });

    const std::vector<std::string> required{"ToyKit.Move", "ToyKit.Jump", "OniTaiji.SelectTarget",
        "OniTaiji.Release", "OniTaiji.Slash", "OniTaiji.Heal", "OniTaiji.Fire"};
    registry.RegisterBehavior<PlayerBehavior>("OniTaiji.Field", required);
    registry.RegisterBehavior<PlayerBehavior>("OniTaiji.Battle", required);
    // Keep the first attack owned by Field until its animation finishes.
    registry.conditions.emplace("OniTaiji.TargetLocked", [](const rt::Observation& o) {
        return o.body.IsTargetLocked() && !o.actionRunning && !o.body.IsAttacking();
    });
    registry.conditions.emplace("OniTaiji.TargetReleased", [](const rt::Observation& o) {
        return !o.body.IsTargetLocked() && !o.actionRunning && !o.body.IsAttacking();
    });
}

} // namespace onitaiji
