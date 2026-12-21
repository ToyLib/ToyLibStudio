#include "Playground.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <cmath>
#include <imgui_stdlib.h>
#include <algorithm>

namespace toylua
{
namespace
{
struct Sample { const char* title; const char* code; };
constexpr Sample samples[] = {
    {"花模様", R"(-- 15 を 5 に変えて実行してみよう
cls(0)
for i = 0, 359, 15 do
    local a = math.rad(i)
    local x = 320 + math.cos(a) * 100
    local y = 240 + math.sin(a) * 100
    circle(x, y, 110, i // 15 % 15 + 1)
end
print("Hello, ToyLua!")
)"},
    {"変数と繰り返し", R"(-- 合計を計算する
local sum = 0
for i = 1, 10 do
    sum = sum + i
    print(i, sum)
end
)"},
    {"家を描く", R"(-- 空と地面
cls(9)
boxfill(0, 350, 639, 479, 2)
-- 壁と屋根
boxfill(200, 200, 440, 350, 15)
line(180, 200, 320, 100, 4)
line(320, 100, 460, 200, 4)
line(460, 200, 180, 200, 4)
paint(320, 150, 4)
boxfill(290, 270, 350, 350, 6)
-- 太陽
circle(530, 80, 40, 14)
paint(530, 80, 14)
)"},
    {"点と色", R"(-- 色番号は 0 から 15
for x = 0, 639 do
    color(x // 40)
    for y = 100, 380 do
        pset(x, y)
    end
end
print("color", point(320, 240))
)"}
};
}


namespace
{
ImU32 tokenColor(character_designer::LuaSource::Kind kind, std::string_view token)
{
    using Kind = character_designer::LuaSource::Kind;
    if (kind == Kind::Function)
    {
        static constexpr std::string_view graphics[] = {
            "cls", "color", "pset", "preset", "point", "line", "box", "boxfill", "circle", "paint"
        };
        if (std::ranges::find(graphics, token) != std::end(graphics))
            return IM_COL32(80, 232, 202, 255);
    }
    switch (kind)
    {
    case Kind::Keyword:  return IM_COL32(209, 157, 255, 255);
    case Kind::Literal:  return IM_COL32(255, 149, 152, 255);
    case Kind::Number:   return IM_COL32(255, 199, 126, 255);
    case Kind::String:   return IM_COL32(166, 222, 149, 255);
    case Kind::Comment:  return IM_COL32(137, 167, 165, 255);
    case Kind::Function: return IM_COL32(126, 192, 255, 255);
    case Kind::Self:     return IM_COL32(94, 220, 210, 255);
    default:             return IM_COL32(225, 230, 242, 255);
    }
}
}

void Playground::openDocument()
{
    ++document;
    syntax.Highlight(source);
    syntax.Check(source);
    checkAt = 0;
}

// Gear と同じく、入力と選択は ImGui に任せて表示範囲の本文と行番号を重ねる。
bool Playground::drawEditor()
{
    auto& text = source;
    const float height = std::max(ImGui::GetFrameHeight(), ImGui::GetContentRegionAvail().y -
                                  ImGui::GetTextLineHeightWithSpacing());
    ImGui::PushID(document);
    auto* parent = ImGui::GetCurrentWindow();
    const auto origin = ImGui::GetCursorScreenPos();
    const float fontSize = ImGui::GetFontSize();
    const float gutter = ImGui::CalcTextSize(std::to_string(std::max<size_t>(99, syntax.lines.size())).c_str()).x + 12;
    const float width = ImGui::GetContentRegionAvail().x;
    const auto padding = ImGui::GetStyle().FramePadding;
    const auto id = ImGui::GetID("##source");
    const int children = parent->DC.ChildWindows.Size;
    ImGui::SetCursorScreenPos({origin.x + gutter, origin.y});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(25, 30, 40, 255));
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_InputTextCursor, IM_COL32(255, 255, 255, 255));
    const bool edited = ImGui::InputTextMultiline("##source", &text,
        {std::max(1.f, width - gutter), height}, ImGuiInputTextFlags_AllowTabInput);
    ImGui::PopStyleColor(3);
    ImGui::PopID();

