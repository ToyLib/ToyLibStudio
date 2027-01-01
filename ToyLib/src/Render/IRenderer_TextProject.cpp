//==============================================================================
// IRenderer_TextProject.cpp
//  - CreateTextTexture (multi-line)
//  - WorldToScreen
//==============================================================================

#include "Utils/Log.h"
#include "Render/IRenderer.h"

#include "Asset/Font/TextFont.h"
#include "Asset/Material/Texture.h"

#include <algorithm>
#include <string>
#include <vector>
#include <cmath> // isfinite

namespace toy {

//=============================================================
// テキスト → テクスチャ生成（SDL3_ttf）改行対応
//=============================================================
std::shared_ptr<Texture> IRenderer::CreateTextTexture(
    const std::string& text,
    const Vector3& color,
    std::shared_ptr<TextFont> font,
    bool blackOutline)
{
    if (!font || !font->IsValid())
    {
        toy::LogError("[Renderer] CreateTextTexture: invalid font");
        return nullptr;
    }
    if (text.empty())
    {
        return nullptr;
    }

    TTF_Font* nativeFont = font->GetNativeFont();

    SDL_Color sdlColor;
    sdlColor.r = static_cast<Uint8>(std::clamp(color.x, 0.0f, 1.0f) * 255.0f);
    sdlColor.g = static_cast<Uint8>(std::clamp(color.y, 0.0f, 1.0f) * 255.0f);
    sdlColor.b = static_cast<Uint8>(std::clamp(color.z, 0.0f, 1.0f) * 255.0f);
    sdlColor.a = 255;

    // 共有フォントを変更せず、縁と本文を一枚にまとめてから転送する。
    std::unique_ptr<TTF_Font, decltype(&TTF_CloseFont)> outline(nullptr, TTF_CloseFont);
    if (blackOutline)
    {
        outline.reset(TTF_CopyFont(nativeFont));
        const int width = std::max(1, (font->GetPointSize() + 6) / 13);
        if (!outline || !TTF_SetFontOutline(outline.get(), width))
        {
            toy::LogError("[Renderer] Text outline failed: %s", SDL_GetError());
            outline.reset();
        }
    }

    auto renderLine = [&](const std::string& line)
    {
        auto* face = TTF_RenderText_Blended(nativeFont, line.c_str(), line.size(), sdlColor);
        if (!face || !outline)
        {
            return face;
        }
        auto* border = TTF_RenderText_Blended(outline.get(), line.c_str(), line.size(), SDL_Color{0, 0, 0, 255});
        if (!border)
        {
            return face;
        }
        SDL_Rect dst{(border->w - face->w) / 2, (border->h - face->h) / 2, face->w, face->h};
        if (!SDL_BlitSurface(face, nullptr, border, &dst))
        {
            SDL_DestroySurface(border);
            return face;
        }
        SDL_DestroySurface(face);
        return border;
    };

    // 1行
    if (text.find('\n') == std::string::npos)
    {
        SDL_Surface* surface = renderLine(text);
        if (!surface)
        {
            toy::LogError("[Renderer] TTF_RenderText_Blended failed: %s", SDL_GetError());
            return nullptr;
        }

        SDL_Surface* conv = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(surface);

        if (!conv)
        {
            toy::LogError("[Renderer] SDL_ConvertSurface failed: %s", SDL_GetError());
            return nullptr;
        }

        auto tex = std::make_shared<Texture>();
        if (!tex->CreateFromPixels(conv->pixels, conv->w, conv->h, true))
        {
            SDL_DestroySurface(conv);
            toy::LogError("[Renderer] CreateFromPixels failed");
            return nullptr;
        }

        SDL_DestroySurface(conv);
        return tex;
    }

    // 複数行
    std::vector<std::string> lines;
    {
        std::string current;
        for (char c : text)
        {
            if (c == '\n')
            {
                lines.push_back(current);
                current.clear();
            }
            else
            {
                current += c;
            }
        }
        lines.push_back(current);
    }

    std::vector<SDL_Surface*> lineSurfaces;
    lineSurfaces.reserve(lines.size());

    int maxW   = 0;
    int totalH = 0;

    for (auto& line : lines)
    {
        const std::string drawStr = line.empty() ? std::string(" ") : line;

        SDL_Surface* s = renderLine(drawStr);

        if (!s)
        {
            toy::LogError("[Renderer] TTF_RenderText_Blended (multi-line) failed: %s", SDL_GetError());
            continue;
        }

        lineSurfaces.push_back(s);
        maxW   = std::max(maxW, s->w);
        totalH += s->h;
    }

    if (lineSurfaces.empty())
    {
        toy::LogError("[Renderer] CreateTextTexture: no valid line surfaces");
        return nullptr;
    }

    SDL_Surface* combined = SDL_CreateSurface(maxW, totalH, SDL_PIXELFORMAT_RGBA32);
    if (!combined)
    {
        toy::LogError("[Renderer] SDL_CreateSurface (combined) failed: %s", SDL_GetError());
        for (auto* s : lineSurfaces)
        {
            SDL_DestroySurface(s);
        }
        return nullptr;
    }

    int offsetY = 0;
    for (auto* s : lineSurfaces)
    {
        SDL_Rect dst{0, offsetY, s->w, s->h};
        SDL_BlitSurface(s, nullptr, combined, &dst);
        offsetY += s->h;
        SDL_DestroySurface(s);
    }
    lineSurfaces.clear();

    SDL_Surface* conv = SDL_ConvertSurface(combined, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(combined);

    if (!conv)
    {
        toy::LogError("[Renderer] SDL_ConvertSurface (combined) failed: %s", SDL_GetError());
        return nullptr;
    }

    auto tex = std::make_shared<Texture>();
    if (!tex->CreateFromPixels(conv->pixels, conv->w, conv->h, true))
    {
        SDL_DestroySurface(conv);
        toy::LogError("[Renderer] CreateFromPixels (combined) failed");
        return nullptr;
    }

    SDL_DestroySurface(conv);
    return tex;
}

//=============================================================
// World → Screen
//=============================================================
ScreenProjectResult IRenderer::WorldToScreen(const Vector3& worldPos) const
{
    ScreenProjectResult result{};
    result.visible = false;
    result.screen  = Vector2::Zero;
    result.depth   = 1.0f;

    const Matrix4 view = GetViewMatrix();
    const Matrix4 proj = GetProjectionMatrix();
    const Matrix4 viewProj = view * proj; // ToyLib 流

    const Vector3 ndc = Vector3::TransformWithPerspDiv(worldPos, viewProj, 1.0f);

    const float ndcX = ndc.x;
    const float ndcY = ndc.y;
    const float ndcZ = ndc.z;

    if (!std::isfinite(ndcX) || !std::isfinite(ndcY) || !std::isfinite(ndcZ))
    {
        return result;
    }

    if (ndcX < -1.0f || ndcX >  1.0f ||
        ndcY < -1.0f || ndcY >  1.0f ||
        ndcZ <  0.0f || ndcZ >  1.0f)
    {
        return result;
    }

    const float screenX = (ndcX * 0.5f + 0.5f) * GetScreenWidth();
    const float screenY = (1.0f - (ndcY * 0.5f + 0.5f)) * GetScreenHeight();

    const float dpiScale = GetUIScaleInfo().scale;
    const float virtualX = screenX / dpiScale;
    const float virtualY = screenY / dpiScale;

    result.visible       = true;
    result.screen        = Vector2(screenX, screenY);
    result.virtualScreen = Vector2(virtualX, virtualY);
    result.depth         = ndcZ;
    return result;
}

} // namespace toy
