#pragma once
#include "GearUI/LuaCompletion.h"
#include <imgui.h>
#include <deque>
#include <unordered_map>

namespace toy::kit::gear {
class LuaEditor
{
public:
    using CheckSyntax = std::string (*)(std::string_view);
    explicit LuaEditor(CheckSyntax check) : mCheck(check) {}
    void Open(const std::string& text);
    bool Draw(std::string& text, float height, const LuaLanguage& language = {});
    void Jump(int line);
    void Insert(size_t offset, std::string value);
    void Seek(size_t offset) { seek = int(offset); selectTo = seek; }
    int ZoomSteps() const { return zoom; }
    size_t Cursor() const { return cursor; }
    const LuaSource& Source() const { return mSource; }
    bool NeedsFrame() const { return mCheckAt > 0 || seek >= 0; }
    bool Focused() const;
    void Blur();
    bool ExitRequested() const;

private:
    struct Snapshot
    {
        std::string text;
        int anchor = 0, caret = 0;
    };
    struct History
    {
        std::deque<Snapshot> entries;
        size_t current = 0, bytes = 0;
        void Record(const std::string& text, int anchor, int caret);
    } history;
    CheckSyntax mCheck;
    LuaSource mSource;
    int mDocument = 0;
    double mCheckAt = 0;
    ImGuiID inputId = 0;
    size_t cursor = std::string::npos;
    bool suggesting = false;
    int choice = 0;
    LuaCandidates options;
    size_t optionRevision = 0;
    std::unordered_map<size_t,size_t> partners;
    void Highlight(const std::string& text);
    int zoom = 0;
    int seek = -1, selectTo = 0;
    struct Search
    {
        bool open = false;
        std::string term, replacement;
        int line = 1;
    } search;
    int selectionStart = 0, selectionEnd = 0;
    int replaceTo = -1;
    std::string pending;
    struct Input;
    bool EditBody(std::string& text, ImVec2 size, bool bodyHadFocus, const LuaLanguage& language);
    void Diagnostics(const std::string& text);
    float SearchBar(const std::string& text);
};
}
