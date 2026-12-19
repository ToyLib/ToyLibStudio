#include "Utils/Log.h"
#include "Asset/Material/Texture.h"

#include "Asset/AssetManager.h"

#include "Asset/Material/ITextureGPU.h"
#include "../../Render/RenderResourceFactory.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace toy {

//============================================================
// 内部：必要なら GPU を作る（Unknown の場合は失敗）
//============================================================
static bool EnsureGPU(std::unique_ptr<ITextureGPU>& gpu)
{
    if (gpu)
    {
        return true;
    }

    gpu = render::CreateTextureGPU();
    if (!gpu)
    {
        toy::LogError("[Texture] EnsureGPU failed: backend is not ready (Unknown?)");
        return false;
    }
    return true;
}

//============================================================
// ctor / dtor
//============================================================
Texture::Texture()
{
    // ここでは作らない（Backend 未確定の可能性がある）
}

Texture::~Texture()
{
    Unload();
}

//============================================================
// Load : image file (SDL3_image)
//============================================================
bool Texture::Load(const std::string& fileName, AssetManager* assetManager)
{
    if (!assetManager)
    {
        toy::LogError("[Texture] Load failed: assetManager is null");
        return false;
    }
    if (!EnsureGPU(mGPU))
    {
        return false;
    }

    // AssetsPath を基準にフルパスを組み立てる
    std::string fullName = assetManager->ResolveLogicalPath(fileName).string();

    SDL_Surface* image = IMG_Load(fullName.c_str());
    if (!image)
    {
        toy::LogError("[Texture] Failed to load image: %s : %s", fullName.c_str(), SDL_GetError());
        return false;
    }

    // まず RGBA とみなせる形式へ（ABGR8888）
    SDL_Surface* conv = SDL_ConvertSurface(image, SDL_PIXELFORMAT_ABGR8888);
    SDL_DestroySurface(image);

    if (!conv)
    {
        toy::LogError("[Texture] SDL_ConvertSurface failed: %s", SDL_GetError());
        return false;
    }

    mWidth  = conv->w;
    mHeight = conv->h;

    // ABGR8888 は little endian 環境で RGBA 相当として扱える運用
    const bool ok = mGPU->CreateFromPixels(conv->pixels, mWidth, mHeight, true);

    SDL_DestroySurface(conv);

    if (!ok)
    {
        // GPU側が失敗したらサイズも戻す
        mWidth = 0;
        mHeight = 0;
    }

    return ok;
}

//============================================================
// LoadFromMemory : compressed image in memory
//============================================================
bool Texture::LoadFromMemory(const void* data, int size)
{
    if (!EnsureGPU(mGPU))
    {
        return false;
    }
    if (!data || size <= 0)
    {
        toy::LogError("[Texture] LoadFromMemory failed: invalid args");
        return false;
    }

    SDL_IOStream* io = SDL_IOFromConstMem(data, size);
    if (!io)
    {
        toy::LogError("[Texture] SDL_IOFromConstMem failed: %s", SDL_GetError());
        return false;
    }

    SDL_Surface* image = IMG_Load_IO(io, true);
    if (!image)
    {
        toy::LogError("[Texture] IMG_Load_IO failed: %s", SDL_GetError());
        return false;
    }

    // 安全側：常に ABGR8888 に変換して GPU へ
    SDL_Surface* conv = SDL_ConvertSurface(image, SDL_PIXELFORMAT_ABGR8888);
    SDL_DestroySurface(image);

    if (!conv)
    {
        toy::LogError("[Texture] SDL_ConvertSurface failed: %s", SDL_GetError());
        return false;
    }

    mWidth  = conv->w;
    mHeight = conv->h;

    const bool ok = mGPU->CreateFromPixels(conv->pixels, mWidth, mHeight, true);

    SDL_DestroySurface(conv);

    if (!ok)
    {
        mWidth = 0;
        mHeight = 0;
    }

    return ok;
}

//============================================================
// LoadFromMemory : raw pixels RGBA
//============================================================
bool Texture::LoadFromMemory(const void* data, int width, int height)
{
    // 既存運用：RGBA 前提
    return CreateFromPixels(data, width, height, true);
}

bool Texture::LoadIndexedPixels(int width, int height,
                                std::span<const std::uint8_t> indices,
                                std::span<const Rgba8> palette)
{
    constexpr int maxPixels = std::numeric_limits<int>::max() / 4;
    constexpr std::size_t maxColors = std::numeric_limits<std::uint8_t>::max() + 1;
    if (width <= 0 || height <= 0 || height > maxPixels / width ||
        palette.empty() || palette.size() > maxColors ||
        indices.size() != static_cast<std::size_t>(width) * height)
    {
        return false;
    }
    if (std::ranges::any_of(indices, [&](std::uint8_t index) { return index >= palette.size(); }))
    {
        return false;
    }

    std::vector<Rgba8> pixels;
    pixels.reserve(indices.size());
    for (const auto index : indices)
    {
        pixels.push_back(palette[index]);
    }
    return CreateFromPixels(pixels.data(), width, height, true);
}

