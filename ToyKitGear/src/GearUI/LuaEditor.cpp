#include "GearUI/Theme.h"
#include "GearUI/LuaEditor.h"
#include "GearUI/ImeOverlay.h"
#include "GearUI/LuaEditing.h"
#include "GearUI/LuaEditorStyle.h"
#include "GearUI/Text.h"
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <cmath>

namespace toy::kit::gear {
void LuaEditor::History::Record(const std::string& text, int anchor, int caret)
{
    while (entries.size() > current+1)
    {
        bytes -= entries.back().text.size();
        entries.pop_back();
    }
    entries.push_back({text,anchor,caret});
    bytes += text.size();
    // Always retain at least one undo, even for a very large replacement.
    while (entries.size() > 2 && (entries.size() > 256 || bytes > 16*1024*1024))
    {
        bytes -= entries.front().text.size();
        entries.pop_front();
    }
    current = entries.size()-1;
}

// Build the index once per edit. Rendering and caret motion only need a lookup.
void LuaEditor::Highlight(const std::string& text)
{
    mSource.Highlight(text);
    partners.clear();
    std::vector<size_t> stack;
    auto pair = [&](size_t a, size_t b) {
        partners.emplace(a,b);
        partners.emplace(b,a);
    };
    for (const auto& line : mSource.lines)
    {
        for (const auto& span : line.spans)
        {
            if (span.kind == LuaSource::Kind::String && span.closed && !span.continuation &&
                (text[span.begin] == '"' || text[span.begin] == '\''))
            {
                pair(span.begin,span.end-1);
            }
            if (span.kind != LuaSource::Kind::Plain)
            {
                continue;
            }
            for (size_t p = span.begin; p < span.end; ++p)
            {
                auto k = editing::pairs.find(text[p]);
                if (k >= 6)
                {
                    continue;
                }
                if (k%2 == 0)
                {
                    stack.push_back(p);
                }
                else if (!stack.empty() && text[stack.back()] == editing::pairs[k-1])
                {
                    pair(stack.back(),p);
                    stack.pop_back();
                }
            }
        }
    }
}

void LuaEditor::Open(const std::string& text)
{
    ++mDocument;
    options.clear();
    history = {};
    history.Record(text,0,0);
    search = {};
    selectionStart = selectionEnd = 0;
    replaceTo = -1;
    pending.clear();
    suggesting = false;
    choice = 0;
    cursor = std::string::npos;
    inputId = 0;
    seek = -1;
    Highlight(text);
    mSource.SetDiagnostic(mCheck(text));
    mCheckAt = 0;
}

bool LuaEditor::Focused() const
{
    return inputId && ImGui::GetActiveID() == inputId;
}

// Apply external insertions in the input callback, just like replacements.
void LuaEditor::Insert(size_t offset, std::string value)
{
    Seek(offset);
    replaceTo = seek;
    pending = std::move(value);
    selectTo = seek + int(pending.size());
}

void LuaEditor::Jump(int line)
{
    if (line > 0 && !mSource.lines.empty())
    {
        Seek(mSource.lines[std::min(size_t(line), mSource.lines.size()) - 1].offset);
    }
}

void LuaEditor::Blur()
{
    if (Focused())
    {
        ImGui::ClearActiveID();
    }
    suggesting = false;
}

bool LuaEditor::ExitRequested() const
{
    if (search.open || suggesting || ImeOverlay::Composing() || !ImGui::IsKeyPressed(ImGuiKey_Escape, false))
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

float LuaEditor::SearchBar(const std::string& text)
{
    const float y = ImGui::GetCursorPosY();
    const bool focus = Focused() && !ImeOverlay::Composing() && ImGui::GetIO().KeyCtrl &&
                       ImGui::IsKeyPressed(ImGuiKey_F,false);
    if (focus)
    {
        search.open = true;
        suggesting = false;
        if (selectionEnd > selectionStart)
        {
            search.term = text.substr(selectionStart,selectionEnd-selectionStart);
        }
        ImGui::SetKeyboardFocusHere();
    }
    if (!search.open)
    {
        return 0;
    }
    ImGui::SetNextItemWidth(std::max(60.f,ImGui::GetContentRegionAvail().x-280));
    bool next = ImGui::InputTextWithHint("##find",Tr("Search"),&search.term,
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    bool escape = ImGui::IsItemFocused();
    ImGui::SameLine();
    const bool found = !search.term.empty() && text.find(search.term) != text.npos;
    ImGui::BeginDisabled(!found);
    bool prev = ImGui::Button(Label("Previous"));
    ImGui::SameLine();
    next |= ImGui::Button(Label("Next"));
    ImGui::EndDisabled();
    ImGui::SameLine();
    bool close = ImGui::Button("X##close");
    ImGui::SetNextItemWidth(std::max(60.f,ImGui::GetContentRegionAvail().x-280));
    ImGui::InputTextWithHint("##replace",Tr("Replace"),&search.replacement);
    escape |= ImGui::IsItemFocused();
    ImGui::SameLine();
    ImGui::BeginDisabled(!found);
    bool single = ImGui::Button(Label("Replace"));
    ImGui::SameLine();
    bool all = ImGui::Button(Label("Replace all"));
    ImGui::EndDisabled();
    if (found && (next || prev || single || all))
    {
        auto p = editing::Find(text,search.term,prev || single ? selectionStart : selectionEnd,prev);
        Seek(all ? 0 : p);
        if (single || all)
        {
            replaceTo = all ? int(text.size()) : int(p+search.term.size());
            pending = all ? editing::ReplaceAll(text,search.term,search.replacement) : search.replacement;
            selectTo = seek + int(pending.size());
        }
        else
        {
            selectTo = int(p+search.term.size());
        }
    }
    ImGui::SetNextItemWidth(120);
    bool go = ImGui::InputInt("##line",&search.line,1,10,ImGuiInputTextFlags_EnterReturnsTrue);
    escape |= ImGui::IsItemFocused();
    ImGui::SameLine();
    if (ImGui::Button(Label("Go to line")) || go)
    {
        Jump(search.line);
    }
    if (close || ((escape || Focused()) && !ImeOverlay::Composing() && !suggesting &&
                  ImGui::IsKeyPressed(ImGuiKey_Escape,false)))
    {
        search.open = false;
        ImGui::SetKeyOwner(ImGuiKey_Escape,ImGui::GetID("##close"),ImGuiInputFlags_LockThisFrame);
        ImGui::ClearActiveID();
        Seek(std::min(cursor,text.size()));
    }
    return ImGui::GetCursorPosY()-y;
}

struct LuaEditor::Input
{
    LuaEditor& editor;
    char key{};
    const LuaCompletion* accept{};
    int step{};
    bool restored{};
    bool holdCaret{};

    static int Apply(ImGuiInputTextCallbackData* data)
    {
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
        if (context.holdCaret && editor.cursor <= size_t(data->BufTextLen) && !data->BufDirty)
        {
            data->CursorPos = data->SelectionEnd = int(editor.cursor);
            data->SelectionStart = editor.selectionStart == data->CursorPos ?
                editor.selectionEnd : editor.selectionStart;
        }
        auto& log = editor.history;
        if ((context.step < 0 && log.current > 0) ||
            (context.step > 0 && log.current+1 < log.entries.size()))
        {
            log.current = context.step < 0 ? log.current-1 : log.current+1;
            const auto& saved = log.entries[log.current];
            editing::Replace(*data,0,data->BufTextLen,saved.text,saved.anchor,saved.caret);
            context.restored = true;
        }
        else if (auto c = context.accept; c && c->end <= size_t(data->BufTextLen) &&
            c->begin <= c->end && c->caret <= c->insert.size()+size_t(data->BufTextLen)-c->end)
        {
            int at = int(c->begin+c->caret);
            editing::Replace(*data,int(c->begin),int(c->end),c->insert,at,at);
        }
        else if (context.key)
        {
            editing::Edit(*data,editor.mSource,context.key);
        }
        if (editor.seek >= 0)
        {
            if (editor.replaceTo > data->BufTextLen)
            {
                editor.replaceTo = -1;
                editor.pending.clear();
            }
            if (editor.replaceTo >= 0)
            {
                editing::Replace(*data,editor.seek,editor.replaceTo,editor.pending,editor.selectTo,editor.selectTo);
                editor.replaceTo = -1;
                editor.pending.clear();
            }
            else
            {
                data->SelectionStart = std::min(data->BufTextLen,editor.seek);
                data->SelectionEnd = data->CursorPos = std::min(data->BufTextLen,editor.selectTo);
            }
            editor.seek = -1;
        }
        editor.selectionStart = editor.selectionEnd = data->CursorPos;
        if (data->HasSelection())
        {
            editor.selectionStart = std::min(data->SelectionStart,data->SelectionEnd);
            editor.selectionEnd = std::max(data->SelectionStart,data->SelectionEnd);
        }
        editor.cursor = size_t(data->CursorPos);
        return 0;
    }
};

bool LuaEditor::EditBody(std::string& text, ImVec2 size, bool bodyHadFocus, const LuaLanguage& language)
{
    if (seek >= 0)
    {
        ImGui::SetKeyboardFocusHere();
    }
    auto candidates = [&]() -> LuaCandidates {
        if (!Focused() || cursor > text.size() || !language.complete || ImeOverlay::Composing())
        {
            return {};
        }
        if (auto state = ImGui::GetInputTextState(inputId); state && state->HasSelection())
        {
            return {};
        }
        return language.complete(text,cursor,mSource);
    };
    Input input{*this};
    auto& io = ImGui::GetIO();
    auto refresh = [&] {
        optionRevision = language.revision ? language.revision() : 0;
        options = candidates();
        choice = 0;
        suggesting = !options.empty();
    };
    if (!Focused() || ImeOverlay::Composing() || !language.complete)
    {
        suggesting = false;
    }
    if (suggesting && language.revision && optionRevision != language.revision())
    {
        refresh();
    }
    auto previous = cursor;
    ImGuiKey consumed = ImGuiKey_None;
    if (Focused() && ImeOverlay::Composing())
    {
        input.holdCaret = ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow);
        // Candidate navigation belongs to the IME, including cancel/commit.
        for (auto key : {ImGuiKey_UpArrow,ImGuiKey_DownArrow,ImGuiKey_Enter,ImGuiKey_KeypadEnter,
                         ImGuiKey_Tab,ImGuiKey_Escape})
        {
            ImGui::SetKeyOwner(key,ImGui::GetID("##composition"),ImGuiInputFlags_LockThisFrame);
        }
    }
    if (Focused() && !ImeOverlay::Composing())
    {
        if (bodyHadFocus && io.KeyCtrl && !io.KeyAlt && seek < 0)
        {
            if (ImGui::IsKeyPressed(ImGuiKey_Z))
            {
                input.step = io.KeyShift ? 1 : -1;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Y))
            {
                input.step = 1;
            }
        }
        if (io.KeyCtrl && !io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_Slash))
        {
            input.key = '/';
        }
        if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Tab))
        {
            input.key = '\b';
        }
        if (suggesting && !io.KeyShift && !io.KeyCtrl)
        {
            int count = int(options.size());
            choice %= count;
            for (auto key : {ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_Tab, ImGuiKey_Enter, ImGuiKey_Escape})
            {
                if (!ImGui::IsKeyPressed(key))
                {
                    continue;
                }
                if (key == ImGuiKey_UpArrow)
                {
                    choice = (choice+count-1)%count;
                }
                else if (key == ImGuiKey_DownArrow)
                {
                    choice = (choice+1)%count;
                }
                else
                {
                    suggesting = false;
                    if (key != ImGuiKey_Escape)
                    {
                        input.accept = &options[choice];
                    }
                }
                // Multiline claims arrows while drawing. Preserve the caret in
                // the callback, without modifying the backend's key state.
                input.holdCaret = key == ImGuiKey_UpArrow || key == ImGuiKey_DownArrow;
                consumed = key;
                ImGui::SetKeyOwner(key,ImGui::GetID("##suggestions"),ImGuiInputFlags_LockThisFrame);
                break;
            }
        }
        if (consumed == ImGuiKey_None && ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::ClearActiveID();
        }
    }
    const bool navigating = seek >= 0;
    const bool edited = ImGui::InputTextMultiline("##source", &text,
        size, ImGuiInputTextFlags_NoUndoRedo | ImGuiInputTextFlags_AllowTabInput |
              ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_CallbackAlways,
        Input::Apply, &input);
    if (consumed != ImGuiKey_None)
    {
        ImGui::SetKeyOwner(consumed,ImGui::GetID("##suggestions"),ImGuiInputFlags_LockThisFrame);
    }

    if (!history.entries.empty() && (edited || (Focused() && !navigating)))
    {
        const int caret = cursor <= text.size() ? int(cursor) : 0;
        const int anchor = caret == selectionStart ? selectionEnd : selectionStart;
        if (edited && !input.restored)
        {
            history.Record(text,anchor,caret);
        }
        else if (!input.restored)
        {
            auto& current = history.entries[history.current];
            current.anchor = anchor;
            current.caret = caret;
        }
    }
    if (edited)
    {
        Highlight(text);
        if (language.changed)
        {
            language.changed(text,mSource);
        }
        mSource.error.clear();
        mSource.errorLine = 0;
        mCheckAt = ImGui::GetTime() + .2;
    }
    if (mCheckAt && ImGui::GetTime() >= mCheckAt)
    {
        mSource.SetDiagnostic(mCheck(text));
        mCheckAt = 0;
    }
    if (edited && !input.restored && !input.accept && !navigating)
    {
        refresh();
    }
    else if (edited || previous != cursor || !Focused() || navigating)
    {
        suggesting = false;
    }
    if (!suggesting)
    {
        options.clear();
    }
    return edited;
}

