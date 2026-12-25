#include "Playground.h"
#include "Workspace.h"
#include "Commands.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <cmath>
#include <cctype>
#include <imgui_stdlib.h>
#include <algorithm>

namespace toylua
{
namespace
{
struct Sample { const char* title; const char* code; const char* file = nullptr; };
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
)"},
    {"夜の街", R"(-- 低解像度の街を描いてみよう
screen(320, 200)
palette(1, 22, 24, 60)
palette(14, 255, 215, 120)
cls(1)
circlefill(252, 42, 24, 14)
circlefill(262, 36, 21, 1)
for i = 1, 80 do
    pset(math.random(319), math.random(110), 15)
end
for x = 0, 319, 24 do
    local y = math.random(85, 155)
    boxfill(x, y, x+22, 199, 0)
    for j = y+6, 190, 10 do
        boxfill(x+5, j, x+9, j+5, 14)
    end
end
text(12, 12, "夜の街", 15)
-- savepng("night.png")
)"},
    {"スタンプ", R"(-- 左上の絵をコピーして並べる
screen(320, 240)
ellipse(32, 32, 24, 20, 11)
arc(32, 32, 12, 0, 180, 14)
circlefill(23, 26, 2, 15)
circlefill(41, 26, 2, 15)
local face = get(0, 0, 63, 63)
for i = 1, 4 do
    put(i*64, i*35, face)
end
)"},
    {"回る立体", R"(-- 45 を変えると回転速度が変わります
screen(320, 240)
camera(0, 4, 8)
lookat(0, 1, 0)
while true do
    cls(0)
    floor3d(8, 8, 1)
    rotateY(time() * 45)
    cube(-1.5, 1, 0, 2, 12)
    sphere(1.5, 1, 0, 1, 11)
    line3d(0, 0, 0, 0, 3, 0, 14)
    text(8, 8, "ToyLua 3D", 15)
    flip()
end
)"},
    {"3D迷路", "", "Studio/ToyLua/Examples/Maze3D.lua"},
    {"太陽系", "", "Studio/ToyLua/Examples/SolarSystem.lua"},
    {"星空シューティング", "", "Studio/ToyLua/Examples/StarPatrol.lua"},
    {"ボール", R"(-- 左右キーでスピードを変える
local x, dx = 100, 3
while true do
    cls(0)
    if key("right") then dx = 4 end
    if key("left") then dx = -4 end
    x = x + dx
    if x >= 620 or x <= 20 then
        dx = -dx
    end
    circle(x, 240, 18, 14)
    paint(x, 240, 14)
    wait()
end
)"},
    {"お絵かき", R"(-- 左ボタンで描く。スペースで消す
while true do
    if mouseButton() then
        circle(mouseX(), mouseY(), 8, 11)
    end
    if key("space") then cls() end
    flip()
end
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
        if (token != "print" && std::ranges::find(commands, token, &Command::name) != std::end(commands))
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
    if (seek >= 0) ImGui::SetKeyboardFocusHere();
    const bool edited = ImGui::InputTextMultiline("##source", &text,
        {std::max(1.f, width - gutter), height}, ImGuiInputTextFlags_CallbackAlways | ImGuiInputTextFlags_CallbackCompletion,
        [](ImGuiInputTextCallbackData* data) {
            auto& jump = *static_cast<int*>(data->UserData);
            if (jump >= 0)
            {
                data->CursorPos = data->SelectionStart = data->SelectionEnd = std::min(jump, data->BufTextLen);
                jump = -1;
            }
            if (data->EventFlag != ImGuiInputTextFlags_CallbackCompletion) return 0;
            int pos = data->CursorPos;
            int start = pos;
            while (start && std::isalpha(static_cast<unsigned char>(data->Buf[start-1]))) --start;
            std::string_view prefix(data->Buf + start, size_t(pos-start));
            if (prefix.empty()) data->InsertChars(pos, "    ");
            else for (auto& cmd : commands)
            {
                if (!cmd.name().starts_with(prefix)) continue;
                std::string suffix(cmd.name().substr(prefix.size()));
                if (data->Buf[pos] != '(') suffix += "()";
                data->InsertChars(pos, suffix.c_str());
                if (suffix.ends_with("()"))
                    data->SelectionStart = data->SelectionEnd = --data->CursorPos;
                break;
            }
            return 0;
        }, &seek);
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
                    float leftEdge = pen;
                    pen += ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0, begin, end).x;
                    if (span.kind == character_designer::LuaSource::Kind::Function &&
                        ImGui::IsMouseHoveringRect({leftEdge, top}, {pen, top+fontSize}) &&
                        clip.Contains(ImGui::GetMousePos()))
                    {
                        auto word = std::string_view(begin, span.end - span.begin);
                        for (auto& cmd : commands)
                            if (word == cmd.name()) ImGui::SetTooltip("%s  %s", cmd.signature.data(), cmd.help);
                    }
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
        if (syntax.errorLine > 0)
        {
            if (ImGui::SmallButton("移動"))
                seek = int(syntax.lines[std::min(size_t(syntax.errorLine), syntax.lines.size()) - 1].offset);
            ImGui::SameLine();
        }
        ImGui::TextColored({1, .55f, .4f, 1}, "%s", syntax.error.c_str());
        ImGui::SetItemTooltip("%s", syntax.error.c_str());
    }
    return edited;
}

