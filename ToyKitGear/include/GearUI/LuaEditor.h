#pragma once
#include "GearUI/LuaSource.h"
#include <functional>
#include <imgui.h>

namespace toy::kit::gear {

// Functions are borrowed for a single Draw. The editor never owns the script.
struct LuaLanguage
{
    std::function<std::string(std::string_view, size_t, std::string_view)> help;
    std::function<void(ImGuiInputTextCallbackData&)> complete;
};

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
    int seek = -1;
};
}
