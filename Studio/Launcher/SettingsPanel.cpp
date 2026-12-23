#include "SettingsPanel.h"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace toy::launcher
{
namespace
{

using nlohmann::ordered_json;

const ImVec4 ERROR_COLOR{1.0f, 0.4f, 0.4f, 1.0f};

enum class Kind
{
    Text,
    Int,
    Float,
    Volume, // 0.0〜1.0 で保存し、画面では % のスライダーにする
    Bool,
    Backend,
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
    {nullptr, "/renderer_backend", "デフォルトバックエンド", Kind::Backend},
    {nullptr, "/target_fps", "目標FPS (0=無制限)", Kind::Int},
    {"画面", "/screen/screen_width", "幅", Kind::Int},
    {nullptr, "/screen/screen_height", "高さ", Kind::Int},
    {nullptr, "/screen/fullscreen", "フルスクリーン", Kind::Bool},
    {nullptr, "/screen/fullscreen_use_setting_resolution", "全画面でもこの解像度", Kind::Bool},
    {"サウンド", "/sound/master_volume", "マスターボリューム", Kind::Volume},
    {nullptr, "/sound/bgm_volume", "BGMボリューム", Kind::Volume},
    {"開発機能", "/developerMode/enabled", "開発者モード (Developer Mode)", Kind::Bool},
    {nullptr, "/developerMode/editorWindow", "エディタを別ウィンドウで開く", Kind::Bool},
    {nullptr, "/developerMode/language", "ツールの表示言語 / Tool language", Kind::Language},
};

constexpr Field RENDERER_FIELDS[] = {
    {"基本", "/shader_path", "シェーダーパス", Kind::Text},
    {nullptr, "/vsync", "VSync", Kind::Bool},
    {nullptr, "/perspectiveFOV", "視野角 (FOV)", Kind::Float},
    {"カメラ", "/camera/position", "初期位置 (x, y, z)", Kind::Vector3},
    {"カラー", "/clearColor", "背景色", Kind::Color3},
    {nullptr, "/wireColor", "ワイヤーフレーム色", Kind::Color3},
    {nullptr, "/obbColor", "OBB色", Kind::Color3},
    {nullptr, "/attackColliderColor", "攻撃判定の色", Kind::Color3},
    {nullptr, "/ambient", "アンビエント", Kind::Color3},
    {nullptr, "/specular", "スペキュラ", Kind::Color3},
    {"ディレクショナルライト", "/directionalLight/diffuse", "拡散色", Kind::Color3},
    {nullptr, "/directionalLight/position", "位置 (x, y, z)", Kind::Vector3},
    {nullptr, "/directionalLight/target", "注視点 (x, y, z)", Kind::Vector3},
    {"フォグ", "/fog/maxDist", "最大距離", Kind::Float},
    {nullptr, "/fog/minDist", "最小距離", Kind::Float},
    {nullptr, "/fog/color", "色", Kind::Color3},
    {"シャドウ", "/shadow/enable", "有効", Kind::Bool},
    {nullptr, "/shadow/near", "Near", Kind::Float},
    {nullptr, "/shadow/far", "Far", Kind::Float},
    {nullptr, "/shadow/bias", "バイアス", Kind::Float},
    {nullptr, "/shadow/ortho_width", "Ortho幅", Kind::Float},
    {nullptr, "/shadow/ortho_height", "Ortho高さ", Kind::Float},
    {nullptr, "/shadow/resolution_width", "解像度 (幅)", Kind::Int},
    {nullptr, "/shadow/resolution_height", "解像度 (高さ)", Kind::Int},
    {"Validation Layer (VK専用)", "/validation/enable", "有効", Kind::Bool},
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
        return ImGui::InputText(field.label, &value) && WriteValue(data, path, value);
    }
    case Kind::Int:
    {
        int value = ReadValue(data, path, 0);
        return ImGui::InputInt(field.label, &value, 0) && WriteValue(data, path, value);
    }
    case Kind::Float:
    {
        double value = ReadValue(data, path, 0.0);
        return ImGui::InputDouble(field.label, &value, 0.0, 0.0, "%g") &&
            WriteValue(data, path, value);
    }
    case Kind::Volume:
    {
        // 項目が無いときは AudioSystem の初期値 (100%) を表示する
        int percent = static_cast<int>(std::lround(ReadValue(data, path, 1.0) * 100.0));
        return ImGui::SliderInt(field.label, &percent, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp) &&
               WriteValue(data, path, percent / 100.0);
    }
    case Kind::Bool:
    {
        bool value = ReadValue(data, path, false);
        return ImGui::Checkbox(field.label, &value) && WriteValue(data, path, value);
    }
    case Kind::Backend:
    {
#if TOY_ENABLE_OPENGL
        const std::string value = ReadValue(data, path, std::string());
        bool changed = false;
        if (ImGui::BeginCombo(field.label, value.c_str()))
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
        ImGui::TextDisabled("%s  VK", field.label);
        return false;
#endif
    }
    case Kind::Language:
    {
        const std::string value = ReadValue(data, path, std::string("ja"));
        bool changed = false;
        if (ImGui::BeginCombo(field.label, value == "en" ? "English" : "日本語"))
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
                   field.label, ImGuiDataType_Double, value.data(), 3, nullptr, nullptr, "%g") &&
               WriteValue(data, path, value);
    }
    case Kind::Color3:
    {
        const auto value = ReadTriple(data, path, 1.0);
        float color[3] = {static_cast<float>(value[0]), static_cast<float>(value[1]),
                          static_cast<float>(value[2])};
        if (!ImGui::ColorEdit3(field.label, color, ImGuiColorEditFlags_Float))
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
            ImGui::SeparatorText(field.section);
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

SettingsPanel::SettingsPanel()
{
    LoadSettingsFile(mApplication);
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
    ImGui::TextDisabled("キー名・ボタン名をカンマ区切りで入力します");

    if (!ImGui::BeginTable("buttons", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
    {
        return;
    }

    ImGui::TableSetupColumn("ボタン", ImGuiTableColumnFlags_WidthFixed,
                            ImGui::GetFontSize() * 6.0f);
    ImGui::TableSetupColumn("キーボード");
    ImGui::TableSetupColumn("ゲームパッド");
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
    return SaveSettingsFile(File(page));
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
        ImGui::PushStyleColor(ImGuiCol_Text, ERROR_COLOR);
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

    ImGui::TextDisabled("保存すると、次にゲームを起動したときに反映されます");

    const float buttonWidth = ImGui::GetFontSize() * 6.0f;

    ImGui::BeginDisabled(!file.dirty);
    if (ImGui::Button("保存", ImVec2(buttonWidth, 0.0f)))
    {
        Save(page);
    }
    ImGui::SameLine();
    const bool revert = ImGui::Button("元に戻す", ImVec2(buttonWidth, 0.0f));
    ImGui::EndDisabled();

    // 既定値を表示するだけで、保存するまでファイルは変わらない
    const char* defaultsLabel = "既定値に戻す";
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
