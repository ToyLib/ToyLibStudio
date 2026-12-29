#pragma once

#include "KitCharacter/Combat/AttackPath.h"

#include "KitCharacter/Actions/AttackAction.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitGameplay/MovementUtil.h"
#include "Asset/Animation/AnimationClip.h"
#include "Asset/AssetManager.h"

namespace onitaiji {
namespace rt = toy::kit::runtime;

// 攻撃開始時の対象を固定し、対象が退場した場合は標準の中断処理に戻す。
class BossAttack final : public rt::ActionInstance
{
public:
    BossAttack(rt::AttackSpec attack, bool leap) : mAttack(attack), mLeap(leap) {}

    bool TryStart(toy::kit::Character& body, const rt::ActionRequest& request) override
    {
        if (!request.target || !request.target->IsActive() || request.target->IsDefeated() ||
            !mAttack.TryStart(body, request))
        {
            return false;
        }
        mTarget = request.target->GetTargetHandle();
        MarkLanding(true);
        return true;
    }

    rt::ActionStatus Update(toy::kit::Character& body, float dt) override
    {
        const auto* target = mTarget.Resolve();
        if (!target || !target->IsActive() || target->IsDefeated() || body.IsDefeated())
        {
            return rt::ActionStatus::Cancelled;
        }
        return mAttack.Update(body, dt);
    }

    std::string Finish(toy::kit::Character& body, const rt::ActionRun& run) noexcept override
    {
        MarkLanding(false);
        return mAttack.Finish(body, run);
    }

private:
    // 予告は開戦時に生成した一体の羅刹丸だけが付ける。中断時にも解除する。
    void MarkLanding(bool active)
    {
        if (mLeap)
        {
            if (auto* victim = dynamic_cast<toy::kit::Character*>(mTarget.Resolve()))
            {
                victim->SetInt("OniTaiji.LeapTarget", active ? 1 : 0);
            }
        }
    }

    rt::AttackAction mAttack;
    bool mLeap{};
    toy::kit::TargetHandle mTarget;
};

inline void RegisterBossActions(rt::CharacterRegistry& registry)
{
    const auto add = [&](std::string owner, std::string id, std::string description, std::string motion)
    {
        rt::ActionSpec spec{id, description, {}};
        spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
        spec.catalogOngoing = true;
        registry.RegisterAction(std::move(spec));
        registry.binders.emplace_back([owner, id, motion](auto& bindings, toy::Application* app, auto&, const auto& data)
        {
            const bool enemy = data.id == owner && data.role == toy::kit::CharacterRole::Enemy;
            const bool ally = owner == "Sarukichi" && data.id == "SarukichiCompanion" &&
                              data.role == toy::kit::CharacterRole::Companion &&
                              (motion == "TripleThrust" || motion == "SpinSweep");
            if ((!enemy && !ally) || !data.combat)
            {
                return rt::CharacterRegistry::Resident{};
            }
            if (ally && motion == "TripleThrust")
            {
                // 回り込む側に壁があるときは Lua 側で反転させる。
                bindings.actions.at("ToyKit.Strafe").canStart = [app](const auto& body, const rt::ActionRequest& r)
                {
                    if (!r.target)
                    {
                        return false;
                    }
                    const auto forward = DirectionTowardPointXZ(body, r.target->GetPosition());
                    const auto origin = body.GetPosition() + Vector3(0, 1, 0);
                    const auto side = Vector3(forward.z, 0, -forward.x) * r.offset.x;
                    return toy::kit::ClearAttackPath(*app, body, origin, origin + side);
                };
            }
            auto* assets = app->GetAssetManager();
            const auto [mount, path] = assets->SplitPath(data.model);
            const auto mesh = assets->GetMesh(mount, path);
            if (!mesh)
            {
                return rt::CharacterRegistry::Resident{};
            }
            const auto& clips = mesh->GetAnimationClips();
            const auto it = std::ranges::find(clips, motion, &toy::AnimationClip::mName);
            if (it == clips.end())
            {
                return rt::CharacterRegistry::Resident{};
            }
            const int clip = static_cast<int>(it - clips.begin());
            const auto& windows = data.combat->windows;
            const auto first = std::ranges::find(windows, clip, &toy::kit::HitWindow::clip);
            const bool roar = motion == "Roar";
            const bool leap = motion == "LeapSmash";
            if (!roar && first == windows.end())
            {
                return rt::CharacterRegistry::Resident{};
            }
            toy::kit::AttackTiming timing{0.f, 1.f};
            timing.useHitbox = !roar;
            if (!roar)
            {
                timing.hitStart = first->start;
                timing.hitEnd = first->end;
            }
            if (leap)
            {
                timing.attackRange = 4.f;
                timing.maxApproach = 3.f;
                timing.returnRatio = 0.f;
            }
            if (motion == "Overhead")
            {
                // 振り下ろしは棒を水平に持つので、突きよりも一歩深く踏み込む。
                timing.attackRange = 1.25f;
                timing.maxApproach = 1.f;
                timing.returnRatio = 0.f;
            }
            const rt::AttackSpec attack{clip, data.motions.idle, timing,
                                        false, toy::AnimFlags::None, true, false};
            auto& action = bindings.actions.at(id);
            action.canStart = [roar, leap](const auto& body, const rt::ActionRequest& request)
            {
                return request.target && request.target->IsActive() && !request.target->IsDefeated() &&
                       request.target->GetBodyCollider() &&
                       (roar || GetDistanceXZ(body, request.target->GetPosition()) <=
                           (leap ? 7.f : request.State().combat.attackRange));
            };
            action.create = [attack, leap]
            {
                return std::make_unique<BossAttack>(attack, leap);
            };
            return rt::CharacterRegistry::Resident{};
        });
    };
    add("Sarukichi", "OniTaiji.TripleThrust", "猿吉が正面を三度突く", "TripleThrust");
    add("Sarukichi", "OniTaiji.SpinSweep", "猿吉が棒を回して薙ぎ払う", "SpinSweep");
    add("Sarukichi", "OniTaiji.Overhead", "猿吉が一歩踏み込み棒を振り下ろす", "Overhead");
    add("Rasetsumaru", "OniTaiji.Roar", "羅刹丸が咆哮する", "Roar");
    add("Rasetsumaru", "OniTaiji.FuryCombo", "羅刹丸が三連撃を放つ", "FuryCombo");
    add("Rasetsumaru", "OniTaiji.LeapSmash", "羅刹丸が跳び込んで金棒を叩きつける", "LeapSmash");
    add("Rasetsumaru", "OniTaiji.Sweep", "羅刹丸が金棒を横に薙ぐ", "Sweep");
    add("Rasetsumaru", "OniTaiji.OverheadSmash", "羅刹丸が金棒を振り下ろす", "OverheadSmash");
}
} // namespace onitaiji
