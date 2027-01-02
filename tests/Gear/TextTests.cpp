#include "GearUI/Theme.h"
#include "../../ToyKitGear/Apps/Common/GameplayEffectEditor.h"
#include "GearUI/LuaEditorStyle.h"
#include "GearUI/Text.h"
#include "GearUI/EventText.h"
#include "GearUI/ShortcutTitle.h"
#include "TestSupport.h"
#include <imgui.h>

namespace tests {

void RunTextTests()
{
    using namespace toy::kit::gear;
    const auto previous = GetLanguage();
    auto* context = ImGui::GetCurrentContext();
    auto* test = ImGui::CreateContext();
    ImGui::SetCurrentContext(test);
    auto& style = ImGui::GetStyle();
    CHECK(!theme::IsLight());
    const auto darkBackground = lua_editor::Background();
    const auto darkGraph = theme::Graph();
    const auto padding = style.FramePadding;
    theme::ApplyLight(style);
    CHECK(theme::IsLight());
    CHECK(style.FramePadding.x == padding.x && style.FramePadding.y == padding.y);
    CHECK(style.Colors[ImGuiCol_Text].x < style.Colors[ImGuiCol_WindowBg].x);
    CHECK(theme::Graph().node != darkGraph.node);
    CHECK(theme::Graph().node != theme::Graph().text);
    CHECK(lua_editor::Background() != darkBackground);
    CHECK(lua_editor::TokenColor(LuaSource::Kind::Keyword, false) != lua_editor::Background());
    ImGui::StyleColorsDark();
    CHECK(!theme::IsLight());
    CHECK(lua_editor::Background() == darkBackground);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {800, 600};
    io.Fonts->AddFontDefault();
    io.Fonts->Build();
    ImGui::NewFrame();
    ImGui::Begin("Gear text");
    SetLanguage(Language::Japanese);
    CHECK(std::string_view(Tr("Effect amount")) == "効果量");
    CHECK(std::string_view(Tr("Add effect")) == "効果を追加");
    std::vector<toy::kit::GameplayEffectDesc> effects;
    for (const auto& definition : toy::kit::effect::Definitions())
    {
        effects.push_back(definition.Create());
    }
    const auto* mp = toy::kit::effect::FindDefinition("HealMP");
    CHECK(mp && std::string_view(Tr(mp->label)) == "MP回復");
    const auto original = effects;
    EditGameplayEffects(effects);
    CHECK(effects == original);
    CHECK(std::string_view(Tr("Tool theme")) == "ツールのテーマ");
    CHECK(std::string_view(Tr("Dark")) == "ダーク");
    CHECK(std::string_view(Tr("Light")) == "ライト");
    CHECK(std::string_view(Tr("Preview")) == "プレビュー");
    CHECK(std::string_view(Tr("Preview##Audio")) == "試聴");
    CHECK(std::string_view(Tr("Actor##Attach")) == "本体");
    CHECK(std::string_view(Tr("Actor")) == "アクター");
    CHECK(std::string_view(Tr("Flight##Character")) == "飛行を有効にする");
    CHECK(std::string_view(Tr("Flight")) == "飛び方");
    CHECK(std::string_view(Tr("Target")) == "照射先");
    CHECK(std::string_view(EventScopeText(toy::kit::EventScope::Target)) == "対象");
    CHECK(ShortcutTitle(toy::shortcut::PhaseMonitor) == "フェーズデザイナー Live (Shift + F10)");
    const auto historyId = ImGui::GetID(Label("Follow latest"));
    static constexpr char operations[] = "Add value\0Set value\0";
    const auto checkOperations = [](std::string_view first, std::string_view second)
    {
        const char* items = Items(operations);
        CHECK(std::string_view(items) == first);
        items += first.size() + 1;
        CHECK(std::string_view(items) == second);
        CHECK(items[second.size() + 1] == '\0');
    };
    checkOperations("加算", "代入");
    const auto id = ImGui::GetID(Label("Preview##Audio"));
    CHECK(id != ImGui::GetID(Label("Preview")));
    static constexpr char choices[] = "Preview\0Preview##Audio\0";
    const auto second = [&] {
        const char* first = Items(choices);
        return std::string_view(first + std::string_view(first).size() + 1);
    };
    CHECK(second() == "試聴");
    SetLanguage(Language::English);
    CHECK(second() == "Preview");
    CHECK(std::string_view(Tr("Flight##Character")) == "Flight");
    CHECK(std::string_view(EventScopeText(toy::kit::EventScope::Target)) == "Target");
    CHECK(ShortcutTitle(toy::shortcut::PhaseMonitor) == "Phase Designer Live (Shift + F10)");
    CHECK(ImGui::GetID(Label("Follow latest")) == historyId);
    checkOperations("Add value", "Set value");
    CHECK(std::string_view(Tr("Preview##Audio")) == "Preview");
    CHECK(ImGui::GetID(Label("Preview##Audio")) == id);
    SetLanguage(Language::Japanese);
    CHECK(second() == "試聴");
    CHECK(ImGui::GetID(Label("Preview##Audio")) == id);
    ImGui::End();
    ImGui::EndFrame();
    ImGui::DestroyContext(test);
    ImGui::SetCurrentContext(context);
    SetLanguage(previous);
}

} // namespace tests
