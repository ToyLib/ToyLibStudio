#pragma once

#include "Utils/MathUtil.h" // Vector3 値渡しのため必須
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace toy {

class AssetManager;
using Rgba8 = std::array<std::uint8_t, 4>;

// forward decl
class ITextureGPU;

//============================================================
// Texture
//  - public API は維持
//  - GPU実装は ITextureGPU に委譲（GL/VK差し替え可能に）
//============================================================
class Texture
{
public:
    Texture();
    ~Texture();

    //============================================================
    // 読み込み：画像ファイル（SDL3_image）
    //============================================================
    bool Load(const std::string& fileName, AssetManager* assetManager);

    //============================================================
    // 読み込み：メモリ上の画像データ（埋め込みテクスチャなど）
    //============================================================
    bool LoadFromMemory(const void* data, int size);

    //============================================================
    // 読み込み：生のピクセルから作成（RGBA 前提）
    //============================================================
    bool LoadFromMemory(const void* data, int width, int height);

    // Row-major, top-left first. Each index selects an RGBA entry in the palette.
    // Invalid dimensions, palette, or indices leave the texture untouched.
    bool LoadIndexedPixels(int width, int height,
                           std::span<const std::uint8_t> indices,
                           std::span<const Rgba8> palette);

    //============================================================
    // 生成：シャドウマップ用（depth）
    //============================================================
    void CreateShadowMap(int width, int height);

    //============================================================
    // 生成：自前生成（円形グラデーション）
    //============================================================
    bool CreateAlphaCircle(int size,
                           float centerX,
                           float centerY,
                           Vector3 color,
                           float blendPow);

    //============================================================
    // 生成：自前生成（放射状の光芒）
    //============================================================
    bool CreateRadialRays(int size,
                          int numRays,
                          float fadePow,
                          float rayStrength,
                          float intensityScale);

    //============================================================
    // 生成：RenderTarget 用 RGBA8 カラーテクスチャ
    //============================================================
    void CreateRenderColorRGBA8(int w, int h);

    //============================================================
    // 生成：ピクセルデータからテクスチャ作成（RGB/RGBA）
    // ※ public API を消さない
    //============================================================
    bool CreateFromPixels(const void* pixels, int width, int height, bool hasAlpha);

    //============================================================
    // Bind
    //============================================================
    void SetActive(int unit);

    //============================================================
    // リソース解放
    //============================================================
    void Unload();

    // テクスチャの幅と高さ（ピクセル）。
    int GetWidth()  const { return mWidth;  }
    int GetHeight() const { return mHeight; }
    
    const ITextureGPU* GetGPU() const { return mGPU.get(); }
    ITextureGPU*       GetGPU()       { return mGPU.get(); }
    
    bool WrapVKRenderTarget(void* device,
                            void* image,
                            void* view,
                            void* sampler,
                            int width,
                            int height);

    //============================================================
    // SceneCapture RT 用フラグ
    //  - VK はキャプチャ描画時に viewport を反転して正立させて焼き込むため不要（false のまま）
    //  - GL は同じ補正を行わないため、テクスチャの内容が上下逆になる。
    //    このフラグを立てておき、サンプリング側（Sprite/RenderSurface等）で
    //    自動的に UV を反転させる。
    //============================================================
    void SetCaptureFlippedY(bool flipped) { mCaptureFlippedY = flipped; }
    bool IsCaptureFlippedY() const { return mCaptureFlippedY; }

private:
    // GPU実装（GL/VK差し替え可能）
    std::unique_ptr<ITextureGPU> mGPU;

    int mWidth{};
    int mHeight{};

    bool mCaptureFlippedY{};
};

} // namespace toy