//============================================================
// CreateShadowMap
//============================================================
void Texture::CreateShadowMap(int width, int height)
{
    if (!EnsureGPU(mGPU))
    {
        return;
    }

    mWidth  = width;
    mHeight = height;
    mGPU->CreateShadowMap(width, height);
}

//============================================================
// CreateAlphaCircle
//============================================================
bool Texture::CreateAlphaCircle(int size,
                                float centerX,
                                float centerY,
                                Vector3 color,
                                float blendPow)
{
    if (!EnsureGPU(mGPU))
    {
        return false;
    }
    if (size <= 0)
    {
        return false;
    }

    std::vector<uint8_t> pixels(size * size * 4);

    float cx = centerX * size;
    float cy = centerY * size;

    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            float dx = x - cx;
            float dy = y - cy;
            float dist = std::sqrt(dx * dx + dy * dy) / (size / 3.0f);

            float alpha = 1.0f - std::pow(std::clamp(dist, 0.0f, 1.0f), blendPow);

            int index = (y * size + x) * 4;
            pixels[index + 0] = static_cast<uint8_t>(255.0f * color.x);
            pixels[index + 1] = static_cast<uint8_t>(255.0f * color.y);
            pixels[index + 2] = static_cast<uint8_t>(255.0f * color.z);
            pixels[index + 3] = static_cast<uint8_t>(alpha * 255.0f);
        }
    }

    mWidth  = size;
    mHeight = size;

    const bool ok = mGPU->CreateFromPixels(pixels.data(), size, size, true);
    if (!ok)
    {
        mWidth = 0;
        mHeight = 0;
    }
    return ok;
}

//============================================================
// CreateRadialRays
//============================================================
bool Texture::CreateRadialRays(int size,
                               int numRays,
                               float fadePow,
                               float rayStrength,
                               float intensityScale)
{
    if (!EnsureGPU(mGPU))
    {
        return false;
    }
    if (size <= 0 || numRays <= 0)
    {
        return false;
    }

    std::vector<uint8_t> pixels(size * size * 4);

    float cx = size * 0.5f;
    float cy = size * 0.5f;
    float maxDist = size * 0.5f;

    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            float dx = x - cx;
            float dy = y - cy;
            float dist = std::sqrt(dx * dx + dy * dy) / maxDist;

            float angle = std::atan2(dy, dx);
            float ray   = std::abs(std::sin(angle * numRays));

            float alpha = (1.0f - std::clamp(dist, 0.0f, 1.0f));
            alpha = std::pow(alpha, fadePow) * ray * rayStrength;
            alpha = std::clamp(alpha * intensityScale, 0.0f, 1.0f);

            int index = (y * size + x) * 4;
            pixels[index + 0] = static_cast<uint8_t>(alpha * 255);
            pixels[index + 1] = static_cast<uint8_t>(alpha * 255);
            pixels[index + 2] = static_cast<uint8_t>(alpha * 200);
            pixels[index + 3] = static_cast<uint8_t>(alpha * 255);
        }
    }

    mWidth  = size;
    mHeight = size;

    const bool ok = mGPU->CreateFromPixels(pixels.data(), size, size, true);
    if (!ok)
    {
        mWidth = 0;
        mHeight = 0;
    }
    return ok;
}

//============================================================
// CreateRenderColorRGBA8
//============================================================
void Texture::CreateRenderColorRGBA8(int w, int h)
{
    if (!EnsureGPU(mGPU))
    {
        return;
    }

    mWidth  = w;
    mHeight = h;
    mGPU->CreateRenderColorRGBA8(w, h);
}

//============================================================
// CreateFromPixels (public API 維持)
//============================================================
bool Texture::CreateFromPixels(const void* pixels, int width, int height, bool hasAlpha)
{
    if (!EnsureGPU(mGPU))
    {
        return false;
    }
    if (!pixels || width <= 0 || height <= 0)
    {
        toy::LogError("[Texture] CreateFromPixels invalid args");
        return false;
    }

    mWidth  = width;
    mHeight = height;

    const bool ok = mGPU->CreateFromPixels(pixels, width, height, hasAlpha);
    if (!ok)
    {
        mWidth = 0;
        mHeight = 0;
    }
    return ok;
}

//============================================================
// SetActive
//============================================================
void Texture::SetActive(int unit)
{
    // GL はテクスチャユニットを選択する。Vulkan は描画時にディスクリプタで指定する。
    if (!mGPU)
    {
        return;
    }
    mGPU->SetActive(unit);
}

//============================================================
// Unload
//============================================================
void Texture::Unload()
{
    if (mGPU)
    {
        mGPU->Unload();
        // Texture の再利用に備えて GPU オブジェクト自体は保持する。
    }

    mWidth  = 0;
    mHeight = 0;
}

} // namespace toy
