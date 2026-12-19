#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/NPCRegistry.h"
#include "Asset/AssetManager.h"
#include "KitCharacter/Control/PlayerControls.h"
#include "KitCharacter/Behavior/StandardPlayerBehavior.h"
#include "Camera/CameraManager.h"
#include "Camera/FollowCameraComponent.h"
#include "Camera/OrbitCameraComponent.h"

namespace toy::kit::character {

CharacterDesc MakePlayerDesc(const CharacterData& c)
{
    auto desc = MakeCharacterDesc(c);
    desc.idleClip = c.player.motions.idle;
    desc.colliderFlags = toy::C_FOOT | toy::C_BODY | toy::C_PLAYER_TEAM;
    desc.enablePlayerControl = true;
    desc.enableLockOnCombat = c.player.lockOn;
    desc.preferNearestLockOnTarget = true;
    desc.autoRetargetOnDefeat = true;
    desc.visionFilter = EnemyBodyFilter();
    desc.lockBreakDist = c.player.breakDistance;
    desc.lockLostGraceSec = c.player.lostGraceSec;
    desc.freezeCameraYInAir = true;
    desc.orbitWallCollision = c.player.orbitWallCollision;
    desc.followWallCollision = c.player.followWallCollision;
    return desc;
}

void StandardPlayerBehavior::OnStart(Prefab& prefab)
{
    mBody = static_cast<Character*>(&prefab);
    // 入力を待たずに初期姿勢を決め、モデル先頭のクリップが再生されるのを防ぐ。
    mBody->PlayAnimation(mMotions.idle);
    mBody->OnDamaged().Connect([this](const DamageEvent& e) {
        if (e.remainingHp == 0) OnDefeated();
        else OnHit();
    });
    OnPlayerStart();
}

void StandardPlayerBehavior::OnHit()
{
    mBody->SetAttackColliderActive(false);
    mBody->PlayAnimationOnce(mMotions.hitReact, mMotions.idle);
}

void StandardPlayerBehavior::OnDefeated()
{
    mBody->SetAttackColliderActive(false);
    mBody->ReleaseTarget();
    mBody->PlayAnimationOnce(mMotions.death, -1);
}

void StandardPlayerBehavior::OnInput(Prefab&, const InputState& input)
{
    StandardPlayerInput(*mBody, input, mMotions, [&] { return TryAction(input); });
}

bool StandardPlayerBehavior::TryAction(const InputState& input)
{
    if (!mCanAttack || !input.Pressed(Button::X)) return false;
    mBody->PlayAttack(mMotions.attack, mMotions.idle, {0.30f, 0.55f});
    return true;
}

std::unique_ptr<Agent<Character>> CreatePlayer(const CharacterData& c, Application* app, const AgentPlacement& placement,
                                     const PlayerBehaviorFactory& factory, bool preview)
{
    auto desc = MakePlayerDesc(c);
    std::unique_ptr<Agent<Character>> player;
    auto controls = factory ? factory(c.player, desc) : nullptr;
    if (c.behavior.machine)
    {
        const auto assets = app->GetAssetManager()->ResolvePath(toy::Mount::Assets, {});
        const auto& registry = CharacterStateRegistry::ForAssets(assets, CharacterRole::Player);
        if (!factory && registry.playerFactory) controls = registry.playerFactory(app, c.player);
        if (!controls) controls = std::make_unique<StandardPlayerBehavior>(c.player.motions, c.hasCombat);
        auto states = BuildCharacterStates(c, nullptr, assets, registry, preview, std::move(controls));
        player = std::make_unique<Agent<Character>>(app, placement, std::move(states), desc);
    }
    else
    {
        if (!factory) controls = std::make_unique<StandardPlayerBehavior>(c.player.motions, c.hasCombat);
        player = std::make_unique<Agent<Character>>(app, placement, std::move(controls), desc);
    }
    auto& body = player->GetBody();
    BindPlayerCamera(app, body);
    return player;
}

void BindPlayerCamera(Application* app, Character& body)
{
    // 操作を差し替えた場合も、ロック状態に連動してカメラを切り替える。
    body.OnPlayModeChanged().Connect([app, &body](const PlayModeEvent& e)
    {
        if (!body.AutoCameraEnabled()) return;
        auto* cameras = app->GetCameraManager();
        if (e.locked)
        {
            if (auto* camera = body.GetFollowCamera()) cameras->Activate(camera->Handle());
        }
        else
        {
            if (auto* camera = body.GetOrbitCamera()) cameras->Activate(camera->Handle());
        }
    });
}

} // namespace toy::kit::character
