#include "GearUI/Text.h"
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
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {800, 600};
    io.Fonts->AddFontDefault();
    io.Fonts->Build();
    ImGui::NewFrame();
    ImGui::Begin("Gear text");
    SetLanguage(Language::Japanese);
    CHECK(std::string_view(Tr("Preview")) == "プレビュー");
    CHECK(std::string_view(Tr("Preview##Audio")) == "試聴");
    CHECK(std::string_view(Tr("Actor##Attach")) == "本体");
    CHECK(std::string_view(Tr("Actor")) == "アクター");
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
