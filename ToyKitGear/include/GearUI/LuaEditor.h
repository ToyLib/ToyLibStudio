#pragma once
#include "GearUI/LuaCompletion.h"
#include <imgui.h>

namespace toy::kit::gear {
class LuaEditor
{
public:
    using CheckSyntax = std::string (*)(std::string_view);
    explicit LuaEditor(CheckSyntax check) : mCheck(check) {}
    void Open(const std::string& text);
    bool Draw(std::string& text, float height, const LuaLanguage& language = {});
    void Jump(int line);
    void Seek(size_t offset) { seek = int(offset); }
    size_t Cursor() const { return cursor; }
    const LuaSource& Source() const { return mSource; }
    bool NeedsFrame() const { return mCheckAt > 0 || seek >= 0; }
    bool Focused() const;
    bool ExitRequested() const;

private:
    CheckSyntax mCheck;
    LuaSource mSource;
    int mDocument = 0;
    double mCheckAt = 0;
    ImGuiID inputId = 0;
    size_t cursor = std::string::npos;
    bool suggesting = false;
    int choice = 0;
    int seek = -1;
};
}
