#pragma once

namespace toy {

enum class PostEffectType
{
    None = 0,
    Sepia,
    CRT,
    FeilyLand,
    Noisy,
    Grayscale,
    Monochrome,
    Watercolor,
    OldFilm,
    Bloom
};

struct PostEffectStage
{
    bool operator==(const PostEffectStage&) const = default;
    PostEffectType type { PostEffectType::None };
    float intensity     { 1.0f };   // 0..1 想定（CRT/セピアの強さ等）
};

//=============================================================================
// PostEffectDesc
//  画面効果を stage0、stage1 の順に適用する。
//  stage1.type が None のときは最初の処理だけで出力する。
//=============================================================================
struct PostEffectDesc
{
    PostEffectStage stage0;
    PostEffectStage stage1;
};

} // namespace toy
