#include "GearUI/LuaEditor.h"
#include "GearUI/LuaEditing.h"
#include "KitScript/LuaEngine.h"
#include "TestSupport.h"

namespace tests {
void RunLuaEditorTests()
{
    using namespace toy::kit::gear;
    CHECK(editing::Find("犬猫犬","犬",3,false) == 6);
    CHECK(editing::Find("犬猫犬","犬",0,true) == 6);
    CHECK(editing::Find("abc","",0,false) == std::string::npos);
    CHECK(editing::ReplaceAll("猫猫","猫","猫犬") == "猫犬猫犬");
    CHECK(editing::ReplaceAll("abc","","x") == "abc");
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
    ImVec2 bar;
    auto frame = [&] {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Editor");
        bar = ImGui::GetCursorScreenPos();
        bar.x += ImGui::GetContentRegionAvail().x-260;
        bar.y += ImGui::GetFrameHeightWithSpacing()+8;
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
    for (char quote : {'"', '\''})
    {
        std::string q(1,quote);
        open(q+q,1);
        io.AddInputCharactersUTF8("\\");
        frame();
        io.AddInputCharactersUTF8(q.c_str());
        frame();
        CHECK(text == q+"\\"+q+q && editor.Cursor() == 3);
        io.AddInputCharactersUTF8(q.c_str());
        frame();
        CHECK(text == q+"\\"+q+q && editor.Cursor() == 4);
        open(q+"\\\\"+q,3);
        io.AddInputCharactersUTF8(q.c_str());
        frame();
        CHECK(text == q+"\\\\"+q && editor.Cursor() == 4);
    }
    open("-- ",3);
    io.AddInputCharactersUTF8("(");
    frame();
    CHECK(text == "-- (");
    for (const std::string value : {"-- )", "--[[)]]", "[=[)]=]", "\" )\"", "--[[\n)\n]]"})
    {
        auto pos = value.find(')');
        open(value,pos);
        io.AddInputCharactersUTF8(")");
        frame();
        CHECK(text == std::string(value).insert(pos,")"));
    }
    open("()",1);
    io.AddInputCharactersUTF8(")");
    frame();
    CHECK(text == "()" && editor.Cursor() == 2);
    open("--[[\n\n]]",5);
    io.AddInputCharactersUTF8("(");
    frame();
    CHECK(text == "--[[\n(\n]]");
    int builds = 0;
    size_t revision = 0;
    language.revision = [&] { return revision; };
    language.complete = [&](std::string_view text, size_t p, const auto&) {
        ++builds;
        LuaCandidates list;
        for (auto name : {"test","toy"})
            SuggestCall(list,text,LuaWordStart(text,p),p,name,name,"help");
        return list;
    };
    open("()",0);
    io.AddInputCharactersUTF8("t");
    frame();
    frame();
    frame();
    CHECK(builds == 1);
    ++revision;
    frame();
    CHECK(builds == 2);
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
    language = {};
    open("one one",0);
    io.AddKeyEvent(ImGuiMod_Ctrl,true);
    press(ImGuiKey_F);
    io.AddKeyEvent(ImGuiMod_Ctrl,false);
    frame();
    io.AddInputCharactersUTF8("one");
    frame();
    press(ImGuiKey_Enter);
    frame();
    CHECK(editor.Cursor() == 3);
    io.AddMousePosEvent(bar.x,bar.y);
    frame();
    io.AddMouseButtonEvent(0,true);
    frame();
    io.AddMouseButtonEvent(0,false);
    frame();
    frame();
    frame();
    CHECK(text == " one");
    io.AddKeyEvent(ImGuiMod_Ctrl,true);
    press(ImGuiKey_Z);
    io.AddKeyEvent(ImGuiMod_Ctrl,false);
    frame();
    CHECK(text == "one one");
    open("return State",0);
    editor.Insert(0,"-- 日本語\n");
    frame();
    frame();
    CHECK(text == "-- 日本語\nreturn State");
    io.AddKeyEvent(ImGuiMod_Ctrl,true);
    press(ImGuiKey_Z);
    io.AddKeyEvent(ImGuiMod_Ctrl,false);
    frame();
    CHECK(text == "return State");
    open("other",5);
    io.AddKeyEvent(ImGuiMod_Ctrl,true);
    press(ImGuiKey_Z);
    io.AddKeyEvent(ImGuiMod_Ctrl,false);
    frame();
    CHECK(text == "other");
    auto ctrl = [&](ImGuiKey key) {
        io.AddKeyEvent(ImGuiMod_Ctrl,true);
        press(key);
        io.AddKeyEvent(ImGuiMod_Ctrl,false);
        frame();
    };
    const auto large = "a\n"+std::string(1200,'b')+"\n日本語";
    open(large,0);
    ctrl(ImGuiKey_A);
    press(ImGuiKey_Tab);
    CHECK(text.size() == large.size()+12);
    ctrl(ImGuiKey_Z);
    CHECK(text == large);
    ctrl(ImGuiKey_Y);
    CHECK(text.size() == large.size()+12);
    ctrl(ImGuiKey_Z);
    io.AddInputCharactersUTF8("新規");
    frame();
    ctrl(ImGuiKey_Y);
    CHECK(text == "新規");
    open("abc",3);
    io.AddInputCharactersUTF8("d");
    frame();
    ctrl(ImGuiKey_F);
    io.AddInputCharactersUTF8("abc");
    frame();
    press(ImGuiKey_Enter);
    frame();
    ctrl(ImGuiKey_Z);
    CHECK(text == "abc");
    ctrl(ImGuiKey_Y);
    CHECK(text == "abcd");

    std::string middle(1200,'b');
    open("one"+middle+"one",0);
    ctrl(ImGuiKey_F);
    io.AddInputCharactersUTF8("one");
    frame();
    frame();
    io.AddMousePosEvent(bar.x+50,bar.y);
    frame();
    io.AddMouseButtonEvent(0,true);
    frame();
    io.AddMouseButtonEvent(0,false);
    frame();
    frame();
    frame();
    CHECK(text == middle);
    ctrl(ImGuiKey_Z);
    CHECK(text == "one"+middle+"one");
    ctrl(ImGuiKey_Y);
    CHECK(text == middle);
    for (bool mac : {false,true})
    {
        io.ConfigMacOSXBehaviors = mac;
        auto modifier = mac ? ImGuiMod_Super : ImGuiMod_Ctrl;
        open("日本語",9);
        io.AddKeyEvent(modifier,true);
        press(ImGuiKey_Equal);
        CHECK(editor.ZoomSteps() == 1);
        press(ImGuiKey_Minus);
        press(ImGuiKey_Minus);
        CHECK(editor.ZoomSteps() == -1);
        press(ImGuiKey_0);
        io.AddKeyEvent(modifier,false);
        frame();
        CHECK(editor.ZoomSteps() == 0 && text == "日本語");
    }
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
}
}
