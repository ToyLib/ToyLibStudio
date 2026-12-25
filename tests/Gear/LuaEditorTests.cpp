#include "GearUI/LuaEditor.h"
#include "KitScript/LuaEngine.h"
#include "TestSupport.h"

namespace tests {
void RunLuaEditorTests()
{
    using namespace toy::kit::gear;
    auto* previous = ImGui::GetCurrentContext();
    auto* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {900, 700};
    io.Fonts->AddFontDefault();
    io.Fonts->Build();

    LuaEditor editor(toy::kit::LuaEngine::CheckSyntax);
    std::string text;
    auto frame = [&] {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Editor");
        const bool changed = editor.Draw(text, 400);
        ImGui::End();
        ImGui::Render();
        return changed;
    };
    editor.Open(text);
    CHECK(!frame() && editor.Source().lines.size() == 1);
    text = "-- 日本語\nlocal = 1";
    editor.Open(text);
    CHECK(editor.Source().errorLine == 2);
    editor.Jump(2);
    frame();
    frame();
    CHECK(editor.Cursor() == text.find("local"));
    text = "--" + std::string(4096, 'a') + "\n";
    editor.Open(text);
    CHECK(!editor.NeedsFrame() && editor.Source().error.empty());
    CHECK(!frame());
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
}
}
