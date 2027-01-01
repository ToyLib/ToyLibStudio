#include "KitScene/Environment/ScenePostEffect.h"
#include "Render/IRenderer.h"
#include <cmath>

namespace toy::kit {

PostEffectDesc PostEffectPlayback::Sample(const ScenePostEffectSettings& settings, float deltaTime)
{
    auto sample = [&](size_t index) {
        const auto& stage = settings[index];
        auto result = stage.effect;
        if (!stage.animate || result.type == PostEffectType::None)
        {
            return result;
        }

        auto& state = mPlayback[index];
        if (state.playing)
        {
            state.elapsed += deltaTime;
        }
        const double duration = stage.duration;
        if (stage.loop)
        {
            // 往復時も duration は片道の秒数。フレームをまたいだ余りを保持する。
            state.elapsed = std::fmod(state.elapsed, stage.pingPong ? 2 * duration : duration);
        }
        else if (state.elapsed >= duration)
        {
            state.elapsed = duration;
            state.playing = false;
        }
        double t = state.elapsed / duration;
        if (t > 1)
        {
            t = 2 - t;
        }
        result.intensity = std::lerp(stage.start, stage.end, static_cast<float>(t));
        return result;
    };
    return {sample(0), sample(1)};
}

void ScenePostEffect::Bind(IRenderer* renderer)
{
    mRenderer = renderer;
    if (renderer)
    {
        mPreviousPost = renderer->GetPostEffect();
    }
}

void ScenePostEffect::Release()
{
    if (mRenderer)
    {
        mRenderer->SetPostEffect(mPreviousPost);
    }
    *this = {};
}

void ScenePostEffect::SetSettings(const ScenePostEffectSettings& settings)
{
    mSettings = settings;
    mPlayback = {};
    Update(0);
}

void ScenePostEffect::SetEnvironmentEffect(std::optional<PostEffectStage> effect)
{
    mEnvironmentEffect = effect;
    Update(0);
}

void ScenePostEffect::SetPostEffectOverride(std::optional<PostEffectDesc> effect)
{
    mPostOverride = effect;
    Update(0);
}

void ScenePostEffect::RestartStage(size_t index, bool play)
{
    mPlayback.RestartStage(index, play);
    Update(0);
}

void ScenePostEffect::Preview(std::optional<PostEffectDesc> preview)
{
    mPreview = preview;
    Update(0);
}

void ScenePostEffect::Update(float deltaTime)
{
    // 一時効果の表示中も通常のアニメーションは進める。
    const auto base = mPlayback.Sample(mSettings, deltaTime);
    const auto environment = mEnvironmentEffect ? PostEffectDesc{*mEnvironmentEffect, {}} : base;
    mCurrent = mPostOverride.value_or(mPreview.value_or(environment));
    if (mRenderer)
    {
        mRenderer->SetPostEffect(mCurrent);
    }
}

} // namespace toy::kit
