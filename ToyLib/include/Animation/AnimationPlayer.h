#pragma once

#include "Animation/AnimFlags.h"
#include "Animation/Skeleton.h"
#include <memory>
#include <optional>
#include <string_view>

namespace toy {
class Mesh;

// 秒数は再生速度に依存しない。next の省略は元のループ、-1 は終端保持。
struct OnceOptions
{
    float blendIn = 0.f;
    float blendOut = 0.f;
    std::optional<int> next = std::nullopt;
};

struct PlaybackState
{
    int clip = 0;
    int next = -1;
    float time = 0.f;
    float progress = 0.f;
    float blendOut = 0.f;
    bool loop = true;
    bool finished = false;
    AnimFlags flags = AnimFlags::None;
};

struct PoseBlender
{
    static void Mix(LocalPose& pose, const LocalPose& target, float weight);
};

// 再生中のクリップと再生位置を管理し、時刻に対応する骨格の姿勢を求める。
class AnimationPlayer
{
public:
    explicit AnimationPlayer(std::shared_ptr<Mesh> mesh);
    void Update(float deltaTime);
    void Play(int clip, AnimFlags flags = AnimFlags::None);
    // PlayOnce(clip) は最後の姿勢を保つ。次にループ再生する番号を指定すると終了時に切り替える。
    void PlayOnce(int clip, int next = -1, AnimFlags flags = AnimFlags::None);
    // PlayOnce(clip, OnceOptions{}) は元のループに戻る。入るときと戻るときの補間秒数を個別に設定できる。
    void PlayOnce(int clip, OnceOptions options, AnimFlags flags = AnimFlags::None);
    void CrossFade(int clip, float duration, AnimFlags flags = AnimFlags::None);
    void FixTranslation(std::string node)
    {
        if (mFixedNode == node)
        {
            return;
        }
        mFixedNode = std::move(node);
        mRevision = 0;
    }
    // 再生・一時停止を維持し、現在のクリップを指定秒数の姿勢に切り替える。ブレンドは終了。
    void Seek(float seconds);
    void SetSpeed(float speed);
    void Pause() { mPaused = true; }
    void Resume() { mPaused = false; }

    bool IsFinished() const { return mState.finished; }
    bool IsLooping() const { return mState.loop; }
    bool IsPaused() const { return mPaused; }
    bool IsPlayingOnce() const { return !mState.loop && !mState.finished; }
    float GetNormalizedTime() const { return mState.progress; }
    int CurrentClip() const { return mState.clip; }
    AnimFlags GetFlags() const { return mState.flags; }
    int LoopClip() const { return mState.next >= 0 ? mState.next : mState.clip; }
    const SkinningPalette& Palette() const { return mPalette; }
    const LocalPose& Pose() const { return mPose; }
    float Speed() const { return mSpeed; }
    int FadeSource() const { return mFade.source; }
    float FadeWeight() const { return mFade.weight; }
    int Find(std::string_view name) const;

private:
    bool Valid(int clip) const;
    void Start(int clip, bool loop, int next, AnimFlags flags);
    void BeginFade(int clip, bool loop, int next, AnimFlags flags, float duration);
    struct Fade
    {
        int source = -1;
        float sourceTime = 0.f;
        float elapsed = 0.f;
        float duration = 0.f;
        float weight = 0.f;
        bool frozen = false;
    };
    std::shared_ptr<Mesh> mMesh;
    std::string mFixedNode;
    PlaybackState mState;
    Fade mFade;
    float mSpeed = 1.f;
    bool mPaused = false;
    uint32_t mRevision = 0;
    SkinningPalette mPalette;
    LocalPose mPose, mSource;
};
} // namespace toy
