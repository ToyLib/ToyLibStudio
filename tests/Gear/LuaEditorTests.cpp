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
    io.ConfigMacOSXBehaviors = false;
    io.IniFilename = nullptr;
    io.DisplaySize = {900, 700};
    io.Fonts->AddFontDefault();
    io.Fonts->Build();

    LuaEditor editor(toy::kit::LuaEngine::CheckSyntax);
    std::string text;
    LuaLanguage language;
    auto frame = [&] {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Editor");
        const bool changed = editor.Draw(text, 400, language);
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
    auto open = [&](std::string value, size_t pos) {
        text = value;
        editor.Open(text);
        editor.Seek(pos);
        frame();
        frame();
        frame();
    };
    auto press = [&](ImGuiKey key) {
        io.AddKeyEvent(key,true);
        frame();
        io.AddKeyEvent(key,false);
        frame();
    };
    open("if ok then",10);
    CHECK(editor.Cursor() == 10);
    press(ImGuiKey_Enter);
    CHECK(text == "if ok then\n    \nend");
    open("if ok then\nend",10);
    CHECK(editor.Cursor() == 10);
    press(ImGuiKey_Enter);
    CHECK(text == "if ok then\n    \nend");
    open("",0);
    io.AddInputCharactersUTF8("(");
    frame();
    CHECK(text == "()" && editor.Cursor() == 1);
    io.AddKeyEvent(ImGuiMod_Ctrl,true);
    press(ImGuiKey_Z);
    io.AddKeyEvent(ImGuiMod_Ctrl,false);
    frame();
    CHECK(text.empty());
    open("a\nb",3);
    io.AddKeyEvent(ImGuiMod_Ctrl,true);
    press(ImGuiKey_A);
    press(ImGuiKey_Slash);
    io.AddKeyEvent(ImGuiMod_Ctrl,false);
    frame();
    CHECK(text == "-- a\n-- b");
    press(ImGuiKey_Tab);
    CHECK(text == "    -- a\n    -- b");
    io.AddKeyEvent(ImGuiMod_Shift,true);
    press(ImGuiKey_Tab);
    io.AddKeyEvent(ImGuiMod_Shift,false);
    frame();
    CHECK(text == "-- a\n-- b");
    open("-- ",3);
    io.AddInputCharactersUTF8("(");
    frame();
    CHECK(text == "-- (");
    language.complete = [](std::string_view text, size_t p, const auto&) {
        LuaCandidates list;
        for (auto name : {"test","toy"})
            SuggestCall(list,text,LuaWordStart(text,p),p,name,name,"help");
        return list;
    };
    open("()",0);
    io.AddInputCharactersUTF8("t");
    frame();
    press(ImGuiKey_DownArrow);
    press(ImGuiKey_Enter);
    CHECK(text == "toy()" && editor.Cursor() == 4);
    open("",0);
    io.AddInputCharactersUTF8("t");
    frame();
    press(ImGuiKey_Escape);
    CHECK(text == "t" && editor.Focused());
    press(ImGuiKey_Tab);
    CHECK(text == "t    ");
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
}
}
