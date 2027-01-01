#include "KitCharacter/Definition/CharacterFile.h"
#include "ActionFactories.h"
#include <cmath>

namespace toy::kit::runtime {

// 全身のモーションを一つのハンドルで管理する。再生時間はモデルの実際の進行に従う。
class PlayMotionAction final : public ActionInstance
{
public:
    explicit PlayMotionAction(std::shared_ptr<const character::MotionClips> bindings)
        : clips(std::move(bindings)), idle(clips->at("idle")) {}

    bool TryStart(Character& body, const ActionRequest& request) override
    {
        const auto* player = body.MotionPlayer();
        if (!player || !request.motion)
        {
            return false;
        }
        const auto& motion = *request.motion;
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
} // namespace toy::kit::runtime