    if (edited)
    {
        syntax.Highlight(text);
        syntax.error.clear();
        syntax.errorLine = 0;
        checkAt = ImGui::GetTime() + .2;
    }
    if (checkAt && ImGui::GetTime() >= checkAt)
    {
        syntax.Check(text);
        checkAt = 0;
    }
    if (parent->DC.ChildWindows.Size > children)
    {
        auto* child = parent->DC.ChildWindows[children];
        if (child->ChildId == id && !child->SkipItems)
        {
            auto* state = ImGui::GetInputTextState(id);
            const bool active = state && (ImGui::IsItemActive() ||
                ImGui::GetActiveID() == ImGui::GetWindowScrollbarID(child, ImGuiAxis_Y));
            const float scrollX = active ? state->Scroll.x : 0.f;
            const float y = child->Pos.y + padding.y - child->Scroll.y;
            const float x = child->Pos.x + padding.x - scrollX;
            const auto clip = child->InnerClipRect;
            auto* numbers = parent->DrawList;
            auto* code = child->DrawList;
            numbers->PushClipRect({origin.x, clip.Min.y}, {child->Pos.x, clip.Max.y}, true);
            numbers->AddRectFilled(origin, {child->Pos.x, clip.Max.y}, IM_COL32(19, 24, 32, 255));
            code->PushClipRect(clip.Min, clip.Max);
            const int first = std::max(0, static_cast<int>(std::floor((clip.Min.y - y) / fontSize)));
            for (int i = first; i < static_cast<int>(syntax.lines.size()); ++i)
            {
                const float top = y + i * fontSize;
                if (top >= clip.Max.y)
                {
                    break;
                }
                const bool error = i + 1 == syntax.errorLine;
                const auto number = std::to_string(i + 1);
                const float left = child->Pos.x - 7 - ImGui::CalcTextSize(number.c_str()).x;
                numbers->AddText({left, top}, error ? IM_COL32(255, 125, 106, 255) :
                    IM_COL32(145, 158, 180, 255), number.c_str());
                if (error)
                {
                    code->AddRectFilled({clip.Min.x, top}, {clip.Max.x, top + fontSize},
                                        IM_COL32(239, 74, 74, 45));
                }
                float pen = x;
                for (const auto& span : syntax.lines[i].spans)
                {
                    if (pen >= clip.Max.x)
                    {
                        break;
                    }
                    const auto* begin = text.data() + span.begin;
                    const auto* end = text.data() + span.end;
                    code->AddText({pen, top}, tokenColor(span.kind, {begin, span.end - span.begin}), begin, end);
                    pen += ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0, begin, end).x;
                }
            }
            code->PopClipRect();
            numbers->PopClipRect();
        }
    }

    if (syntax.error.empty())
        ImGui::TextDisabled("%zu 行   %s", syntax.lines.size(), checkAt ? "確認中..." : "構文 OK");
    else
    {
        ImGui::TextColored({1, .55f, .4f, 1}, "%s", syntax.error.c_str());
        ImGui::SetItemTooltip("%s", syntax.error.c_str());
    }
    return edited;
}

Playground::~Playground()
{
    if (texture) SDL_DestroyTexture(texture);
}

