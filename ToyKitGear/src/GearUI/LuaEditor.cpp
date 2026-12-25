#include "GearUI/LuaEditor.h"
#include "GearUI/ImeOverlay.h"
#include "GearUI/LuaEditing.h"
#include "GearUI/LuaEditorStyle.h"
#include "GearUI/Text.h"
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <cmath>

namespace toy::kit::gear {
void LuaEditor::Open(const std::string& text)
{
    ++mDocument;
    cursor = std::string::npos;
    inputId = 0;
    seek = -1;
    mSource.Highlight(text);
    mSource.SetDiagnostic(mCheck(text));
    mCheckAt = 0;
}

bool LuaEditor::Focused() const
{
    return inputId && ImGui::GetActiveID() == inputId;
}

void LuaEditor::Jump(int line)
{
    if (line > 0 && !mSource.lines.empty())
        Seek(mSource.lines[std::min(size_t(line), mSource.lines.size()) - 1].offset);
}

bool LuaEditor::ExitRequested() const
{
    if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false))
    {
        return false;
    }
    // Let another field (e.g. API search) process its own Escape. The Lua
    // widget would otherwise revert the entire buffer to its focus snapshot.
    if (ImGui::GetActiveID() && ImGui::GetActiveID() != inputId)
    {
        return false;
    }
    if (inputId && ImGui::GetActiveID() == inputId)
    {
        ImGui::ClearActiveID();
    }
    return true;
}

