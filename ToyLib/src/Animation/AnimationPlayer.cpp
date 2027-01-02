#include "Animation/AnimationPlayer.h"
#include "Asset/Geometry/Mesh.h"

#include <algorithm>
#include <cmath>     // std::fmod
#include <utility>
#include <limits>

namespace toy {

namespace
{
    // 再生秒数を 1 周の範囲 [0, duration) に収める。長さ 0 のクリップは常に先頭を評価する。
    float LoopTime(float seconds, float duration)
    {
    if (duration <= 0.0f || seconds <= 0.0f)
    {
        return 0.0f;
    }
    const float time = std::fmod(seconds, duration);
        // 例: 0.5 秒を 0.1 秒で割ると丸め誤差で終端直前になる。
        const float tolerance = duration * std::numeric_limits<float>::epsilon();
        return duration - time <= tolerance ? 0.0f : time;
    }

    const AnimationTransition* FindTransition(const std::vector<AnimationTransition>& rules, int from, int to)
    {
        for (const auto& rule : rules)
        {
            if (rule.from == from && rule.to == to && std::isfinite(rule.blendSec) &&
                rule.blendSec >= 0.f)
            {
                return &rule;
            }
        }
        return nullptr;
    }

    // Keep one exact loop sample per simulation thread. Never retain a Mesh or
    // expose a shared palette: trails and interrupted fades use the player's copy.
    struct LoopSample
    {
        std::weak_ptr<Mesh> mesh;
        uint32_t revision{};
        int clip{-1};
        float time{};
        std::string fixedNode;
        LocalPose pose;
        SkinningPalette palette;
    };

} // namespace

void PoseBlender::Mix(LocalPose& pose, const LocalPose& target, float weight)
{
    if (pose.size() != target.size() || weight <= 0.f)
    {
        return;
    }
    if (weight >= 1.f)
    {
        pose = target;
        return;
    }
    for (size_t i = 0; i < pose.size(); ++i)
    {
        auto& a = pose[i];
        const auto& b = target[i];
        if (!a.animated && !b.animated)
        {
            continue;
        }
        a.position = Vector3::Lerp(a.position, b.position, weight);
        a.rotation = Quaternion::Slerp(a.rotation, b.rotation, weight);
        a.scale = Vector3::Lerp(a.scale, b.scale, weight);
        a.animated = true;
    }
}

AnimationPlayer::AnimationPlayer(std::shared_ptr<Mesh> mesh)
    : mMesh(std::move(mesh))
{
}

bool AnimationPlayer::Valid(int clip) const
{
    return mMesh && clip >= 0 && size_t(clip) < mMesh->GetAnimationClips().size();
}

int AnimationPlayer::Find(std::string_view name) const
{
    if (!mMesh || name.empty())
    {
        return -1;
    }
    const auto& clips = mMesh->GetAnimationClips();
    for (size_t i = 0; i < clips.size(); ++i)
    {
        if (clips[i].mName == name)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void AnimationPlayer::Seek(float seconds)
{
    if (!Valid(mState.clip) || !std::isfinite(seconds))
    {
        return;
    }
    const auto& clip = mMesh->GetAnimationClips()[mState.clip];
    const float length = clip.mDurationSeconds;
    mFade = {};
    mState.time = std::clamp(seconds, 0.f, length);
    mState.progress = length > 0.f ? mState.time / length : 0.f;
    mState.finished = !mState.loop && mState.time >= length;
    // ループ中でもスライダー右端では最終キーを評価する。巻き戻しは再生再開時に行う。
    const auto& rig = mMesh->Rig();
    AnimationSampler::SampleClip(rig, clip, mState.time, mFixedNode.empty() ? nullptr : &mFixedNode, mPose);
    SkeletonEvaluator::Evaluate(rig, mPose, mPalette);
    mRevision = mMesh->GetPoseRevision();
}

void AnimationPlayer::SetSpeed(float speed)
{
    if (std::isfinite(speed) && speed >= 0.f)
    {
        mSpeed = speed;
    }
}

void AnimationPlayer::SetTransitions(const std::vector<AnimationTransition>& transitions)
{
    mTransitions = transitions;
}

void AnimationPlayer::SetClipSpeeds(const std::map<int, float>& speeds)
{
    mClipSpeeds = speeds;
}

float AnimationPlayer::ClipSpeed(int clip) const
{
    const auto it = mClipSpeeds.find(clip);
    if (it != mClipSpeeds.end() && std::isfinite(it->second) && it->second > 0.f)
    {
        return it->second;
    }
    return 1.f;
}

void AnimationPlayer::Start(int clip, bool loop, int next, AnimFlags flags)
{
    mState = {};
    mState.clip = clip;
    mState.loop = loop;
    mState.next = next;
    mState.flags = flags;
    mPaused = false;
    mFade = {};
}

void AnimationPlayer::Play(int clip, AnimFlags flags)
{
    if (!Valid(clip))
    {
        return;
    }
    if (mState.clip == clip && mState.loop && !mPaused)
    {
        mState.flags = flags;
        return;
    }
    BeginFade(clip, true, -1, flags, 0.f);
}

void AnimationPlayer::PlayOnce(int clip, int next, AnimFlags flags)
{
    PlayOnce(clip, OnceOptions{.next = next}, flags);
}

void AnimationPlayer::PlayOnce(int clip, OnceOptions options, AnimFlags flags)
{
    if (!Valid(clip) || !std::isfinite(options.blendIn) || !std::isfinite(options.blendOut))
    {
        return;
    }
    const int next = options.next.value_or(LoopClip());
    BeginFade(clip, false, Valid(next) ? next : -1, flags, options.blendIn);
    if (Valid(next) && options.blendOut > 0.f)
    {
        mState.blendOut = options.blendOut;
    }
}

void AnimationPlayer::CrossFade(int clip, float duration, AnimFlags flags)
{
    if (!Valid(clip) || !std::isfinite(duration))
    {
        return;
    }
    if (duration < .0001f || !Valid(mState.clip))
    {
        Play(clip, flags);
        return;
    }
    if (clip == mState.clip && mState.loop)
    {
        mState.flags = flags;
        Resume();
        return;
    }
    BeginFade(clip, true, -1, flags, duration);
}

void AnimationPlayer::BeginFade(int clip, bool loop, int next, AnimFlags flags, float duration)
{
    if (const auto* rule = FindTransition(mTransitions, mState.clip, clip))
    {
        duration = rule->blendSec;
    }
    if (duration <= 0.f || !Valid(mState.clip))
    {
        Start(clip, loop, next, flags);
        return;
    }
    // 割り込み時は直前に描画した混合姿勢を固定し、遷移を重ねてもバッファ数を一定にする。
    Fade fade;
    fade.source = mState.clip;
    fade.sourceTime = mState.time;
    fade.sourceSpeed = ClipSpeed(mState.clip);
    fade.duration = duration;
    fade.frozen = (mFade.source >= 0 || !mState.loop) && !mPose.empty()
                  && mRevision == mMesh->GetPoseRevision();
    if (fade.frozen)
    {
        mSource = mPose;
    }
    Start(clip, loop, next, flags);
    mFade = fade;
}

// 再生時刻を進め、ループやクリップの切り替えを考慮してこのフレームの姿勢を更新する。
void AnimationPlayer::Update(float dt)
{
    if (!mMesh || mPaused || !std::isfinite(dt) || dt < 0.f)
    {
        return;
    }
    const auto revision = mMesh->GetPoseRevision();
    if (mRevision && mRevision != revision)
    {
        mFade = {};
    }
    if (mRevision == revision && (mState.finished || !Valid(mState.clip)))
    {
        return;
    }
    mRevision = revision;
    const auto& rig = mMesh->Rig();
    if (!Valid(mState.clip))
    {
        mPose.clear();
        SkeletonEvaluator::Evaluate(rig, mPose, mPalette);
        return;
    }

    const auto& clips = mMesh->GetAnimationClips();
    const auto* fixed = mFixedNode.empty() ? nullptr : &mFixedNode;
    // 通常はフレーム開始時、単発終了時だけ終端の時刻で混合する。
    const auto applyFade = [&](float offset) {
        if (!Valid(mFade.source))
        {
            return;
        }
        const float elapsed = mFade.elapsed + offset;
        if (elapsed >= mFade.duration)
        {
            mFade = {};
            return;
        }
        if (!mFade.frozen)
        {
            const auto& source = clips[mFade.source];
            const float time = LoopTime(mFade.sourceTime + offset * mSpeed * mFade.sourceSpeed, source.mDurationSeconds);
            AnimationSampler::SampleClip(rig, source, time, fixed, mSource);
        }
        mFade.weight = elapsed / mFade.duration;
        PoseBlender::Mix(mPose, mSource, 1.f - mFade.weight);
    };
    float step = dt * Speed();
    float fadeStep = dt;
    const float duration = clips[mState.clip].mDurationSeconds;
    if (!mState.loop && (mState.finished || mState.time + step >= duration))
    {
        if (Valid(mState.next))
        {
            // 復帰開始と同時に攻撃判定と残像の記録を終える。
            // 単発の終端を固定し、復帰中に先頭へ巻き戻さない。
            const auto* transition = FindTransition(mTransitions, mState.clip, mState.next);
            const float out = transition ? transition->blendSec : mState.blendOut;
            if (out > 0.f)
            {
                AnimationSampler::SampleClip(rig, clips[mState.clip], duration, fixed, mPose);
                applyFade(dt);
            }
            BeginFade(mState.next, true, -1, AnimFlags::None, out);
            fadeStep = 0.f;
            step = 0.f; // 復帰先の先頭を評価し、直前の単発再生の時間を持ち越さない。
        }
        else
        {
            mFade = {};
            mState.time = duration;
            mState.finished = true;
            mState.flags = AnimFlags::None;
        }
    }
    // 通常再生はフレーム開始時刻を評価する。速度は今回の増分だけに適用する。
    const auto& clip = clips[mState.clip];
    const float length = clip.mDurationSeconds;
    const float time = mState.loop ? LoopTime(mState.time, length) : mState.time;
    mState.progress = mState.finished ? 1.f : (length > 0.f ? time / length : 0.f);
    if (mState.loop && mFade.source < 0)
    {
        static thread_local LoopSample last;
        if (last.clip == mState.clip && last.time == time && last.revision == revision &&
            last.fixedNode == mFixedNode && last.mesh.lock() == mMesh)
        {
            mPose = last.pose;
            mPalette = last.palette;
        }
        else
        {
            AnimationSampler::SampleClip(rig, clip, time, fixed, mPose);
            SkeletonEvaluator::Evaluate(rig, mPose, mPalette);
            last.pose = mPose;
            last.palette = mPalette;
            last.fixedNode = mFixedNode;
            last.clip = mState.clip;
            last.time = time;
            last.revision = revision;
            last.mesh = mMesh;
        }
    }
    else
    {
        AnimationSampler::SampleClip(rig, clip, time, fixed, mPose);
        applyFade(0.f);
        if (mFade.source >= 0)
        {
            mFade.sourceTime += fadeStep * mSpeed * mFade.sourceSpeed;
            mFade.elapsed += fadeStep;
        }
        SkeletonEvaluator::Evaluate(rig, mPose, mPalette);
    }
    if (!mState.finished)
    {
        mState.time = mState.loop ? LoopTime(time + step, length) : time + step;
    }
}
} // namespace toy
