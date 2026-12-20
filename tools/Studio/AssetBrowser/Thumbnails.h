#pragma once
#include "Library.h"
#include <SDL3_image/SDL_image.h>
#include <imgui_internal.h>
#include <unordered_map>

namespace studio::assets {
// A single texture shared by the grid and inspector. Owned until ImGui backend shutdown.
class Thumbnails
{
    static constexpr int Size = 2048, Tile = 128, Columns = Size / Tile;
    static constexpr int Slots = Columns * 8;
    ImTextureData atlas;
    struct Region { ImVec2 start, end; float aspect{}; int width{}, height{}; };
    std::unordered_map<Path,Region> cached;
    Path keys[Slots];
    int cursor{}, budget{};
    Region preview;
    Path selected;

    Region Load(const Path& file, int x, int y, int limit)
    {
        using Surface = std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)>;
        Surface src(IMG_Load(Utf8(file).c_str()), SDL_DestroySurface);
        if (!src)
        {
            return {};
        }
        if (!atlas.Pixels)
        {
            atlas.Create(ImTextureFormat_RGBA32,Size,Size);
            atlas.UseColors = true;
            ImGui::RegisterUserTexture(&atlas);
        }
        float ratio = float(src->w) / src->h;
        int w = std::max(1,int(limit * std::min(1.f,ratio)));
        int h = std::max(1,int(limit * std::min(1.f,1.f/ratio)));
        Surface dst(SDL_CreateSurfaceFrom(w,h,SDL_PIXELFORMAT_RGBA32,atlas.GetPixelsAt(x,y),Size*4), SDL_DestroySurface);
        SDL_SetSurfaceBlendMode(src.get(),SDL_BLENDMODE_NONE);
        if (!dst || !SDL_BlitSurfaceScaled(src.get(),nullptr,dst.get(),nullptr,SDL_SCALEMODE_LINEAR))
        {
            return {};
        }
        ImTextureDataQueueUpload(&atlas,x,y,w,h);
        return {{(x+.5f)/Size,(y+.5f)/Size},{(x+w-.5f)/Size,(y+h-.5f)/Size},ratio,src->w,src->h};
    }
public:
    void Clear() { cached.clear(); selected.clear(); }
    void BeginFrame() { budget = 2; }
    bool Draw(const Path& file, ImVec2 pos, ImVec2 box, bool large = false)
    {
        Region image;
        if (large)
        {
            if (selected != file)
            {
                selected = file;
                preview = Load(file,0,Size/2,Size/2);
            }
            image = preview;
        }
        else
        {
            if (!cached.contains(file))
            {
                if (budget <= 0)
                {
                    return false;
                }
                --budget;
                cached.erase(keys[cursor]);
                keys[cursor] = file;
                cached[file] = Load(file,(cursor%Columns)*Tile,(cursor/Columns)*Tile,Tile);
                cursor = (cursor+1)%Slots;
            }
            image = cached.at(file);
        }
        if (!image.aspect)
        {
            return false;
        }
        float w = std::min(box.x,box.y*image.aspect), h = w/image.aspect;
        pos.x += (box.x-w)/2;
        pos.y += (box.y-h)/2;
        ImGui::GetWindowDrawList()->AddImage(atlas.GetTexRef(),pos,{pos.x+w,pos.y+h},image.start,image.end);
        if (large)
        {
            ImGui::TextDisabled("%d x %d",image.width,image.height);
        }
        return true;
    }
};
}
