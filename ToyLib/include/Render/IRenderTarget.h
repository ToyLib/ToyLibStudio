#pragma once

#include <memory>

namespace toy {

//==============================================================================
// IRenderTarget
//  描画先の確保と切り替えを共通化し、描画結果をテクスチャとして公開する。
//==============================================================================
class IRenderTarget
{
public:
    virtual ~IRenderTarget() = default;

    virtual bool Create(int w, int h) = 0;
    virtual void Unload() = 0;

    virtual void Bind() = 0;
    virtual void Unbind() = 0;

    // 描画先のサイズ変更に合わせて、バックエンド側のリソースを更新する。
    virtual bool Resize(int w, int h) = 0;

    int GetWidth()  const { return mW; }
    int GetHeight() const { return mH; }

    std::shared_ptr<class Texture> GetColorTexture() const { return mColorTex; }

protected:
    int mW{};
    int mH{};

    std::shared_ptr<class Texture> mColorTex;
};
} // namespace toy
