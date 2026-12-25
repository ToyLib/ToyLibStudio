#pragma once

#include "Project.h"
#include "LuaAssist.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <cmath>
#include "GearUI/Text.h"

using toy::kit::gear::Tr;

namespace character_designer {
using toy::kit::gear::Label;

// 入力・選択・Undo・IME は標準の複数行エディタを使う。子ウィンドウのスクロール位置に
// 合わせて本文だけを色付きで描く。ImGui の内部 API への依存はこのクラスに限定する。
class LuaEditor
{
public:
    void Open(const std::string& text)
    {
        ++mDocument;
        cursor = std::string::npos;
        seek = -1;
        mSource.Highlight(text);
        mUsage = ScanActions(text, mSource);
        mSource.Check(text);
        mCheckAt = 0;
    }

    const ActionUsage& Assist(std::string& text, const rt::CharacterRegistry& registry,
                const CharacterDesc& actor)
    {
        if (ImGui::BeginCombo(Label("Insert hook"), Tr("Choose callback")))
        {
            const auto pos = text.rfind("return ");
            const auto name = pos == text.npos ? "" : text.substr(pos + 7, text.find_first_of(" \t\r\n",pos+7) - pos - 7);
            for (std::string hook : {"onEnter","onExit","onSuspend","onResume","onTick","onInput"})
            {
                auto signature = name + ":" + hook;
                ImGui::BeginDisabled(name.empty() || text.find(signature) != text.npos);
                if (ImGui::Selectable(hook.c_str()))
                {
                    std::string args = hook == "onTick" ? ", dt" : hook == "onInput" ? ", input" : "";
                    text.insert(pos, "function " + signature + "(ctx" + args + ")\n    \nend\n\n");
                    Open(text);
                }
                ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        auto& usage = mUsage;
        for (const auto& lit : usage.literals)
        {
            const auto value = text.substr(lit.begin, lit.end - lit.begin);
            if (lit.closed && !registry.actions.contains(value))
            {
                ImGui::PushID(int(lit.begin));
                if (ImGui::SmallButton(("Unknown Action  L" + std::to_string(lit.line) + "  " + value).c_str()))
                {
                    Jump(lit.line);
                }
                ImGui::PopID();
            }
            if (cursor < lit.begin || cursor > lit.end)
            {
                continue;
            }
            auto prefix = text.substr(lit.begin, cursor - lit.begin);
            for (const auto& [id, spec] : registry.actions)
            {
                if (!id.starts_with(prefix) || (id == value && lit.closed))
                {
                    continue;
                }
                bool restricted = spec.playerOnly && actor.role != toy::kit::CharacterRole::Player;
                auto label = id + (spec.requiresInput ? "  + input" : "") + "   " + spec.description +
                             (restricted ? Tr("  Player only") : "");
                if (ImGui::Selectable(label.c_str()))
                {
                    auto replacement = lit.Complete(text, spec);
                    text.replace(lit.begin, lit.end - lit.begin + size_t(lit.closed), replacement);
                    Open(text);
                    seek = int(lit.begin + replacement.size());
                    return usage;
                }
            }
        }
        return usage;
    }

    bool ExitRequested() const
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
    void Draw(std::string& text, float height)
    {
        ImGui::PushID(mDocument);
        // コードは桁がそろう等幅フォントで表示する。
        const auto& fonts = ImGui::GetIO().Fonts->Fonts;
        ImGui::PushFont(fonts.Size > 1 ? fonts[1] : nullptr, 0.f);
        auto* parent = ImGui::GetCurrentWindow();
        const auto origin = ImGui::GetCursorScreenPos();
        const float fontSize = ImGui::GetFontSize();
        const float gutter = ImGui::CalcTextSize("00000").x + 12;
        const float width = ImGui::GetContentRegionAvail().x;
        const auto padding = ImGui::GetStyle().FramePadding;
        const auto id = ImGui::GetID("##source");
        inputId = id;
        const int children = parent->DC.ChildWindows.Size;
        ImGui::SetCursorScreenPos({origin.x + gutter, origin.y});
        ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(25, 30, 40, 255));
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_InputTextCursor, IM_COL32(255, 255, 255, 255));
        if (seek >= 0)
        {
            ImGui::SetKeyboardFocusHere();
        }
        const bool edited = ImGui::InputTextMultiline("##source", &text,
            {std::max(1.f, width - gutter), height}, ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackAlways,
            [](ImGuiInputTextCallbackData* data) {
                auto& editor = *static_cast<LuaEditor*>(data->UserData);
                if (editor.seek >= 0)
                {
                    data->SelectionStart = data->SelectionEnd = data->CursorPos =
                        std::min(data->BufTextLen, editor.seek);
                    editor.seek = -1;
                }
                editor.cursor = size_t(data->CursorPos);
                return 0;
            }, this);
        ImGui::PopStyleColor(3);
        ImGui::PopID();

        if (edited)
        {
            mSource.Highlight(text);
            mUsage = ScanActions(text, mSource);
            mSource.error.clear();
            mSource.errorLine = 0;
            mCheckAt = ImGui::GetTime() + .2;
        }
        if (mCheckAt && ImGui::GetTime() >= mCheckAt)
        {
            mSource.Check(text);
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
                numbers->AddRectFilled(origin, {child->Pos.x, clip.Max.y}, IM_COL32(19, 24, 32, 255));
                code->PushClipRect(clip.Min, clip.Max);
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
                    numbers->AddText({left, top}, error ? IM_COL32(255, 125, 106, 255) :
                        IM_COL32(145, 158, 180, 255), number.c_str());
                    if (error)
                    {
                        code->AddRectFilled({clip.Min.x, top}, {clip.Max.x, top + fontSize},
                                            IM_COL32(239, 74, 74, 45));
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
                        code->AddText({pen, top}, Color(span.kind), begin, end);
                        pen += ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0, begin, end).x;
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
            ImGui::TextDisabled("%zu lines   %s", mSource.lines.size(), mCheckAt ? "Checking..." : "Syntax OK");
        }
    }

private:
    ImGuiID inputId = 0;
    size_t cursor = std::string::npos;
    int seek = -1;
    void Jump(int line)
    {
        if (line > 0 && !mSource.lines.empty())
        {
            seek = int(mSource.lines[std::min(size_t(line), mSource.lines.size()) - 1].offset);
        }
    }
    LuaSource mSource;
    ActionUsage mUsage;
    int mDocument = 0;
    double mCheckAt = 0;

    static ImU32 Color(LuaSource::Kind kind)
    {
        using Kind = LuaSource::Kind;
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
};

} // namespace character_designer