void LuaEditor::Diagnostics(const std::string& text)
{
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
        ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", mSource.error.c_str());
        ImGui::SetItemTooltip("%s", mSource.error.c_str());
    }
    else
    {
        ImGui::TextDisabled(Tr("%zu lines   %s"), mSource.lines.size(), mCheckAt ? Tr("Checking...") : Tr("Syntax OK"));
    }
}

// Lua の本文編集と診断表示をまとめ、選択中のスクリプトへの変更を受け付ける。
bool LuaEditor::Draw(std::string& text, float height, const LuaLanguage& language)
{
    ImGui::PushID(this);
    ImGui::PushID(mDocument);
    const bool bodyHadFocus = Focused();
    height = std::max(ImGui::GetFrameHeight(),height-SearchBar(text));
    if (Focused() && !ImeOverlay::Composing() && ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyAlt)
    {
        auto take = [&](ImGuiKey key) {
            if (!ImGui::IsKeyPressed(key))
            {
                return false;
            }
            ImGui::SetKeyOwner(key,inputId,ImGuiInputFlags_LockThisFrame);
            return true;
        };
        if (take(ImGuiKey_Equal) || take(ImGuiKey_KeypadAdd))
        {
            zoom = std::min(10,zoom+1);
        }
        if (take(ImGuiKey_Minus) || take(ImGuiKey_KeypadSubtract))
        {
            zoom = std::max(-4,zoom-1);
        }
        if (take(ImGuiKey_0) || take(ImGuiKey_Keypad0))
        {
            zoom = 0;
        }
    }
    // コードは桁がそろう等幅フォントで表示する。
    const auto& fonts = ImGui::GetIO().Fonts->Fonts;
    ImGui::PushFont(fonts.Size > 1 ? fonts[1] : nullptr, lua_editor::FontSize+zoom*2.f);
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
    ImGui::PushStyleColor(ImGuiCol_FrameBg, lua_editor::Background());
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_InputTextCursor, theme::IsLight() ? IM_COL32_BLACK : IM_COL32_WHITE);
    const bool edited = EditBody(text,{std::max(1.f,width-gutter),height},bodyHadFocus,language);
    ImGui::PopStyleColor(3);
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
            numbers->AddRectFilled(origin, {child->Pos.x, clip.Max.y}, lua_editor::Gutter());
            code->PushClipRect(clip.Min, clip.Max);
            auto term = search.open ? std::string_view(search.term) :
                std::string_view(text).substr(selectionStart,selectionEnd-selectionStart);
            auto partner = partners.end();
            if (Focused() && cursor <= text.size())
            {
                if (cursor)
                {
                    partner = partners.find(cursor-1);
                }
                if (partner == partners.end())
                {
                    partner = partners.find(cursor);
                }
            }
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
                numbers->AddText({left, top}, error ? lua_editor::ErrorNumber() :
                    lua_editor::LineNumber(), number.c_str());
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
                if (!term.empty())
                {
                    auto start = mSource.lines[i].offset;
                    auto end = size_t(i+1) < mSource.lines.size() ? mSource.lines[i+1].offset : text.size();
                    auto line = std::string_view(text).substr(start,end-start);
                    float px = x;
                    for (size_t offset = 0; px < clip.Max.x;)
                    {
                        auto p = line.find(term,offset);
                        if (p == line.npos)
                        {
                            break;
                        }
                        px += ImGui::CalcTextSize(line.data()+offset,line.data()+p).x;
                        float right = px + ImGui::CalcTextSize(term.data(),term.data()+term.size()).x;
                        code->AddRectFilled({px,top},{right,top+fontSize},IM_COL32(100,175,235,55));
                        offset = p+term.size();
                        px = right;
                    }
                }
                if (partner != partners.end())
                {
                    for (auto p : {partner->first, partner->second})
                    {
                        auto start = mSource.lines[i].offset;
                        if (p >= start && p < text.size() && (size_t(i+1) == mSource.lines.size() || p < mSource.lines[i+1].offset))
                        {
                            float px = x + ImGui::CalcTextSize(text.data()+start,text.data()+p).x;
                            code->AddRectFilled({px,top},{px+fontSize*.6f,top+fontSize},IM_COL32(220,190,90,90));
                        }
                    }
                }
                auto startOffset = mSource.lines[i].offset;
                if (suggesting && cursor >= startOffset &&
                    (size_t(i+1) == mSource.lines.size() || cursor < mSource.lines[i+1].offset))
                {
                    const float px = x + ImGui::CalcTextSize(text.data()+startOffset,text.data()+cursor).x;
                    auto view = ImGui::GetWindowViewport();
                    float heightHint = fontSize * (std::min(6,int(options.size()))+3);
                    float py = top+heightHint < view->WorkPos.y+view->WorkSize.y ? top+fontSize : top-heightHint;
                    float right = std::max(view->WorkPos.x,view->WorkPos.x+view->WorkSize.x-420.f);
                    ImGui::SetNextWindowPos({std::clamp(px,view->WorkPos.x,right),std::max(view->WorkPos.y,py)});
                    ImGui::SetNextWindowSizeConstraints({0,0},{420.f,FLT_MAX});
                    if (ImGui::BeginTooltip())
                    {
                        const int firstChoice = std::max(0,choice-4);
                        for (int j = firstChoice; j < std::min(firstChoice+6,int(options.size())); ++j)
                        {
                            ImGui::TextColored(j == choice ? toy::kit::gear::theme::Warning() : toy::kit::gear::theme::Muted(),
                                               "%s",options[j].signature.c_str());
                        }
                        ImGui::TextWrapped("%s",options[choice].description.c_str());
                        ImGui::EndTooltip();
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
                    if (!suggesting && !help.empty() && clip.Contains(ImGui::GetMousePos()) &&
                        ImGui::IsMouseHoveringRect({leftEdge, top}, {pen, top + fontSize}))
                    {
                        ImGui::SetTooltip("%s", help.c_str());
                    }
                }
            }
            code->PopClipRect();
            numbers->PopClipRect();
        }
    }

    ImGui::PopFont();

    Diagnostics(text);
    ImGui::PopID();
    ImGui::PopID();
    return edited;
}

} // namespace toy::kit::gear
