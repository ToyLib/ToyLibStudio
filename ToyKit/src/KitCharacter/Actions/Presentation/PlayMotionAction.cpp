#include "KitCharacter/Definition/CharacterFile.h"
#include "../ActionFactories.h"
#include "KitCharacter/Actions/Combat/MeleeAction.h"
#include <cmath>

namespace toy::kit::runtime {

// 全身のモーションを一つのハンドルで管理する。再生時間はモデルの実際の進行に従う。
class PlayMotionAction final : public ActionInstance
{
public:
    explicit PlayMotionAction(std::shared_ptr<const character::MotionClips> bindings,
                              std::shared_ptr<const PlayMotionDesc> fixed = {})
        : clips(std::move(bindings)), idle(clips->at("idle")), mFixed(std::move(fixed))
    {
    }

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        const auto* player = body.MotionPlayer();
        if (!player || (mFixed ? request.motion.has_value() : !request.motion))
        {
            return false;
        }
        MotionRequest motion{};
        if (mFixed)
        {
            const auto& playback = std::get<MotionPlayback>(mFixed->mode);
            motion = {mFixed->motion, playback.blendIn, playback.blendOut, playback.loop};
        }
        else
        {
            motion = *request.motion;
        }
        if (!std::isfinite(motion.blendIn) || motion.blendIn < 0 ||
            !std::isfinite(motion.blendOut) || motion.blendOut < 0)
        {
            return false;
        }

        const auto it = clips->find(motion.name);
        if (it == clips->end())
        {
            return false;
        }
        clip = it->second;
        loop = motion.loop;
        blendOut = motion.blendOut;
        if (loop)
        {
            body.CrossFadeAnimation(clip, motion.blendIn);
        }
        else
        {
            body.PlayAnimationOnce(clip, OnceOptions{.blendIn = motion.blendIn, .blendOut = blendOut, .next = idle});
        }
        return Playing(*player);
    }

    ActionStatus Update(Character& body, float) override
    {
        const auto* player = body.MotionPlayer();
        if (!player)
        {
            return ActionStatus::Failed;
        }
        if (Playing(*player))
        {
            return ActionStatus::Running;
        }
        if (!loop && ((player->IsLooping() && player->CurrentClip() == idle) ||
                      (player->CurrentClip() == clip && player->IsFinished())))
        {
            return ActionStatus::Completed;
        }
        return ActionStatus::Cancelled;
    }

    std::string Finish(Character& body, const ActionRun& run) noexcept override
    {
        // 割り込んだ技や被弾・死亡モーションを待機で上書きしない。
        const auto* player = body.MotionPlayer();
        if (run.status == ActionStatus::Cancelled && !body.IsDodging() && !body.IsGuarding() && !body.IsDefeated() && player && Playing(*player))
        {
            body.CrossFadeAnimation(idle, blendOut);
        }
        return {};
    }

private:
    bool Playing(const AnimationPlayer& player) const
    {
        return player.CurrentClip() == clip && (loop ? player.IsLooping() : player.IsPlayingOnce());
    }
    std::shared_ptr<const character::MotionClips> clips;
    int idle;
    std::shared_ptr<const PlayMotionDesc> mFixed;
    int clip{-1};
    float blendOut{};
    bool loop{};
};

ActionSpec MakePlayMotionAction(const CharacterDesc& data)
{
    // Designer と同じ割り当てを使う。Player の明示指定は共通設定より優先する。
    auto clips = std::make_shared<const character::MotionClips>(character::ResolveMotionClips(data));
    ActionSpec spec{"PlayMotion", "Animation で割り当てたキーを単発またはループ再生する", {}};
    spec.argument = ActionArgument::Motion;
    spec.policy.channels = {"Movement"};
    spec.policy.cancelOnDamage = true;
    spec.create = [clips] { return std::make_unique<PlayMotionAction>(clips); };
    return spec;
}

ActionSpec MakeFixedPlayMotion(const CharacterDesc& data, const PlayMotionDesc& play)
{
    ActionSpec spec{play.id, play.description.empty() ? "再生 (" + play.motion + ")" : play.description, {}};
    spec.source = ActionSource::Character;
    spec.preset = "PlayMotion";
    auto clips = std::make_shared<const character::MotionClips>(character::ResolveMotionClips(data));
    if (std::holds_alternative<MotionPlayback>(play.mode))
    {
        spec.singlePlayback = !std::get<MotionPlayback>(play.mode).loop;
        spec.policy.channels = {"Movement"};
        spec.policy.cancelOnDamage = true;
        spec.create = [clips, fixed = std::make_shared<const PlayMotionDesc>(play)]
        {
            return std::make_unique<PlayMotionAction>(clips, fixed);
        };
        return spec;
    }

    // 接触判定を出さず、攻撃中の状態と開始イベントを共有する。
    AttackTiming timing{0.f, 1.f};
    timing.useHitbox = false;
    const AttackSpec attack{clips->at(play.motion), data.ResolveMotions().idle, timing, false, AnimFlags::None, true, false};
    spec.policy = {{"Movement", "UpperBody"}, 1, false, false, true};
    spec.canStart = [](const auto&, const ActionRequest& request)
    {
        return !request.motion && request.target && request.target->IsActive() &&
               !request.target->IsDefeated() && request.target->GetBodyCollider();
    };
    spec.create = [attack]
    {
        return std::make_unique<TargetedAttack>(attack);
    };
    return spec;
}
} // namespace toy::kit::runtime