Playground::~Playground()
{
    if (texture) SDL_DestroyTexture(texture);
}

void Playground::select(size_t index)
{
    runtime.stop();
    tabs[current].saved = saved;
    tabs[current].text.swap(source);
    current = index;
    tabs[current].text.swap(source);
    openDocument();
    saved = tabs[current].saved;
    seek = -1;
}

void Playground::addTab(std::string name, std::string text)
{
    tabs.push_back({std::move(name), std::move(text)});
    select(tabs.size() - 1);
}

void Playground::fileMenu()
{
    bool dialog = false;
    if (ImGui::Button("ファイル")) ImGui::OpenPopup("files");
    if (ImGui::BeginPopup("files"))
    {
        if (ImGui::MenuItem("新規作成")) { newFile = true; dialog = true; }
        if (ImGui::MenuItem("保存", "Ctrl/Cmd+S")) changed = true;
        if (ImGui::MenuItem("名前を付けて保存")) { newFile = false; dialog = true; }
        if (ImGui::MenuItem("タブを閉じる", nullptr, false, current != 0 && saved))
        {
            size_t old = current;
            select(old - 1);
            tabs.erase(tabs.begin() + old);
        }
        ImGui::SeparatorText("Workspace");
        for (const auto& name : workspace::files())
        {
            if (!ImGui::MenuItem(name.c_str())) continue;
            auto found = std::find_if(tabs.begin(), tabs.end(), [&](const Tab& t){ return t.name == name; });
            if (found != tabs.end()) select(size_t(found - tabs.begin()));
            else
            {
                std::string text;
                if (workspace::load(name, text)) addTab(name, std::move(text));
                else notice = "読み込み失敗";
            }
        }
        ImGui::EndPopup();
    }
    if (dialog)
    {
        filename.clear();
        notice.clear();
        ImGui::OpenPopup("Workspace");
    }
    if (ImGui::BeginPopupModal("Workspace", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted(newFile ? "新規作成" : "名前を付けて保存");
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool enter = ImGui::InputText("ファイル名", &filename, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::TextUnformatted(notice.c_str());
        if (ImGui::Button("保存") || enter)
        {
            auto name = filename.ends_with(".lua") ? filename : filename + ".lua";
            auto text = newFile ? std::string{} : source;
            bool open = std::ranges::find(tabs, name, &Tab::name) != tabs.end();
            if (!open && workspace::save(name, text, true))
            {
                addTab(name, std::move(text));
                notice.clear();
                ImGui::CloseCurrentPopup();
            }
            else notice = "保存できません。名前の重複や記号を確認してください";
        }
        ImGui::SameLine();
        if (ImGui::Button("キャンセル")) { notice.clear(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

static void readKeys(Runtime& r)
{
    r.keys.clear();
    if (ImGui::GetIO().WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) return;
    auto record = [&](ImGuiKey key, const char* name) {
        if (ImGui::IsKeyDown(key)) r.keys.insert(name);
        if (ImGui::IsKeyPressed(key, false) && r.pressed.size() < 64) r.pressed.emplace_back(name);
    };
    record(ImGuiKey_LeftArrow, "left");
    record(ImGuiKey_RightArrow, "right");
    record(ImGuiKey_UpArrow, "up");
    record(ImGuiKey_DownArrow, "down");
    record(ImGuiKey_Space, "space");
    record(ImGuiKey_Enter, "enter");
    record(ImGuiKey_Escape, "escape");
    for (int i = 0; i < 36; ++i)
    {
        char name[] = {"0123456789abcdefghijklmnopqrstuvwxyz"[i], 0};
        record(ImGuiKey(ImGuiKey_0+i), name);
    }
}

void Playground::suspend()
{
    tabs[current] = {tabs[current].name, source, saved};
    suspended = std::move(tabs);
    resumeIndex = current;
}

bool Playground::draw(SDL_Renderer* renderer)
{
    if (!initialized && resuming())
    {
        initialized = true;
        tabs.swap(suspended);
        current = resumeIndex;
        source.swap(tabs[current].text);
        saved = tabs[current].saved;
        openDocument();
    }
    if (!initialized)
    {
        initialized = true;
        tabs.push_back({"draft.lua", {}});
        bool restored = workspace::load("draft.lua", source);
        if (!restored)
        {
            source = samples[0].code;
            size_t length;
            if (workspace::ready())
            {
                if (void* data = SDL_LoadFile("Studio/ToyLua/draft.lua", &length))
                {
                    source.assign(static_cast<char*>(data), length);
                    SDL_free(data);
                    restored = true;
                    saved = workspace::save("draft.lua", source, true);
                }
            }
            else saved = false;
        }
        openDocument();
        if (!restored) runtime.start(source);
    }

    if (ImGui::Button("< 戻る"))
    {
        runtime.stop();
        return false;
    }
    ImGui::SameLine();
    ImGui::TextUnformatted("ToyLua 0.7");
    ImGui::SameLine();
    fileMenu();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteGlobal)) changed = true;
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(22, 121, 98, 255));
    if (ImGui::Button("実行  F5") || ImGui::IsKeyPressed(ImGuiKey_F5, false))
    {
        ImGui::ClearActiveID();
        runtime.start(source);
    }
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ImGui::Button("ToyLib F6") || ImGui::IsKeyPressed(ImGuiKey_F6, false))
    {
        previewRequested = true;
    }
    ImGui::SetItemTooltip("実験版：ゲーム画面で3Dを実行。Esc で編集に戻る");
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
        for (auto& sample : samples)
            if (ImGui::MenuItem(sample.title))
            {
                std::string name;
                for (int i = 1; i <= 999; ++i)
                {
                    name = std::string(sample.title) + std::to_string(i) + ".lua";
                    if (!workspace::ready() || !std::filesystem::exists(workspace::pathFor(name))) break;
                }
                if (workspace::ready() && std::filesystem::exists(workspace::pathFor(name))) break;
                std::string code = sample.code;
                if (sample.file)
                {
                    size_t length;
                    void* data = SDL_LoadFile(sample.file, &length);
                    if (!data)
                    {
                        notice = "サンプルを読み込めません";
                        break;
                    }
                    code.assign(static_cast<char*>(data), length);
                    SDL_free(data);
                }
                notice.clear();
                addTab(name, std::move(code));
                saved = workspace::save(name, source, true);
                runtime.start(source);
            }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("命令表")) ImGui::OpenPopup("help");
    ImGui::SetNextWindowSizeConstraints({0,0}, {ImGui::GetIO().DisplaySize.x*.9f,
                                              ImGui::GetIO().DisplaySize.y*.8f});
    if (ImGui::BeginPopup("help"))
    {
        ImGui::TextDisabled("Tab で命令を補完。c は色番号（省略可）");
        for (auto& cmd : commands) ImGui::Text("%s   %s", cmd.signature.data(), cmd.help);
        ImGui::EndPopup();
    }
    if (ImGui::BeginTabBar("scripts", ImGuiTabBarFlags_FittingPolicyScroll))
    {
        for (size_t i = 0; i < tabs.size(); ++i)
        {
            if (ImGui::BeginTabItem(tabs[i].name.c_str(), nullptr, i == current ? ImGuiTabItemFlags_SetSelected : 0))
            {
                ImGui::EndTabItem();
            }
            if (ImGui::IsItemClicked() && current != i) select(i);
        }
        ImGui::EndTabBar();
    }

    const auto available = ImGui::GetContentRegionAvail();
    // 通常サイズではほぼ半分ずつ。広い画面ではコードに多くの幅を割り当てる。
    const float em = ImGui::GetFontSize();
    const float canvasWidth = std::min({available.x * .52f, available.x * .30f + 9 * em, 36 * em});
    const float width = split > 0 ? available.x * split : available.x - canvasWidth;
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const float console = std::clamp(available.y * .22f, ImGui::GetFrameHeightWithSpacing() + 3 * line,
                                     ImGui::GetFrameHeightWithSpacing() + 6 * line);
    const float height = std::max(150.f, available.y - console);
    ImGui::BeginChild("editor", {width, height});
    ImGui::TextUnformatted("Lua");
    ImGui::SameLine();
    if (!notice.empty()) ImGui::TextUnformatted(notice.c_str());
    else if (saved) ImGui::TextDisabled("自動保存  /  Tab で補完");
    else ImGui::TextColored({1,.5f,.4f,1}, "保存できません");
    ImGui::SetItemTooltip("Studio/ToyLua/Workspace/%s", tabs[current].name.c_str());
    if (drawEditor())
        changed = true;
    ImGui::EndChild();
    if (changed)
    {
        saved = workspace::save(tabs[current].name, source);
        notice.clear();
        changed = false;
    }

    ImGui::SameLine(0, 2);
    ImGui::InvisibleButton("split", {6, height});
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    ImGui::SetItemTooltip("ドラッグで幅を調整 / ダブルクリックで自動配置");
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        split = 0.f;
    else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left) && available.x > 0)
    {
        const float limit = std::max(.75f, 1.f - 14 * em / available.x);
        split = std::clamp((width + ImGui::GetIO().MouseDelta.x) / available.x, .25f, limit);
    }

    if (running())
    {
        readKeys(runtime);
        runtime.frame();
    }
    const int widthPx = runtime.width, heightPx = runtime.height;
    if (!texture || texture->w != widthPx || texture->h != heightPx)
    {
        if (texture) SDL_DestroyTexture(texture);
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING, widthPx, heightPx);
        runtime.dirty = true;
    }
    if (texture && runtime.dirty && (!runtime.animated || runtime.paused || !running()))
        runtime.dirty = !SDL_UpdateTexture(texture, nullptr, runtime.render(), widthPx * 4);

    ImGui::SameLine();
    ImGui::BeginChild("canvas", {0, height});
    ImGui::Text("Canvas   %d x %d", widthPx, heightPx);
    float aspect = float(widthPx) / float(heightPx);
    auto space = ImGui::GetContentRegionAvail();
    const float maxHeight = std::max(1.f, space.y - ImGui::GetFrameHeightWithSpacing());
    float w = std::min(std::max(1.f, space.x), maxHeight * aspect);
    if (texture)
    {
        const float pixels = w * ImGui::GetIO().DisplayFramebufferScale.x;
        SDL_SetTextureScaleMode(texture, pixels < widthPx ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        ImGui::Image((ImTextureID)(intptr_t)texture, {w, w/aspect});
    }
    else ImGui::TextUnformatted("描画を初期化できません");
    runtime.mouseX = runtime.mouseY = -1;
    std::fill_n(runtime.buttons, 3, false);
    if (ImGui::IsItemHovered() && texture)
    {
        auto mouse = ImGui::GetMousePos(), pos = ImGui::GetItemRectMin();
        runtime.mouseX = std::clamp(int((mouse.x-pos.x)*float(widthPx)/w), 0, widthPx-1);
        runtime.mouseY = std::clamp(int((mouse.y-pos.y)*float(widthPx)/w), 0, heightPx-1);
        for (int i = 0; i < 3; ++i) runtime.buttons[i] = ImGui::IsMouseDown(i);
        if (!running()) ImGui::SetTooltip("(%d, %d)", runtime.mouseX, runtime.mouseY);
    }
    float size = std::max(2.f, (space.x - 32) / 16);
    for (int i = 0; i < 16; ++i)
    {
        if (i) ImGui::SameLine(0, 2);
        ImGui::PushID(i);
        auto c = runtime.palette[i];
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
