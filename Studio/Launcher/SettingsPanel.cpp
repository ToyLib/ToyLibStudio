#include "GearUI/Theme.h"
#include "GearUI/Text.h"
#include "SettingsPanel.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace toy::launcher
{
using toy::kit::gear::Label;
using toy::kit::gear::Tr;
namespace
{

using nlohmann::ordered_json;

enum class Kind
{
    Text,
    Int,
    Float,
    Volume, // 0.0〜1.0 で保存し、画面では % のスライダーにする
    Bool,
    Backend,
    Theme,
    Language, // "ja" か "en"
    Vector3,
    Color3
};

struct Field
{
    const char* section; // 見出し (この項目の前に表示する。無ければ nullptr)
    const char* path;    // JSON Pointer
    const char* label;
    Kind kind;
};

constexpr Field APPLICATION_FIELDS[] = {
    {nullptr, "/renderer_backend", "Default backend", Kind::Backend},
    {nullptr, "/target_fps", "Target FPS (0 = unlimited)", Kind::Int},
    {"Screen", "/screen/screen_width", "Width", Kind::Int},
    {nullptr, "/screen/screen_height", "Height", Kind::Int},
    {nullptr, "/screen/fullscreen", "Fullscreen", Kind::Bool},
    {nullptr, "/screen/fullscreen_use_setting_resolution", "Use this resolution in fullscreen", Kind::Bool},
    {"Sound", "/sound/master_volume", "Master volume", Kind::Volume},
    {nullptr, "/sound/bgm_volume", "BGM volume", Kind::Volume},
    {"Developer tools", "/developerMode/enabled", "Developer mode", Kind::Bool},
    {nullptr, "/developerMode/editorWindow", "Open editor in a separate window", Kind::Bool},
    {nullptr, "/developerMode/language", "Tool language", Kind::Language},
    {nullptr, "/developerMode/theme", "Tool theme", Kind::Theme},
};

constexpr Field RENDERER_FIELDS[] = {
    {"General", "/shader_path", "Shader path", Kind::Text},
    {nullptr, "/vsync", "VSync", Kind::Bool},
    {nullptr, "/perspectiveFOV", "Field of view (FOV)", Kind::Float},
    {"Camera", "/camera/position", "Initial position (x, y, z)", Kind::Vector3},
    {"Colors", "/clearColor", "Background color", Kind::Color3},
    {nullptr, "/wireColor", "Wireframe color", Kind::Color3},
    {nullptr, "/obbColor", "OBB color", Kind::Color3},
    {nullptr, "/attackColliderColor", "Attack collider color", Kind::Color3},
    {nullptr, "/ambient", "Ambient light", Kind::Color3},
    {nullptr, "/specular", "Specular light", Kind::Color3},
    {"Directional light", "/directionalLight/diffuse", "Diffuse color", Kind::Color3},
    {nullptr, "/directionalLight/position", "Position (x, y, z)", Kind::Vector3},
    {nullptr, "/directionalLight/target", "Look at (x, y, z)", Kind::Vector3},
    {"Fog##Settings", "/fog/maxDist", "Maximum distance", Kind::Float},
    {nullptr, "/fog/minDist", "Minimum distance", Kind::Float},
    {nullptr, "/fog/color", "Color", Kind::Color3},
    {"Shadow", "/shadow/enable", "Enabled", Kind::Bool},
    {nullptr, "/shadow/near", "Near plane", Kind::Float},
    {nullptr, "/shadow/far", "Far plane", Kind::Float},
    {nullptr, "/shadow/bias", "Bias", Kind::Float},
    {nullptr, "/shadow/ortho_width", "Ortho width", Kind::Float},
    {nullptr, "/shadow/ortho_height", "Ortho height", Kind::Float},
    {nullptr, "/shadow/resolution_width", "Resolution (width)", Kind::Int},
    {nullptr, "/shadow/resolution_height", "Resolution (height)", Kind::Int},
    {"Validation layer (VK only)", "/validation/enable", "Enabled", Kind::Bool},
    {nullptr, "/validation/gpu_assisted", "GPU-Assisted", Kind::Bool},
};

// 設定項目が存在しない場合や型が一致しない場合は、画面表示用の代替値を返す。
template <typename T>
T ReadValue(const ordered_json& data, const ordered_json::json_pointer& path, T fallback)
{
    try
    {
        return data.contains(path) ? data.at(path).get<T>() : fallback;
    }
    catch (const nlohmann::json::exception&)
    {
        return fallback;
    }
}

// 親がオブジェクトでないなど、書けない形なら何もしない
template <typename T>
bool WriteValue(ordered_json& data, const ordered_json::json_pointer& path, const T& value)
{
    try
    {
        data[path] = value;
        return true;
    }
    catch (const nlohmann::json::exception&)
    {
        return false;
    }
}

std::array<double, 3> ReadTriple(
    const ordered_json& data, const ordered_json::json_pointer& path, double fallback)
{
    return ReadValue(data, path, std::array<double, 3>{fallback, fallback, fallback});
}

bool DrawField(ordered_json& data, const Field& field)
{
    const ordered_json::json_pointer path(field.path);

    switch (field.kind)
    {
    case Kind::Text:
    {
        std::string value = ReadValue(data, path, std::string());
        return ImGui::InputText(Label(field.label), &value) && WriteValue(data, path, value);
    }
    case Kind::Int:
    {
        int value = ReadValue(data, path, 0);
        return ImGui::InputInt(Label(field.label), &value, 0) && WriteValue(data, path, value);
    }
    case Kind::Float:
    {
        double value = ReadValue(data, path, 0.0);
        return ImGui::InputDouble(Label(field.label), &value, 0.0, 0.0, "%g") &&
            WriteValue(data, path, value);
    }
    case Kind::Volume:
    {
        // 項目が無いときは AudioSystem の初期値 (100%) を表示する
        int percent = static_cast<int>(std::lround(ReadValue(data, path, 1.0) * 100.0));
        return ImGui::SliderInt(Label(field.label), &percent, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp) &&
               WriteValue(data, path, percent / 100.0);
    }
    case Kind::Bool:
    {
        bool value = ReadValue(data, path, false);
        return ImGui::Checkbox(Label(field.label), &value) && WriteValue(data, path, value);
    }
    case Kind::Backend:
    {
#if TOY_ENABLE_OPENGL
        const std::string value = ReadValue(data, path, std::string());
        bool changed = false;
        if (ImGui::BeginCombo(Label(field.label), value.c_str()))
        {
            for (const char* choice : {"VK", "GL"})
            {
                if (ImGui::Selectable(choice, value == choice))
                {
                    changed = WriteValue(data, path, std::string(choice));
                }
            }
            ImGui::EndCombo();
        }
        return changed;
#else
        ImGui::TextDisabled("%s  VK", Tr(field.label));
        return false;
#endif
    }
    case Kind::Theme:
    {
        const bool light = ReadValue(data, path, std::string("dark")) == "light";
        int index = light ? 1 : 0;
        const char* options[] = {Tr("Dark"), Tr("Light")};
        return ImGui::Combo(Label(field.label), &index, options, 2) &&
            WriteValue(data, path, std::string(index ? "light" : "dark"));
    }
    case Kind::Language:
    {
        const std::string value = ReadValue(data, path, std::string("ja"));
        bool changed = false;
        if (ImGui::BeginCombo(Label(field.label), value == "en" ? "English" : "日本語"))
        {
            for (const auto& [id, name] : {std::pair{"ja", "日本語"}, std::pair{"en", "English"}})
            {
                if (ImGui::Selectable(name, value == id))
                {
                    changed = WriteValue(data, path, std::string(id));
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    }
    case Kind::Vector3:
    {
        auto value = ReadTriple(data, path, 0.0);
        return ImGui::InputScalarN(
                   Label(field.label), ImGuiDataType_Double, value.data(), 3, nullptr, nullptr, "%g") &&
               WriteValue(data, path, value);
    }
    case Kind::Color3:
    {
        const auto value = ReadTriple(data, path, 1.0);
        float color[3] = {static_cast<float>(value[0]), static_cast<float>(value[1]),
                          static_cast<float>(value[2])};
        if (!ImGui::ColorEdit3(Label(field.label), color, ImGuiColorEditFlags_Float))
        {
            return false;
        }

        // float の誤差が JSON に残らないように、小数3桁にする
        std::array<double, 3> rounded{};
        for (int i = 0; i < 3; ++i)
        {
            rounded[i] = std::round(color[i] * 1000.0) / 1000.0;
        }
        return WriteValue(data, path, rounded);
    }
    }

    return false;
}

void DrawFields(SettingsFile& file, std::span<const Field> fields)
{
    // ラベルが切れないように、入力欄の幅は窓の半分強にする
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.58f);
    for (const Field& field : fields)
    {
        if (field.section)
        {
            ImGui::SeparatorText(Tr(field.section));
        }

        ImGui::PushID(field.path);
        file.dirty |= DrawField(file.data, field);
        ImGui::PopID();
    }
    ImGui::PopItemWidth();
}

std::string JoinNames(const ordered_json& binding, const char* device)
{
    std::string text;
    if (binding.is_object() && binding.contains(device) && binding[device].is_array())
    {
        for (const auto& name : binding[device])
        {
            if (name.is_string())
            {
                text += (text.empty() ? "" : ", ") + name.get<std::string>();
            }
        }
    }
    return text;
}

ordered_json SplitNames(const std::string& text)
{
    ordered_json names = ordered_json::array();
    size_t begin = 0;
    while (begin <= text.size())
    {
        const size_t end = std::min(text.find(',', begin), text.size());
        const size_t first = text.find_first_not_of(" \t", begin);
        if (first < end)
        {
            const size_t last = text.find_last_not_of(" \t", end - 1);
            names.push_back(text.substr(first, last - first + 1));
        }
        begin = end + 1;
    }
    return names;
}

} // namespace

void SettingsPanel::ApplyToolSettings()
{
    const auto& file = mApplication;
    mLightTheme = ReadValue(file.data, ordered_json::json_pointer("/developerMode/theme"),
                            std::string("dark")) == "light";
    const ordered_json::json_pointer path("/developerMode/language");
    kit::gear::SetLanguage(ReadValue(file.data, path, std::string("ja")) == "en"
        ? kit::gear::Language::English : kit::gear::Language::Japanese);
}

SettingsPanel::SettingsPanel()
{
    LoadSettingsFile(mApplication);
    ApplyToolSettings();
    LoadSettingsFile(mRenderer);
    LoadSettingsFile(mInput);
    ReadButtonRows();
}

SettingsFile& SettingsPanel::File(SettingsPage page)
{
    switch (page)
    {
    case SettingsPage::Application: return mApplication;
    case SettingsPage::Renderer: return mRenderer;
    case SettingsPage::Input: break;
    }
    return mInput;
}

bool SettingsPanel::IsDirty(SettingsPage page) const
{
    switch (page)
    {
    case SettingsPage::Application: return mApplication.dirty;
    case SettingsPage::Renderer: return mRenderer.dirty;
    case SettingsPage::Input: break;
    }
    return mInput.dirty;
}

bool SettingsPanel::HasUnsaved() const
{
    return mApplication.dirty || mRenderer.dirty || mInput.dirty;
}

void SettingsPanel::ReadButtonRows()
{
    mButtonRows.clear();
    if (!mInput.data.contains("buttons") || !mInput.data["buttons"].is_object())
    {
        return;
    }

    for (const auto& [name, binding] : mInput.data["buttons"].items())
    {
        mButtonRows.push_back({name, JoinNames(binding, "keyboard"), JoinNames(binding, "gamepad")});
    }
}

void SettingsPanel::WriteButtonRows()
{
    for (const ButtonRow& row : mButtonRows)
    {
        ordered_json& binding = mInput.data["buttons"][row.name];
        if (!binding.is_object())
        {
            binding = ordered_json::object();
        }

        // 空にした割り当ても [] として書く
        // (キーを消すと、読み込み時にデフォルトの割り当てが戻ってしまう)
        const auto write = [&binding](const char* device, const std::string& text)
        {
            ordered_json names = SplitNames(text);
            if (!names.empty() || binding.contains(device))
            {
                binding[device] = std::move(names);
            }
        };
        write("keyboard", row.keyboard);
        write("gamepad", row.gamepad);
    }
}

void SettingsPanel::DrawInputTable()
{
    ImGui::TextDisabled("%s", Tr("Separate key and button names with commas."));

    if (!ImGui::BeginTable("buttons", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
    {
        return;
    }

    ImGui::TableSetupColumn(Label("Button"), ImGuiTableColumnFlags_WidthFixed,
                            ImGui::GetFontSize() * 6.0f);
    ImGui::TableSetupColumn(Label("Keyboard"));
    ImGui::TableSetupColumn(Label("Gamepad"));
    ImGui::TableHeadersRow();

    for (ButtonRow& row : mButtonRows)
    {
        ImGui::PushID(row.name.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(row.name.c_str());
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-1.0f);
        mInput.dirty |= ImGui::InputText("##keyboard", &row.keyboard);
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-1.0f);
        mInput.dirty |= ImGui::InputText("##gamepad", &row.gamepad);
        ImGui::PopID();
    }

    ImGui::EndTable();
}

bool SettingsPanel::Save(SettingsPage page)
{
    if (page == SettingsPage::Input)
    {
        WriteButtonRows();
    }
    if (!SaveSettingsFile(File(page)))
    {
        return false;
    }
    if (page == SettingsPage::Application)
    {
        ApplyToolSettings();
    }
    return true;
}

bool SettingsPanel::SaveAll(SettingsPage& failed)
{
    for (const SettingsPage page :
         {SettingsPage::Application, SettingsPage::Renderer, SettingsPage::Input})
    {
        if (IsDirty(page) && !Save(page))
        {
            failed = page;
            return false;
        }
    }
    return true;
}

void SettingsPanel::Draw(SettingsPage page)
{
    SettingsFile& file = File(page);
    const ImGuiStyle& style = ImGui::GetStyle();

    // 下端の説明とボタンが隠れないように、項目だけをスクロールさせる
    const float footerHeight =
        ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeight() + style.ItemSpacing.y;

    ImGui::PushID(static_cast<int>(page));
    ImGui::BeginChild("fields", ImVec2(0.0f, -footerHeight), ImGuiChildFlags_Borders);
    if (!file.error.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, kit::gear::theme::Error());
        ImGui::TextWrapped("%s", file.error.c_str());
        ImGui::PopStyleColor();
    }
    if (file.loaded)
    {
        switch (page)
        {
        case SettingsPage::Application: DrawFields(file, APPLICATION_FIELDS); break;
        case SettingsPage::Renderer: DrawFields(file, RENDERER_FIELDS); break;
        case SettingsPage::Input: DrawInputTable(); break;
        }
    }
    ImGui::EndChild();

    ImGui::TextDisabled("%s", Tr("Saved settings apply next time the game starts."));

    const float buttonWidth = ImGui::GetFontSize() * 6.0f;

    ImGui::BeginDisabled(!file.dirty);
    if (ImGui::Button(Label("Save"), ImVec2(buttonWidth, 0.0f)))
    {
        Save(page);
    }
    ImGui::SameLine();
    const bool revert = ImGui::Button(Label("Revert"), ImVec2(buttonWidth, 0.0f));
    ImGui::EndDisabled();

    // 既定値を表示するだけで、保存するまでファイルは変わらない
    const char* defaultsLabel = Tr("Restore defaults");
    const float width = ImGui::CalcTextSize(defaultsLabel).x + style.FramePadding.x * 2.0f;
    ImGui::SameLine(ImGui::GetWindowWidth() - style.WindowPadding.x - width);
    const bool defaults = ImGui::Button(defaultsLabel);

    if (revert)
    {
        LoadSettingsFile(file);
    }
    if (defaults)
    {
        LoadDefaultSettings(file);
    }
    if ((revert || defaults) && page == SettingsPage::Input)
    {
        ReadButtonRows();
    }
    ImGui::PopID();
}

} // namespace toy::launcher
