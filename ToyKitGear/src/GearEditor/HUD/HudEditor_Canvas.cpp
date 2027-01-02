#include "HudEditor.h"
#include "HudLayout.h"
#include "Engine/Core/Application.h"
#include "GearUI/Theme.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace toy::kit::gear
{
namespace
{
struct Box
{
    HudSlotDesc* slot;
    UIRect parent, rect;
};

void Collect(std::vector<Box>& boxes, std::vector<HudSlotDesc>& slots, const UIRect& parent)
{
    for (auto& slot : slots)
    {
        const auto rect = slot.layout.Resolve(parent);
        boxes.push_back({&slot, parent, rect});
        Collect(boxes, slot.children, rect);
    }
}

Vector2 Handle(const UIRect& rect, int x, int y)
{
    return Vector2(rect.Left() + (x+1)*.5f*rect.size.x, rect.Top() + (y+1)*.5f*rect.size.y);
}
}

UIRect HudDrag::Bounds(Vector2 cursor) const
{
    const auto delta = cursor - mouse;
    UIRect result = initial;
    if (!horizontal && !vertical)
    {
        result.pos = initial.pos + delta;
        return result;
    }
    if (horizontal)
    {
        result.size.x = std::max(1.f, initial.size.x + horizontal * delta.x);
        if (horizontal < 0)
        {
            result.pos.x = initial.Right() - result.size.x;
        }
    }
    if (vertical)
    {
        result.size.y = std::max(1.f, initial.size.y + vertical * delta.y);
        if (vertical < 0)
        {
            result.pos.y = initial.Bottom() - result.size.y;
        }
    }
    return result;
}

void HudDrag::Apply(UILayout& layout, Vector2 cursor) const
{
    hud::PlaceRect(layout, parent, Bounds(cursor), horizontal != 0, vertical != 0);
}

void HudEditor::DrawOverlay(Application& app)
{
    auto* window = app.GetSDLWindow();
    int width = 0, height = 0;
    if (!SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0)
    {
        return;
    }
    float x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    const auto screen = ImGui::GetIO().DisplaySize;
    const bool focused = SDL_GetMouseFocus() == window && SDL_GetKeyboardFocus() == window;
    DrawCanvas(GetUIRootRect(app.GetRenderer()), Vector2(x * screen.x / width, y * screen.y / height), focused);
}

// HUD の実寸レイアウトをキャンバスに重ね、ポインターの操作をスロットの編集に変換する。
void HudEditor::DrawCanvas(const UIRect& root, Vector2 toolMouse, bool focused)
{
    if (!ready || !showGuides)
    {
        return;
    }
    // 配置・ドラッグはゲーム座標で処理し、描画時だけツール座標へ戻す。
    // どちらも画面全体を等方スケールするので、余白を含むルートの幅から倍率を求められる。
    const auto screen = ImGui::GetIO().DisplaySize;
    if (screen.x <= 0 || screen.y <= 0 || root.size.x <= 0 || root.size.y <= 0)
    {
        return;
    }
    const float scale = screen.x / root.size.x;
    const Vector2 mouse = root.pos + toolMouse * (1.f / scale);
    const auto toTool = [&](Vector2 point) {
        const auto p = (point - root.pos) * scale;
        return ImVec2(p.x, p.y);
    };
    std::vector<Box> boxes;
    Collect(boxes, hud.slots, root);
    const bool canPick = focused && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) &&
                         !ImGui::IsAnyItemActive();
    const float hit = 6.f / scale;
    auto handles = [](auto action) {
        for (int v = -1; v <= 1; ++v)
        {
            for (int h = -1; h <= 1; ++h)
            {
                if (h || v)
                {
                    action(h,v);
                }
            }
        }
    };
    if (!focused)
    {
        drag.reset();
    }
    if (canPick && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        drag.reset();
        for (const auto& box : boxes)
        {
            if (box.slot->id != selected)
            {
                continue;
            }
            handles([&](int h, int v) {
                const auto d = mouse - Handle(box.rect,h,v);
                if (std::abs(d.x) <= hit && std::abs(d.y) <= hit)
                {
                    drag = HudDrag{box.rect, box.parent, mouse, h, v};
                }
            });
        }
        if (!drag)
        {
            // 一覧で選択した枠を最優先し、重なった未選択の枠では小さい方を拾う。
            const Box* picked = nullptr;
            for (const auto& box : boxes)
            {
                const auto& r = box.rect;
                if (mouse.x < r.Left() || mouse.x > r.Right() || mouse.y < r.Top() || mouse.y > r.Bottom())
                {
                    continue;
                }
                if (box.slot->id == selected)
                {
                    picked = &box;
                    break;
                }
                if (picked && picked->slot->type == HudSlotType::Image && box.slot->type == HudSlotType::Image)
                {
                    if (box.slot->drawOrder >= picked->slot->drawOrder)
                    {
                        picked = &box;
                    }
                }
                else if (!picked || r.size.x * r.size.y <= picked->rect.size.x * picked->rect.size.y)
                {
                    picked = &box;
                }
            }
            selected.clear();
            if (picked)
            {
                selected = picked->slot->id;
                drag = HudDrag{picked->rect, picked->parent, mouse};
            }
        }
    }
    if (drag && focused)
    {
        if (auto* slot = hud::Find(hud.slots, selected))
        {
            const auto target = drag->Bounds(mouse);
            const auto current = slot->layout.Resolve(drag->parent);
            if ((target.pos - current.pos).LengthSq() > 0.0001f || (target.size - current.size).LengthSq() > 0.0001f)
            {
                drag->Apply(slot->layout, mouse);
                Changed();
                boxes.clear();
                Collect(boxes, hud.slots, root);
            }
        }
    }

    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        drag.reset();
    }

    auto* draw = ImGui::GetBackgroundDrawList();
    constexpr auto mint = IM_COL32(100,245,201,255);
    constexpr auto blue = IM_COL32(138,199,255,215);
    auto render = [&](const Box& box, bool active) {
        const auto& r = box.rect;
        const auto a = toTool(r.pos), b = toTool(r.pos + r.size);
        draw->AddRectFilled(a,b,active ? IM_COL32(39,195,159,58) : IM_COL32(57,132,202,26),3);
        draw->AddRect(a,b,active ? mint : blue,3.f,active ? 2.f : 1.f);
        const auto& slice = box.slot->nineSlice;
        if (active && box.slot->type == HudSlotType::Image && slice.enabled &&
            box.slot->texture == measuredTexture && slice.Fits(sourceWidth, sourceHeight))
        {
            constexpr auto gold = IM_COL32(255,206,104,220);
            const float sx = std::min(slice.cornerScale, r.size.x / std::max(1, slice.left + slice.right));
            const float sy = std::min(slice.cornerScale, r.size.y / std::max(1, slice.top + slice.bottom));
            for (float x : {a.x + slice.left * sx * scale, b.x - slice.right * sx * scale})
            {
                draw->AddLine({x,a.y}, {x,b.y}, gold);
            }
            for (float y : {a.y + slice.top * sy * scale, b.y - slice.bottom * sy * scale})
            {
                draw->AddLine({a.x,y}, {b.x,y}, gold);
            }
        }
        if (active && box.slot->type == HudSlotType::MessageBox)
        {
            const auto& style = box.slot->message;
            const auto origin = r.pos + style.start + style.textOffset;
            const auto end = r.pos + r.size - style.end + style.textOffset;
            if (end.x > origin.x && end.y > origin.y)
            {
                draw->AddRect(toTool(origin), toTool(end), IM_COL32(255,206,104,210));
            }
        }
        if (showNames || active)
        {
            std::string label = box.slot->id;
            if (box.slot->type == HudSlotType::Image)
            {
                label += "  [" + std::to_string(box.slot->drawOrder) + "]";
            }
            if (active)
            {
                label += "   " + std::to_string(int(r.size.x)) + " x " + std::to_string(int(r.size.y));
            }
            const auto size = ImGui::CalcTextSize(label.c_str());
            const float top = a.y >= size.y+6 ? a.y-size.y-5 : a.y+2;
            draw->AddRectFilled({a.x,top},{a.x+size.x+10,top+size.y+4},IM_COL32(12,23,34,225),3);
            draw->AddText({a.x+5,top+2},active ? mint : blue,label.c_str());
        }
        if (active)
        {
            handles([&](int h, int v) {
                auto p = toTool(Handle(r,h,v));
                draw->AddRectFilled({p.x-5,p.y-5},{p.x+5,p.y+5},IM_COL32(12,23,34,255));
                draw->AddRectFilled({p.x-4,p.y-4},{p.x+4,p.y+4},mint);
            });
        }
    };
    const Box* active = nullptr;
    for (const auto& box : boxes)
    {
        if (box.slot->id == selected)
        {
            active = &box;
        }
        else
        {
            render(box,false);
        }
    }
    if (active)
    {
        render(*active,true);
    }
}
}
