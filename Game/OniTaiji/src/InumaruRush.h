#pragma once
#include "Audio/CombatSound.h"
#include "KitCharacter/Combat/AttackPath.h"
#include "KitGameplay/Cooldown.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitGameplay/MovementUtil.h"

namespace onitaiji {
namespace rt = toy::kit::runtime;

// KitGear/Scripts/Behaviors/Inumaru_Battle.lua が ctx:request で突進を要求する。
// ToyKit の ActionController が要求ごとに生成し、TryStart → Update → Finish の順に呼ぶ。
class InumaruRush final : public rt::ActionInstance
{
    bool mGuard{};
    std::shared_ptr<toy::kit::Cooldown> mCooldown;
    Vector3 mDirection{};
    float mDistance{};
    int clip;
    toy::kit::TargetHandle target;
    std::shared_ptr<void> hit;
    float remaining{0.8f};
    bool landed{};

public:
    explicit InumaruRush(int run) : clip(run) {}
    InumaruRush(int run, std::shared_ptr<toy::kit::Cooldown> cooldown)
        : mGuard(true), mCooldown(std::move(cooldown)), clip(run) {}

    bool TryStart(toy::kit::Character& body, const rt::ActionRequest& request) override
    {
        if (!request.target || !request.target->IsActive() || request.target->IsDefeated())
        {
            return false;
        }
        // 要求中だけ有効な参照を保持せず、次の Update からはハンドルで対象を引き直す。
        target = request.target->GetTargetHandle();
        FaceTowardPointXZ(body, request.target->GetPosition());
        body.PlayAnimation(clip);
        if (auto* actor = body.GetActorHandle().Resolve())
        {
            sound::kRush.PlayAt(actor->GetApp(), body.GetPosition());
        }
        if (mGuard)
        {
            mCooldown->Start(4.f);
            mDirection = DirectionTowardPointXZ(body, request.target->GetPosition());
            mDistance = GetDistanceXZ(body, request.target->GetPosition()) - 1.5f;
            body.SetAttackColliderActive(true, toy::Knockback{false, 0.f, 0.f});
        }
        else
        {
            body.SetAttackColliderActive(true, toy::Knockback{true, 8.f, 0.4f});
        }
        hit = body.OnAttackHit().Subscribe([this, &body](const auto&) {
            // 次の Update を待たずに攻撃判定を切り、連続命中を防ぐ。
            landed = true;
            body.SetAttackColliderActive(false);
        });
        return true;
    }

    rt::ActionStatus Update(toy::kit::Character& body, float dt) override
    {
        if (landed || remaining <= 0)
        {
            return rt::ActionStatus::Completed;
        }
        auto* victim = target.Resolve();
        if (!victim || !victim->IsActive() || victim->IsDefeated())
        {
            return rt::ActionStatus::Cancelled;
        }
        if (mGuard)
        {
            // 味方は狙った方向へ直進し、壁にぶつかった時点で判定を閉じる。
            const float step = std::min(mDistance, 18.f * dt);
            mDistance -= step;
            if (step <= 0.f || !body.WalkToward(body.GetPosition() + mDirection * step, 18.f, dt))
            {
                body.SetAttackColliderActive(false);
                return rt::ActionStatus::Completed;
            }
            return rt::ActionStatus::Running;
        }
        const auto goal = victim->GetPosition();
        if (GetDistanceXZ(body, goal) <= 1.5f)
        {
            return rt::ActionStatus::Completed;
        }
        FaceTowardPointXZ(body, goal);
        MoveTowardPointXZ(body, goal, 24.f, std::min(dt, remaining), 1.5f);
        remaining -= dt;
        return rt::ActionStatus::Running;
    }

    std::string Finish(toy::kit::Character& body, const rt::ActionRun&) noexcept override
    {
        // 完了と中断のどちらでも購読を解除し、命中前に終了した場合も攻撃判定を切る。
        hit.reset();
        body.SetAttackColliderActive(false);
        return {};
    }
};

inline void RegisterInumaruRush(rt::CharacterRegistry& registry)
{
    // GameApp.cpp で登録したモジュールを ToyKit が組み込むとき、Lua から指定できる ID と実行条件を登録する。
    rt::ActionSpec rush{"OniTaiji.InumaruRush", "突進して最初に命中した相手を吹き飛ばす", {}};
    rush.policy = {{"Movement", "UpperBody"}, 1, false, false, true, 0.8f};
    rush.catalogOngoing = true;
    registry.RegisterAction(std::move(rush));
    rt::ActionSpec guard{"OniTaiji.GuardRush", "仲間の犬丸が直進し、敵を押し出さずに迎撃する", {}};
    guard.policy = {{"Movement", "UpperBody"}, 1, false, false, true, .42f};
    guard.catalogOngoing = true;
    registry.RegisterAction(std::move(guard));
    registry.binders.emplace_back([](auto& bindings, toy::Application* app, auto&, const auto& data)
    {
        if (data.id != "InumaruCompanion" || data.role != toy::kit::CharacterRole::Companion)
        {
            return rt::CharacterRegistry::Resident{};
        }
        auto cooldown = std::make_shared<toy::kit::Cooldown>();
        auto& action = bindings.actions.at("OniTaiji.GuardRush");
        action.canStart = [app, cooldown](const auto& body, const rt::ActionRequest& request)
        {
            const auto* target = request.target;
            if (cooldown->IsActive() || !body.IsMovable() || !target || target->IsDefeated() || !target->IsActive())
            {
                return false;
            }
            const float distance = GetDistanceXZ(body, target->GetPosition());
            const Vector3 height(0, 1, 0);
            return distance >= 4.f && distance <= 9.f &&
                   toy::kit::ClearAttackPath(*app, body, body.GetPosition() + height, target->GetPosition() + height);
        };
        action.create = [clip = data.motions.chase, cooldown]
        {
            return std::make_unique<InumaruRush>(clip, cooldown);
        };
        return rt::CharacterRegistry::Resident{cooldown, [cooldown](float dt)
        {
            cooldown->Update(dt);
        }};
    });
    // CharacterRuntime の構築時に個体の追跡モーションを取得する。犬丸の設定は
    // KitGear/Characters/Inumaru.json の motions.chase にある。
    registry.binders.emplace_back([](auto& bindings, auto*, auto&, const auto& data)
    {
        if (data.id != "Inumaru" || data.role != toy::kit::CharacterRole::Enemy)
        {
            return rt::CharacterRegistry::Resident{};
        }
        bindings.actions.at("OniTaiji.InumaruRush").create = [clip = data.motions.chase]
        {
            return std::make_unique<InumaruRush>(clip);
        };
        return rt::CharacterRegistry::Resident{};
    });
}
} // namespace onitaiji
