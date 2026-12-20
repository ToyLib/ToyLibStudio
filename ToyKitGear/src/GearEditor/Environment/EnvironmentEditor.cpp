#include "GearEditor/Environment/ParticleEditor.h"
#include "Environment/EnvironmentSystem.h"
#include "KitStudio/StudioPaths.h"
#include "GearEditor/Environment/EnvironmentEditor.h"
#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Render/IRenderer.h"
#include "Render/LightingManager.h"
#include "KitScene/SceneEnvironment.h"
#include "Environment/TimeOfDaySystem.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace toy::kit::gear {
namespace {

void ShowVector(const char* name, const Vector3& v)
{
    ImGui::Text("%-10s %7.2f %7.2f %7.2f", name, v.x, v.y, v.z);
}

void ShowEnvironment(Application& app, LightingManager& lighting)
{
    const auto& system = *app.GetEnvironmentSystem();
    const bool automatic = system.Active() && system.Settings().lighting.mode == LightingMode::Automatic;
    ImGui::TextDisabled("Environment");
    ImGui::SameLine();
    ImGui::TextColored({0.40f, 0.86f, 0.80f, 1}, automatic ? "Automatic lighting" : "Scene settings");
    if (!ImGui::CollapsingHeader("Environment details (read only)"))
    {
        return;
    }

    // EnvironmentSystem が毎フレーム更新する値には書き戻さない。
    const auto& sun = lighting.GetDirectionalLight();
    if (sun.Position != sun.Target)
    {
        ShowVector("Direction", sun.GetDirection());
    }
    else
    {
        ImGui::TextDisabled("Direction  unset");
    }
    ShowVector("Diffuse", sun.DiffuseColor);
    ShowVector("Specular", sun.SpecColor);
    ImGui::Text("Sun         %.2f", lighting.GetSunIntensity());
    ShowVector("Ambient", lighting.GetAmbientColor());
    ShowVector("Fog color", lighting.GetFogColor());
    ImGui::Text("Fog range   %.2f - %.2f", lighting.GetFogMinDist(), lighting.GetFogMaxDist());
}

void EditEnvironment(SceneEnvironment& env, TimeOfDaySystem& clock)
{
    auto& d = env.Settings();
    ImGui::Text("Now %02d:%02d", clock.GetHour(), clock.GetMinute());
    ImGui::SameLine();
    bool changed = ImGui::Checkbox("Running", &d.time.running);
    ImGui::SetItemTooltip("ゲーム内の時刻を進めます。オフにすると現在の時刻で止まります。");
    bool setClock = false;
    if (ImGui::CollapsingHeader("Time & weather", ImGuiTreeNodeFlags_DefaultOpen))
    {
        int minutes = d.time.hour * 60 + d.time.minute;
        char label[16];
        std::snprintf(label, sizeof(label), "%02d:%02d", d.time.hour, d.time.minute);
        if (ImGui::SliderInt("Start", &minutes, 0, 1439, label, ImGuiSliderFlags_AlwaysClamp))
        {
            d.time.hour = minutes / 60;
            d.time.minute = minutes % 60;
            setClock = true;
        }
        changed |= ImGui::DragFloat("Time scale", &d.time.scale, 10, 0, 86400, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::Checkbox("Restore time on exit", &d.time.restoreOnExit);
        int sky = static_cast<int>(d.sky);
        if (ImGui::Combo("Sky", &sky, SkyNames, IM_ARRAYSIZE(SkyNames)))
        {
            d.sky = static_cast<SkyType>(sky);
            changed = true;
        }
        if (d.sky == SkyType::Space)
        {
            auto slider = [&](const char* label, float& value, float min, float max) {
                changed |= ImGui::SliderFloat(label, &value, min, max, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            };
            slider("Star density", d.space.starDensity, 0, 1);
            slider("Star brightness", d.space.starBrightness, 0, 5);
            slider("Nebula strength", d.space.nebulaStrength, 0, 3);
            slider("Rotation (rad/s)", d.space.rotationSpeed, -1, 1);
        }
        else
        {
            int type = static_cast<int>(d.weather.type);
            if (ImGui::Combo("Weather", &type, WeatherNames, IM_ARRAYSIZE(WeatherNames)))
            {
                d.weather.type = static_cast<WeatherType>(type);
                changed = true;
            }
            changed |= ImGui::Checkbox("Overlay", &d.weather.overlay);
            changed |= ImGui::SliderFloat("Rain / snow / mist", &d.weather.intensity, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
    }
    if (ImGui::CollapsingHeader("Fog distance", ImGuiTreeNodeFlags_DefaultOpen))
    {
        changed |= ImGui::DragFloatRange2("Base near / far", &d.fog.base.MinDist, &d.fog.base.MaxDist,
                                         .1f, 0, 100000, "%.3f", nullptr, ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("霧の開始距離と基準終了距離。倍率は終了距離だけに掛かります。");
        changed |= ImGui::SliderFloat("Distance scale", &d.fog.distanceScale, .1f, 5.f,
                                      "%.2fx", ImGuiSliderFlags_AlwaysClamp);
        ImGui::BeginDisabled(d.sky != SkyType::Weather);
        changed |= ImGui::Checkbox("Weather fog", &d.fog.weatherEnabled);
        ImGui::EndDisabled();
        if (d.sky != SkyType::Weather)
        {
            ImGui::TextDisabled("Weather fog requires Sky = Weather.");
        }
        const auto type = changed || setClock ? d.weather.type : env.CurrentWeather();
        const float factor = d.FogFactor(type);
        const float far = d.fog.distanceScale * factor * d.fog.base.MaxDist;
        ImGui::TextWrapped("Scale x weather x far: %.2f x %.2f x %.2f = %.2f",
                           d.fog.distanceScale, factor, d.fog.base.MaxDist, far);
        if (d.fog.base.MinDist < d.fog.base.MaxDist)
        {
            if (far <= d.fog.base.MinDist)
            {
                ImGui::TextColored({1,.6f,.3f,1}, "Far clamped above near");
            }
            ImGui::Text("Effective range: %.3f - %.3f", d.fog.base.MinDist, d.FogFar(type));
        }
    }
    if (ImGui::CollapsingHeader("Manual lighting & fog"))
    {
        int mode = !d.lighting.automatic.has_value() ? 0 : *d.lighting.automatic ? 1 : 2;
        if (ImGui::Combo("Lighting", &mode, "Default\0Auto\0Manual\0"))
        {
            if (mode == 0)
            {
                d.lighting.automatic.reset();
            }
            else
            {
                d.lighting.automatic = mode == 1;
            }
            changed = true;
        }
        const bool automatic = d.ResolveAutomaticLighting();
        ImGui::TextDisabled("Effective lighting: %s", automatic ? "Auto" : "Manual");
        ImGui::BeginDisabled(automatic);
        changed |= ImGui::ColorEdit3("Ambient", &d.lighting.ambient.x);
        changed |= ImGui::DragFloat3("Sun position", &d.lighting.sun.Position.x, 0.1f);
        changed |= ImGui::DragFloat3("Sun target", &d.lighting.sun.Target.x, 0.1f);
        changed |= ImGui::ColorEdit3("Diffuse", &d.lighting.sun.DiffuseColor.x);
        changed |= ImGui::ColorEdit3("Specular", &d.lighting.sun.SpecColor.x);
        changed |= ImGui::DragFloat("Sun intensity", &d.lighting.intensity, 0.01f, 0, 100, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::ColorEdit3("Fog color", &d.fog.base.Color.x);
        ImGui::EndDisabled();
    }
    if (d.lighting.sun.Position == d.lighting.sun.Target || d.fog.base.MinDist >= d.fog.base.MaxDist)
    {
        ImGui::TextColored({1,0.6f,0.3f,1}, "Check sun direction and fog range");
    }
    else if (changed || setClock)
    {
        env.Apply(setClock);
    }
}

void EditLight(EnvironmentLight& light)
{
    ImGui::Checkbox("Enabled", &light.enabled);
    ImGui::InputText("Name", &light.name);
    auto& p = light.data;
    ImGui::DragFloat3("Position", &p.position.x, .1f);
    ImGui::PushItemWidth(210);
    float rgb[] = {p.color.x, p.color.y, p.color.z};
    if (ImGui::ColorEdit3("Color", rgb, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR))
        p.color = Vector3(std::max(0.f, rgb[0]), std::max(0.f, rgb[1]), std::max(0.f, rgb[2]));
    auto edit = [](const char* name, float& field, float speed, float minimum = 0.f) {
        float value = field;
        if (ImGui::DragFloat(name, &value, speed, 0, 0, "%.3f") && std::isfinite(value))
            field = std::max(minimum, value);
    };
    edit("Intensity", p.intensity, .05f);
    edit("Radius", p.radius, .2f);
    if (ImGui::TreeNode("Attenuation"))
    {
        edit("Constant", p.constant, .01f, .001f);
        edit("Linear", p.linear, .001f);
        edit("Quadratic", p.quadratic, .001f);
        ImGui::TreePop();
    }
    ImGui::PopItemWidth();
}

} // namespace

// 環境プリセットの選択と保存を扱い、編集中の設定に反映する。
void EnvironmentEditor::DrawPresets(SceneEnvironment& env)
{
    if (!env.SupportsPresets())
    {
        return;
    }

    std::string selected;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .46f);
    if (ImGui::BeginCombo("Preset", env.PresetID().c_str()))
    {
        for (const auto& id : env.Presets())
        {
            const bool active = id == env.PresetID();
            if (ImGui::Selectable(id.c_str(), active) && !active)
            {
                selected = id;
            }
            if (active)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Preset"))
    {
        mNewPreset.clear();
        mCreateFailed = false;
        ImGui::OpenPopup("New environment preset");
    }
    ImGui::SetItemTooltip("現在の設定を別の環境として保存し、編集対象を切り替えます。");
    if (ImGui::BeginPopupModal("New environment preset", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Copy from %s", env.PresetID().c_str());
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        if (ImGui::InputText("Preset ID", &mNewPreset))
        {
            mCreateFailed = false;
        }
        const bool valid = StudioPaths::ValidId(mNewPreset) && mNewPreset != "Default";
        ImGui::TextDisabled("英字で始まる英数字と _ を使用。連続する _ と Default は使用不可。");
        if (valid)
        {
            ImGui::Text("Environments/%s.json", mNewPreset.c_str());
        }
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button("Create"))
        {
            mCreateFailed = !env.CreatePreset(mNewPreset);
            if (!mCreateFailed)
            {
                mSwitchFailed = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
            ImGui::CloseCurrentPopup();
        }
        if (mCreateFailed)
        {
            ImGui::TextUnformatted("作成できません。ID の重複、設定値、保存先を確認してください。");
        }
        ImGui::EndPopup();
    }

    if (!selected.empty() && env.HasUnsavedChanges())
    {
        mPendingPreset = std::exchange(selected, {});
        ImGui::OpenPopup("Switch environment?");
    }
    if (ImGui::BeginPopupModal("Switch environment?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("%s の未保存の変更を破棄して %s に切り替えますか？",
                    env.PresetID().c_str(), mPendingPreset.c_str());
        if (ImGui::Button("Discard and switch"))
        {
            selected = mPendingPreset;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!selected.empty())
    {
        mSwitchFailed = !env.SwitchPreset(selected);
    }
    if (mSwitchFailed)
    {
        ImGui::TextWrapped("環境を読み込めません。現在の設定を維持しています。");
    }
}

void EnvironmentEditor::DrawPreview(Application& app, SceneEnvironment& environment)
{
    EditEnvironment(environment, *app.GetTimeOfDaySystem());
    ShowEnvironment(app, *app.GetRenderer()->GetLightingManager());
}

// 環境の編集項目を表示し、時刻や天候の変更をプレビューで確認できるようにする。
void EnvironmentEditor::DrawContents(Application& app, SceneEnvironment& env)
{
    auto lighting = app.GetRenderer()->GetLightingManager();
    if (!lighting)
    {
        return;
    }

    DrawPresets(env);
    ImGui::BeginChild("EnvironmentTab", {0, -ImGui::GetFrameHeightWithSpacing() - ImGui::GetTextLineHeightWithSpacing() - 8});
    const bool unsaved = env.Path().empty();
    ImGui::TextWrapped("%s", unsaved ? "Current scene (unsaved)" : env.Path().c_str());
    EditEnvironment(env, *app.GetTimeOfDaySystem());
    if (EditParticles(app, env.Settings().particles, true))
    {
        env.RestartParticles();
    }
    ShowEnvironment(app, *lighting);
    ImGui::Separator();
    // ライトの生成・破棄に追従するため、フレームをまたいで参照を保持しない。
    const auto& lights = lighting->GetPointLights();
    const auto fixed = [&](auto* l) { return env.Owns(l); };
    int used = 0, dynamic = 0;
    for (auto* l : lights)
    {
        if (!l || !l->IsEnabled())
        {
            continue;
        }
        ++used;
        if (!fixed(l))
        {
            ++dynamic;
        }
    }
    const auto count = env.Settings().lighting.pointLights.size();
    ImGui::Text("Fixed %d   Dynamic %d   Free %d / %d", used - dynamic, dynamic,
                std::max(0, kMaxScenePointLights - used), kMaxScenePointLights);
    ImGui::BeginDisabled(count >= kMaxScenePointLights || used >= kMaxScenePointLights);
    if (ImGui::Button("Add point light"))
    {
        env.AddLight({});
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("固定ライトを追加します。動的ライトと合わせて上限まで追加できます。");
    }
    if (lights.empty())
    {
        ImGui::TextDisabled("No point lights in this scene.");
    }
    int active = 0;
    for (size_t i = 0; i < lights.size(); ++i)
    {
        auto* light = lights[i];
        if (!light)
        {
            continue;
        }
        ImGui::PushID(light);
        const auto name = light->GetOwner()->GetActorID();
        const bool expanded = ImGui::TreeNodeEx("light", i == 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0,
                                                "%02zu  %s", i + 1, name.c_str());
        bool remove = false;
        if (expanded)
        {
            if (!fixed(light))
            {
                ImGui::TextDisabled("Dynamic / read only");
                ShowVector("Position", light->GetPosition());
                ShowVector("Color", light->GetColor());
                ImGui::Text("%s  Intensity %.3f  Radius %.3f", light->IsEnabled() ? "On" : "Off",
                            light->GetIntensity(), light->GetRadius());
                ImGui::Text("Attenuation %.3f / %.3f / %.3f", light->GetConstant(), light->GetLinear(), light->GetQuadratic());
            }
            else
            {
                auto& entries = env.Settings().lighting.pointLights;
                for (size_t j = 0; j < entries.size(); ++j)
                {
                    if (env.Light(j) != light) continue;
                    const auto before = entries[j];
                    EditLight(entries[j]);
                    if (before != entries[j]) env.ApplyLight(j);
                    break;
                }
                remove = ImGui::Button("Remove light");
                ImGui::SetItemTooltip("この固定ライトを環境設定から削除します。");
            }
        }
        if (light->IsEnabled() && ++active > kMaxScenePointLights)
        {
            ImGui::TextDisabled("Outside renderer limit (%d)", kMaxScenePointLights);
        }
        if (expanded)
        {
            ImGui::TreePop();
        }
        ImGui::PopID();
        if (remove)
        {
            for (size_t j = 0; j < env.Settings().lighting.pointLights.size(); ++j)
            {
                if (env.Light(j) == light)
                {
                    env.RemoveLight(j);
                    break;
                }
            }
            break; // 登録リストが変わるので次フレームで再列挙する。
        }
    }
    ImGui::EndChild();
    ImGui::Separator();
}

} // namespace toy::kit::gear