// Lua の本文編集と診断表示をまとめ、選択中のスクリプトへの変更を受け付ける。
bool LuaEditor::Draw(std::string& text, float height, const LuaLanguage& language)
{
    ImGui::PushID(this);
    ImGui::PushID(mDocument);
    // コードは桁がそろう等幅フォントで表示する。
    const auto& fonts = ImGui::GetIO().Fonts->Fonts;
    ImGui::PushFont(fonts.Size > 1 ? fonts[1] : nullptr, lua_editor::FontSize);
    auto* parent = ImGui::GetCurrentWindow();
    const auto origin = ImGui::GetCursorScreenPos();
    const float fontSize = ImGui::GetFontSize();
    const float gutter = ImGui::CalcTextSize(std::to_string(std::max<size_t>(99, mSource.lines.size())).c_str()).x + 12;
    const float width = ImGui::GetContentRegionAvail().x;
    const auto padding = ImGui::GetStyle().FramePadding;
    const auto id = ImGui::GetID("##source");
    inputId = id;
    const int children = parent->DC.ChildWindows.Size;
    ImGui::SetCursorScreenPos({origin.x + gutter, origin.y});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, lua_editor::Background);
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_InputTextCursor, IM_COL32(255, 255, 255, 255));
    if (seek >= 0)
    {
        ImGui::SetKeyboardFocusHere();
    }
    struct Input { LuaEditor& editor; const LuaLanguage& language; char key = 0; } input{*this, language};
    auto& io = ImGui::GetIO();
    if (Focused() && !ImeOverlay::Composing())
    {
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Slash)) input.key = '/';
        if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Tab)) input.key = '\b';
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::ClearActiveID();
    }
    const bool edited = ImGui::InputTextMultiline("##source", &text,
        {std::max(1.f, width - gutter), height}, ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_CallbackAlways,
        [](ImGuiInputTextCallbackData* data) {
            auto& context = *static_cast<Input*>(data->UserData);
            auto& editor = context.editor;
            if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
            {
                auto& io = ImGui::GetIO();
                const auto c = data->EventChar;
                if (!ImeOverlay::Composing() && !io.KeyCtrl && !ImGui::IsKeyDown(ImGuiKey_Insert) && c < 128 &&
                    (c == '\n' || c == '\t' || (io.InputQueueCharacters.Size == 1 &&
                        editing::pairs.find(char(c)) != std::string_view::npos)))
                {
                    context.key = char(c);
                    return 1;
                }
                return 0;
            }
            if (context.key == '\t' && context.language.complete && !data->HasSelection())
                context.language.complete(*data);
            else if (context.key)
                editing::Edit(*data,editor.mSource,context.key);
            if (editor.seek >= 0)
            {
                data->SelectionStart = data->SelectionEnd = data->CursorPos =
                    std::min(data->BufTextLen, editor.seek);
                editor.seek = -1;
            }
            editor.cursor = size_t(data->CursorPos);
            return 0;
        }, &input);
    ImGui::PopStyleColor(3);

    if (edited)
    {
        mSource.Highlight(text);
        mSource.error.clear();
        mSource.errorLine = 0;
        mCheckAt = ImGui::GetTime() + .2;
    }
    if (mCheckAt && ImGui::GetTime() >= mCheckAt)
    {
        mSource.SetDiagnostic(mCheck(text));
        mCheckAt = 0;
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
            numbers->AddRectFilled(origin, {child->Pos.x, clip.Max.y}, lua_editor::Gutter);
            code->PushClipRect(clip.Min, clip.Max);
            auto match = editing::Match(mSource,text,Focused() ? cursor : text.npos);
            const int first = std::max(0, static_cast<int>(std::floor((clip.Min.y - y) / fontSize)));
            for (int i = first; i < static_cast<int>(mSource.lines.size()); ++i)
            {
                const float top = y + i * fontSize;
                if (top >= clip.Max.y)
                {
                    break;
                }
                const bool error = i + 1 == mSource.errorLine;
                const auto number = std::to_string(i + 1);
                const float left = child->Pos.x - 7 - ImGui::CalcTextSize(number.c_str()).x;
                numbers->AddText({left, top}, error ? lua_editor::ErrorNumber :
                    lua_editor::LineNumber, number.c_str());
                if (error)
                {
                    code->AddRectFilled({clip.Min.x, top}, {clip.Max.x, top + fontSize},
                                        lua_editor::ErrorLine);
                }
                else if (Focused() && cursor <= text.size() && cursor >= mSource.lines[i].offset &&
                         (size_t(i+1) == mSource.lines.size() || cursor < mSource.lines[i+1].offset))
                {
                    code->AddRectFilled({clip.Min.x, top}, {clip.Max.x, top + fontSize},
                                        IM_COL32(150, 175, 210, 24));
                }
                for (auto p : {match.first, match.second})
                {
                    auto start = mSource.lines[i].offset;
                    if (p >= start && p < text.size() && (size_t(i+1) == mSource.lines.size() || p < mSource.lines[i+1].offset))
                    {
                        float px = x + ImGui::CalcTextSize(text.data()+start,text.data()+p).x;
                        code->AddRectFilled({px,top},{px+fontSize*.6f,top+fontSize},IM_COL32(220,190,90,90));
                    }
                }
                float pen = x;
                for (const auto& span : mSource.lines[i].spans)
                {
                    if (pen >= clip.Max.x)
                    {
                        break;
                    }
                    const auto* begin = text.data() + span.begin;
                    const auto* end = text.data() + span.end;
                    const auto help = span.kind == LuaSource::Kind::Function && language.help
                        ? language.help(text, span.begin, {begin, span.end - span.begin}) : std::string{};
                    code->AddText({pen, top}, lua_editor::TokenColor(span.kind, !help.empty()), begin, end);
                    const float leftEdge = pen;
                    pen += ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0, begin, end).x;
                    if (!help.empty() && clip.Contains(ImGui::GetMousePos()) &&
                        ImGui::IsMouseHoveringRect({leftEdge, top}, {pen, top + fontSize}))
                        ImGui::SetTooltip("%s", help.c_str());
                }
            }
            code->PopClipRect();
            numbers->PopClipRect();
        }
    }

    ImGui::PopFont();

    if (cursor != std::string::npos && !mSource.lines.empty())
    {
        const auto pos = std::min(cursor, text.size());
        const auto next = std::upper_bound(mSource.lines.begin(), mSource.lines.end(), pos,
            [](size_t p, const LuaSource::Line& line) { return p < line.offset; });
        const auto column = ImTextCountCharsFromUtf8(text.data() + (next - 1)->offset, text.data() + pos);
        ImGui::TextDisabled(Tr("Ln %d  Col %d"), int(next - mSource.lines.begin()), column + 1);
        ImGui::SameLine();
    }
    if (!mSource.error.empty())
    {
        if (mSource.errorLine > 0)
        {
            if (ImGui::SmallButton(Label("Go to error")))
            {
                Jump(mSource.errorLine);
            }
            ImGui::SameLine();
        }
        ImGui::TextColored({1, .55f, .4f, 1}, "%s", mSource.error.c_str());
        ImGui::SetItemTooltip("%s", mSource.error.c_str());
    }
    else
    {
        ImGui::TextDisabled(Tr("%zu lines   %s"), mSource.lines.size(), mCheckAt ? Tr("Checking...") : Tr("Syntax OK"));
    }
    ImGui::PopID();
    ImGui::PopID();
    return edited;
}

} // namespace toy::kit::gear