bool Playground::draw(SDL_Renderer* renderer)
{
    if (!initialized)
    {
        initialized = true;
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING, Runtime::W, Runtime::H);

        source = samples[0].code;
        bool restored = false;
        // ソースツリーから起動した場合だけ、プロジェクト内に下書きを保存する。
        if (SDL_GetPathInfo("Studio/ToyLua/Playground.cpp", nullptr) &&
            SDL_GetPathInfo("CMakeLists.txt", nullptr))
        {
            draftPath = "Studio/ToyLua/draft.lua";
            size_t length;
            if (void* data = SDL_LoadFile(draftPath.c_str(), &length))
            {
                source.assign(static_cast<char*>(data), length);
                SDL_free(data);
                restored = true;
            }
        }
        else saved = false;
        openDocument();
        if (!restored) runtime.start(source);
    }

    if (ImGui::Button("< 戻る"))
    {
        runtime.stop();
        return false;
    }
    ImGui::SameLine();
    ImGui::TextUnformatted("ToyLua 0.2");
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(22, 121, 98, 255));
    if (ImGui::Button("実行  F5") || ImGui::IsKeyPressed(ImGuiKey_F5, false))
        runtime.start(source);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::BeginDisabled(!running());
    if (ImGui::Button("停止"))
    {
        runtime.stop();
        runtime.output += "\n停止しました";
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("サンプル")) ImGui::OpenPopup("examples");
    if (ImGui::BeginPopup("examples"))
    {
        ImGui::TextDisabled("コードを置き換えます");
        for (auto& sample : samples)
            if (ImGui::MenuItem(sample.title))
            {
                if (previous.empty()) previous = source;
                source = sample.code;
                openDocument();
                runtime.start(source);
            }
        ImGui::EndPopup();
    }
    if (!previous.empty())
    {
        ImGui::SameLine();
        if (ImGui::Button("前のコード"))
        {
            source.swap(previous);
            previous.clear();
            openDocument();
            runtime.stop();
            changed = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("命令表")) ImGui::OpenPopup("help");
    if (ImGui::BeginPopup("help"))
    {
        ImGui::TextUnformatted(R"(左上が (0, 0)  右下が (639, 479)
c は色番号。省略時は現在の色を使用
cls(c)   画面を消去（初期値は黒）
color(c) / color(r, g, b)   描画色
pset(x, y, c)   点を描く
preset(x, y)   点を黒に戻す
point(x, y)   色番号または RGB を取得
line(x1, y1, x2, y2, c)   線
box(x1, y1, x2, y2, c)   長方形
boxfill(x1, y1, x2, y2, c)   塗りつぶし
circle(x, y, r, c)   円
paint(x, y, c)   同じ色の領域を塗る
print(...)   コンソールに表示)");
        ImGui::EndPopup();
    }

    const auto available = ImGui::GetContentRegionAvail();
    float width = available.x * .48f;
    float height = std::max(150.f, available.y * .72f);
    ImGui::BeginChild("editor", {width, height});
    ImGui::TextUnformatted("Lua");
    ImGui::SameLine();
    if (!previous.empty() && saved) ImGui::TextDisabled("編集すると下書きに保存");
    else if (saved) ImGui::TextDisabled("下書きは自動保存");
    else ImGui::TextColored({1,.5f,.4f,1}, "保存できません");
    if (!draftPath.empty()) ImGui::SetItemTooltip("%s", draftPath.c_str());
    if (drawEditor())
        changed = true;
    ImGui::EndChild();
    if (changed)
    {
        saved = !draftPath.empty() && SDL_SaveFile(draftPath.c_str(), source.data(), source.size());
        changed = false;
    }

    Uint64 start = SDL_GetTicksNS();
    while (running() && SDL_GetTicksNS() - start < 5000000) runtime.step();
    if (texture && runtime.dirty)
        runtime.dirty = !SDL_UpdateTexture(texture, nullptr, runtime.pixels.data(), Runtime::W * 4);

    ImGui::SameLine();
    ImGui::BeginChild("canvas", {0, height});
    ImGui::TextUnformatted("Canvas   640 x 480");
    auto space = ImGui::GetContentRegionAvail();
    float w = std::max(1.f, std::min(space.x, (space.y - ImGui::GetFrameHeightWithSpacing()) * 4/3));
    if (texture)
    {
        const float pixels = w * ImGui::GetIO().DisplayFramebufferScale.x;
        SDL_SetTextureScaleMode(texture, pixels < Runtime::W ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        ImGui::Image((ImTextureID)(intptr_t)texture, {w, w*.75f});
    }
    else ImGui::TextUnformatted("描画を初期化できません");
    if (ImGui::IsItemHovered() && texture)
    {
        auto mouse = ImGui::GetMousePos(), pos = ImGui::GetItemRectMin();
        ImGui::SetTooltip("(%d, %d)", int((mouse.x-pos.x)*640/w), int((mouse.y-pos.y)*640/w));
    }
    float size = std::max(2.f, (space.x - 32) / 16);
    for (int i = 0; i < 16; ++i)
    {
        if (i) ImGui::SameLine(0, 2);
        ImGui::PushID(i);
        auto c = Runtime::palette[i];
        ImGui::ColorButton("##ink", {float(c>>16)/255, float((c>>8)&255)/255, float(c&255)/255, 1},
            ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, {size, ImGui::GetFrameHeight()});
        ImGui::SetItemTooltip("color(%d)", i);
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SeparatorText(running() ? "Console   /   実行中" : "Console");
    ImGui::BeginChild("output", {0,0});
    if (runtime.failed) ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255,140,125,255));
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(runtime.output.c_str());
    ImGui::PopTextWrapPos();
    if (runtime.failed) ImGui::PopStyleColor();
    ImGui::EndChild();
    return true;
}
}
