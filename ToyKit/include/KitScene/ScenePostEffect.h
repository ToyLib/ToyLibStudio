#pragma once

#include "Render/PostEffect.h"
#include <array>
#include <cstddef>
#include <optional>

namespace toy { class IRenderer; }

namespace toy::kit {

inline constexpr const char* PostEffectNames[] = {
    "None", "Sepia", "CRT", "FeilyLand", "Noisy", "Grayscale", "Monochrome", "Watercolor", "OldFilm", "Bloom"
};

struct SceneEffectStage
{
    bool operator==(const SceneEffectStage&) const = default;
    PostEffectStage effect;
    bool animate   { false };
    float start    { 1 };
    float end      { 0 };
    float duration { 1 };
    bool loop      { false };
    bool pingPong  { false };
};

using ScenePostEffectSettings = std::array<SceneEffectStage, 2>;

// ゲームと Stage のプレビューは別々の再生位置を持つ。
class PostEffectPlayback
{
public:
    PostEffectDesc Sample(const ScenePostEffectSettings& settings, float deltaTime);
    void RestartStage(size_t index, bool play = true) { mPlayback.at(index) = {0, play}; }
    void StopStage(size_t index) { mPlayback.at(index).playing = false; }

private:
    // 再生位置や停止状態は JSON に保存しない。
    struct Playback
    {
        double elapsed { 0 };
        bool playing   { true };
    };
    std::array<Playback, 2> mPlayback{};
};

// シーンの画面効果をレンダラーに結び付け、再生状態と解除を管理する。
class ScenePostEffect
{
public:
    void Bind(IRenderer* renderer);
    void Release();
    void SetSettings(const ScenePostEffectSettings& settings);
    const ScenePostEffectSettings& Settings() const { return mSettings; }
    void Update(float deltaTime);
    // 演出用の一時設定。nullopt で通常の再生に戻す。保存対象には含めない。
    void SetEnvironmentEffect(std::optional<PostEffectStage> effect);
    void SetPostEffectOverride(std::optional<PostEffectDesc> effect);
    bool HasPostEffectOverride() const { return mPostOverride.has_value(); }
    void RestartStage(size_t index, bool play = true);
    void StopStage(size_t index) { mPlayback.StopStage(index); }
    void Preview(std::optional<PostEffectDesc> preview);
    const PostEffectDesc& Current() const { return mCurrent; }

private:
    IRenderer* mRenderer = nullptr;
    ScenePostEffectSettings mSettings{};
    PostEffectPlayback mPlayback;
    PostEffectDesc mPreviousPost, mCurrent;
    std::optional<PostEffectStage> mEnvironmentEffect;
    std::optional<PostEffectDesc> mPostOverride, mPreview;
};

} // namespace toy::kit
