#pragma once

#include "Asset/Material/ITextureGPU.h"

namespace toy {

//============================================================
// GLTextureGPU
//  - 画像の転送、描画先テクスチャの確保、テクスチャユニットへのバインドを担当する。
//============================================================
class GLTextureGPU final : public ITextureGPU
{
public:
    GLTextureGPU();
    ~GLTextureGPU() override;

    bool CreateFromPixels(const void* pixels,
                          int width,
                          int height,
                          bool hasAlpha) override;

    void CreateShadowMap(int width, int height) override;

    void CreateRenderColorRGBA8(int w, int h) override;

    void SetActive(int unit) override;

    void Unload() override;
    
    // GL と直接連携する場合に限り使用する。未生成時と他バックエンドでは 0。
    static unsigned int NativeID(const class Texture& texture);

private:
    unsigned int mTextureID{};
    int mWidth{};
    int mHeight{};

    // 同値スキップ用（GL実装側に寄せる）
    
    static unsigned int sCurrentTextureIDPerUnit[32];

private:
    // internal helpers
    static void DrainGLErrors();
    static bool LogGLError(const char* tag);
};

} // namespace toy
