#include "GearUI/Theme.h"
#include "GearEditor/Environment/ParticleEditor.h"
#include "GearEditor/Environment/LocalLightEditor.h"
#include "GearEditor/PreviewGuides.h"
#include "Environment/EnvironmentSystem.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearEditor/Environment/EnvironmentEditor.h"
#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Render/IRenderer.h"
#include "Render/LightingManager.h"
#include "KitScene/SceneEditingSession.h"
#include "Environment/TimeOfDaySystem.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cmath>
#include <utility>
#include <unordered_map>
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Items;
using toy::kit::gear::Tr;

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
    ImGui::TextDisabled("%s", Tr("Environment"));
    ImGui::SameLine();
    ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", automatic ? Tr("Automatic lighting") : Tr("Scene settings"));
    if (!ImGui::CollapsingHeader(Label("Environment details (read only)")))
    {
        return;
    }

    // EnvironmentSystem が毎フレーム更新する値には書き戻さない。
    const auto& sun = lighting.GetDirectionalLight();
    if (sun.Position != sun.Target)
    {
        ShowVector(Tr("Direction"), sun.GetDirection());
    }
    else
    {
        ImGui::TextDisabled("%s", Tr("Direction  unset"));
    }
    ShowVector(Tr("Diffuse"), sun.DiffuseColor);
    ShowVector(Tr("Specular"), sun.SpecColor);
    ImGui::Text(Tr("Sun         %.2f"), lighting.GetSunIntensity());
    ShowVector(Tr("Ambient"), lighting.GetAmbientColor());
    ShowVector(Tr("Fog color"), lighting.GetFogColor());
    ImGui::Text(Tr("Fog range   %.2f - %.2f"), lighting.GetFogMinDist(), lighting.GetFogMaxDist());
}

bool EditStyle(MeshRenderStyle& style, MeshRenderOverride* entry)
{
    bool changed{};
    auto field = [&](auto& value, auto member, auto draw)
    {
        if (!entry)
        {
            changed |= draw(value);
            return;
        }
        auto& setting = entry->*member;
        bool custom = setting.has_value();
        if (ImGui::Checkbox("##custom", &custom))
        {
            if (custom)
            {
                setting = value;
            }
            else
            {
                setting.reset();
            }
            changed = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!custom);
        auto current = setting.value_or(value);
        if (draw(current))
        {
            setting = current;
            changed = true;
        }
        ImGui::EndDisabled();
    };
    ImGui::PushID("toon");
    field(style.toon, &MeshRenderOverride::toon, [](bool& value)
    {
        return ImGui::Checkbox(Label("Toon"), &value);
    });
    ImGui::SetItemTooltip("%s", Tr("Draws shading in steps. The outline can be shown even when Toon is off."));
    ImGui::PopID();
    ImGui::PushID("factor");
    field(style.outlineFactor, &MeshRenderOverride::outlineFactor, [](float& factor)
    {
        float width = (factor - 1.f) * 100.f;
        if (!ImGui::DragFloat(Label("Outline width"), &width, .01f, -10.f, 20.f, "%.2f%%", ImGuiSliderFlags_AlwaysClamp))
        {
            return false;
        }
        factor = 1.f + width / 100.f;
        return true;
    });
    ImGui::SetItemTooltip("%s", Tr("Scale of the outline model. 0% or less hides it. Try 0.1-1% first."));
    ImGui::PopID();
    ImGui::PushID("color");
    field(style.outlineColor, &MeshRenderOverride::outlineColor, [](Vector3& color)
    {
        return ImGui::ColorEdit3(Label("Outline color"), &color.x);
    });
    ImGui::PopID();
    return changed;
}

bool EditRendering(MeshRendering& rendering, std::string& id)
{
    if (!ImGui::CollapsingHeader(Label("Mesh rendering")))
    {
        return false;
    }
    bool changed = EditStyle(rendering.defaults, nullptr);
    ImGui::TextWrapped("%s", Tr("Check the left box to override a setting for this character."));
    ImGui::InputText(Label("Character ID"), &id);
    ImGui::BeginDisabled(!DefinitionPaths::ValidId(id) || rendering.characterOverrides.contains(id));
    if (ImGui::Button(Label("Add")))
    {
        rendering.characterOverrides.try_emplace(id);
        id.clear();
        changed = true;
    }
    ImGui::EndDisabled();
    for (auto it = rendering.characterOverrides.begin(); it != rendering.characterOverrides.end();)
    {
        ImGui::PushID(it->first.c_str());
        bool open = ImGui::TreeNode(it->first.c_str());
        ImGui::SameLine();
        bool remove = ImGui::SmallButton(Label("Remove"));
        if (open)
        {
            changed |= EditStyle(rendering.defaults, &it->second);
            ImGui::TreePop();
        }
        ImGui::PopID();
        changed |= remove;
        it = remove ? rendering.characterOverrides.erase(it) : std::next(it);
    }
    return changed;
}

void EditEnvironment(EnvironmentRuntime& env, Application& app, bool paused = false, std::string* characterId = nullptr)
{
    auto& clock = *app.GetTimeOfDaySystem();
    const auto& system = *app.GetEnvironmentSystem();
    auto& d = env.Settings();
    ImGui::Text(Tr("Now %02d:%02d"), clock.GetHour(), clock.GetMinute());
    ImGui::SameLine();
    bool changed = ImGui::Checkbox(Label("Running"), &d.time.running);
    ImGui::SetItemTooltip("%s", Tr("Advances in-game time. When off, time stays where it is."));
    if (characterId)
    {
        changed |= EditRendering(d.meshRendering, *characterId);
    }
    bool setClock = false;
    // 表示中の値をそのまま保存用の下書きにコピーしない。操作した項目だけを書き込む。
    auto weather = paused ? env.CurrentWeather() : d.weather.type;
    bool weatherEdited{};
    if (ImGui::CollapsingHeader(Label("Post Effect")))
    {
        bool enabled = d.postEffect.has_value();
        if (ImGui::Checkbox(Label("Override stage effect"), &enabled))
        {
            if (enabled)
            {
                d.postEffect.emplace();
            }
            else
            {
                d.postEffect.reset();
            }
            changed = true;
        }
        if (d.postEffect)
        {
            int type = static_cast<int>(d.postEffect->type);
            if (ImGui::Combo(Label("Effect type"), &type, PostEffectNames, IM_ARRAYSIZE(PostEffectNames)))
            {
                d.postEffect->type = static_cast<PostEffectType>(type);
                changed = true;
            }
            changed |= ImGui::SliderFloat(Label("Effect intensity"), &d.postEffect->intensity, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
    }
    if (ImGui::CollapsingHeader(Label("Time & weather"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        const int start = d.time.hour * 60 + d.time.minute;
        int minutes = paused ? clock.GetHour() * 60 + clock.GetMinute() : start;
        if (paused)
        {
            ImGui::TextDisabled(Tr("Save values: %02d:%02d / %s"), d.time.hour, d.time.minute,
                                WeatherNames[static_cast<int>(d.weather.type)]);
        }
        char label[16];
        std::snprintf(label, sizeof(label), "%02d:%02d", minutes / 60, minutes % 60);
        bool editTime = ImGui::SliderInt(Label(paused ? "Time of day" : "Start"), &minutes, 0, 1439,
                                         label, ImGuiSliderFlags_AlwaysClamp);
        if (paused && minutes != start && ImGui::SmallButton(Label("Use current time as start")))
        {
            editTime = true;
        }
        if (editTime)
        {
            d.time.hour = minutes / 60;
            d.time.minute = minutes % 60;
            setClock = true;
        }
        changed |= ImGui::DragFloat(Label("Time scale"), &d.time.scale, 10, 0, 86400, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::Checkbox(Label("Restore time on exit"), &d.time.restoreOnExit);
        int sky = static_cast<int>(d.sky);
        if (ImGui::Combo(Label("Sky"), &sky, SkyNames, IM_ARRAYSIZE(SkyNames)))
        {
            d.sky = static_cast<SkyType>(sky);
            changed = true;
        }
        if (d.sky == SkyType::Space)
        {
            auto slider = [&](const char* label, float& value, float min, float max) {
                changed |= ImGui::SliderFloat(label, &value, min, max, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            };
            slider(Label("Star density"), d.space.starDensity, 0, 1);
            slider(Label("Star brightness"), d.space.starBrightness, 0, 5);
            slider(Label("Nebula strength"), d.space.nebulaStrength, 0, 3);
            slider(Label("Rotation (rad/s)"), d.space.rotationSpeed, -1, 1);
        }
        else
        {
            int type = static_cast<int>(weather);
            if (ImGui::Combo(Label("Weather"), &type, WeatherNames, IM_ARRAYSIZE(WeatherNames)) ||
                (paused && weather != d.weather.type && ImGui::SmallButton(Label("Use current weather"))))
            {
                weather = static_cast<WeatherType>(type);
                d.weather.type = weather;
                weatherEdited = true;
                changed = true;
            }
            changed |= ImGui::Checkbox(Label("Overlay"), &d.weather.overlay);
            changed |= ImGui::SliderFloat(Label("Rain / snow / mist"), &d.weather.intensity, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
    }
    if (ImGui::CollapsingHeader(Label("Fog distance"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        changed |= ImGui::DragFloatRange2(Label("Base near / far"), &d.fog.base.MinDist, &d.fog.base.MaxDist,
                                         .1f, 0, 100000, "%.3f", nullptr, ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Fog start and base end distances. The scale applies only to the end distance."));
        changed |= ImGui::SliderFloat(Label("Distance scale"), &d.fog.distanceScale, .1f, 5.f,
                                      "%.2fx", ImGuiSliderFlags_AlwaysClamp);
        ImGui::BeginDisabled(d.sky != SkyType::Weather);
        changed |= ImGui::Checkbox(Label("Weather fog"), &d.fog.weatherEnabled);
        ImGui::EndDisabled();
        if (d.sky != SkyType::Weather)
        {
            ImGui::TextDisabled("%s", Tr("Weather fog requires Sky = Weather."));
        }
        if (system.WeatherFadeRemaining() > 0.f && !weatherEdited)
        {
            const auto& fog = system.State().fog;
            ImGui::Text(Tr("Effective range: %.3f - %.3f"), fog.MinDist, fog.MaxDist);
        }
        else
        {
            const auto type = weatherEdited ? weather : env.CurrentWeather();
            const float factor = d.FogFactor(type);
            const float far = d.fog.distanceScale * factor * d.fog.base.MaxDist;
            ImGui::TextWrapped(Tr("Scale x weather x far: %.2f x %.2f x %.2f = %.2f"),
                               d.fog.distanceScale, factor, d.fog.base.MaxDist, far);
            if (d.fog.base.MinDist < d.fog.base.MaxDist)
            {
                if (far <= d.fog.base.MinDist)
                {
                    ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Far clamped above near"));
                }
                ImGui::Text(Tr("Effective range: %.3f - %.3f"), d.fog.base.MinDist, d.FogFar(type));
            }
        }
    }
    if (ImGui::CollapsingHeader(Label("Manual lighting & fog")))
    {
        int mode = !d.lighting.automatic.has_value() ? 0 : *d.lighting.automatic ? 1 : 2;
        if (ImGui::Combo(Label("Lighting"), &mode, Items("Default\0Auto\0Manual\0")))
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
        ImGui::TextDisabled(Tr("Effective lighting: %s"), automatic ? Tr("Auto") : Tr("Manual"));
        ImGui::BeginDisabled(automatic);
        changed |= ImGui::ColorEdit3(Label("Ambient"), &d.lighting.ambient.x);
        changed |= ImGui::DragFloat3(Label("Sun position"), &d.lighting.sun.Position.x, 0.1f);
        changed |= ImGui::DragFloat3(Label("Sun target"), &d.lighting.sun.Target.x, 0.1f);
        changed |= ImGui::ColorEdit3(Label("Diffuse"), &d.lighting.sun.DiffuseColor.x);
        changed |= ImGui::ColorEdit3(Label("Specular"), &d.lighting.sun.SpecColor.x);
        changed |= ImGui::DragFloat(Label("Sun intensity"), &d.lighting.intensity, 0.01f, 0, 100, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::ColorEdit3(Label("Fog color"), &d.fog.base.Color.x);
        ImGui::EndDisabled();
    }
    if (d.lighting.sun.Position == d.lighting.sun.Target || d.fog.base.MinDist >= d.fog.base.MaxDist)
    {
        ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Check sun direction and fog range"));
    }
    else if (changed || setClock)
    {
        // 再生中のフェーズの天候を、照明などの編集で基本設定に戻さない。
        env.Apply(setClock, weatherEdited ? weather : env.CurrentWeather());
    }
}

} // namespace

// 環境プリセットの選択と保存を扱い、編集中の設定に反映する。
void EnvironmentEditor::DrawPresets(EnvironmentEditing& env)
{
    if (!env.Document().SupportsPresets())
    {
        return;
    }

    std::string selected;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .46f);
    if (ImGui::BeginCombo(Label("Preset"), env.Document().PresetID().c_str()))
    {
        for (const auto& id : env.Document().Presets())
        {
            const bool active = id == env.Document().PresetID();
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
    if (ImGui::Button(Label("+ Preset")))
    {
        mNewPreset.clear();
        mCreateFailed = false;
        ImGui::OpenPopup(Label("New environment preset"));
    }
    ImGui::SetItemTooltip("%s", Tr("Saves the current settings as a new environment and switches to it."));
    if (ImGui::BeginPopupModal(Label("New environment preset"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text(Tr("Copy from %s"), env.Document().PresetID().c_str());
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        if (ImGui::InputText(Label("Preset ID"), &mNewPreset))
        {
            mCreateFailed = false;
        }
        const bool valid = DefinitionPaths::ValidId(mNewPreset) && mNewPreset != "Default";
        ImGui::TextDisabled("%s", Tr("Start with a letter; use letters, digits and _. No consecutive _ and not Default."));
        if (valid)
        {
            ImGui::Text("Environments/%s.json", mNewPreset.c_str());
        }
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button(Label("Create")))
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
        if (ImGui::Button(Label("Cancel")))
        {
            ImGui::CloseCurrentPopup();
        }
        if (mCreateFailed)
        {
            ImGui::TextUnformatted(Tr("Cannot create. Check for a duplicate ID, the values and the destination."));
        }
        ImGui::EndPopup();
    }

    if (!selected.empty() && env.HasUnsavedChanges())
    {
        mPendingPreset = std::exchange(selected, {});
        ImGui::OpenPopup(Label("Switch environment?"));
    }
    if (ImGui::BeginPopupModal(Label("Switch environment?"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text(Tr("Discard unsaved changes to %s and switch to %s?"),
                    env.Document().PresetID().c_str(), mPendingPreset.c_str());
        if (ImGui::Button(Label("Discard and switch")))
        {
            selected = mPendingPreset;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel")))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!selected.empty())
    {
        mSwitchFailed = !env.OpenPresetForEditing(selected);
    }
    if (mSwitchFailed)
    {
        ImGui::TextWrapped("%s", Tr("Cannot load the environment. The current settings are kept."));
    }
}

void EnvironmentEditor::DrawPreview(Application& app, SceneEnvironment& environment)
{
    EditEnvironment(environment.Runtime(), app);
    ShowEnvironment(app, *app.GetRenderer()->GetLightingManager());
}

// 環境の編集項目を表示し、時刻や天候の変更をプレビューで確認できるようにする。
void EnvironmentEditor::DrawContents(Application& app, EnvironmentEditing& env, bool paused)
{
    auto lighting = app.GetRenderer()->GetLightingManager();
    if (!lighting)
    {
        return;
    }

    ImGui::BeginChild("EnvironmentTab");
    DrawPresets(env);
    EditEnvironment(env.Runtime(), app, paused, &mCharacterId);
    if (EditParticles(env.Document().Paths(), env.Runtime().Settings().particles, true))
    {
        env.ApplyParticleSettings();
    }
    ShowEnvironment(app, *lighting);
    ImGui::Separator();
    // ライトの生成・破棄に追従するため、フレームをまたいで参照を保持しない。
    if (ImGui::Button(Label("Add point light")))
    {
        env.Runtime().AddLight({.name = "Point"});
    }
    ImGui::SameLine();
    if (ImGui::Button(Label("Add spot light")))
    {
        env.Runtime().AddLight({.name = "Spot", .type = LocalLightType::Spot});
    }
    const auto& lights = lighting->GetPointLights();
    auto& entries = env.Runtime().Settings().lighting.localLights;
    std::unordered_map<const PointLightComponent*, size_t> fixed;
    fixed.reserve(entries.size());
    for (size_t i = 0; i < entries.size(); ++i)
    {
        fixed.emplace(env.Runtime().Light(i), i);
    }

    const auto selected = lighting->SelectLocalLights(app.GetRenderer()->GetCameraPosition());
    const auto drawn = std::count_if(selected.begin(), selected.end(), [](auto* l) { return l != nullptr; });
    ImGui::Text(Tr("Fixed %zu   Dynamic %zu   Selected %d / %d"), entries.size(), lights.size() - fixed.size(),
                static_cast<int>(drawn), kMaxScenePointLights);
    ImGui::Checkbox(Label("Light guides"), &mGuides);
    if (lights.empty())
    {
        ImGui::TextDisabled("%s", Tr("No local lights in this scene."));
    }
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
        const auto entry = fixed.find(light);
        bool remove = false;
        bool replaced = false;
        if (expanded)
        {
            if (entry == fixed.end())
            {
                ImGui::TextDisabled("%s", Tr("Dynamic / read only"));
                ShowVector(Tr("Position"), light->GetPosition());
                ShowVector(Tr("Color"), light->GetColor());
                ImGui::Text(Tr("%s  Intensity %.3f  Radius %.3f"), light->IsEnabled() ? Tr("On") : Tr("Off"),
                            light->GetIntensity(), light->GetRadius());
                ImGui::Text(Tr("Attenuation %.3f / %.3f / %.3f"), light->GetConstant(), light->GetLinear(), light->GetQuadratic());
            }
            else
            {
                const auto j = entry->second;
                const auto type = entries[j].type;
                if (EditLocalLight(entries[j]))
                {
                    replaced = type != entries[j].type;
                    env.Runtime().ApplyLight(j);
                }
                if (mGuides)
                {
                    auto* r = app.GetRenderer();
                    DrawLightGuide({r->GetViewMatrix(), r->GetProjectionMatrix(), ImGui::GetIO().DisplaySize,
                                    ImGui::GetBackgroundDrawList()}, entries[j], Matrix4::Identity);
                }
                remove = toy::kit::gear::editor::DangerButton(Label("Remove light"));
                ImGui::SetItemTooltip("%s", Tr("Removes this fixed light from the environment settings."));
            }
        }
        if (!replaced && light->IsEnabled() && std::find(selected.begin(), selected.end(), light) == selected.end())
        {
            ImGui::TextDisabled("%s", Tr("Not selected for this camera"));
        }
        if (expanded)
        {
            ImGui::TreePop();
        }
        ImGui::PopID();
        if (replaced)
        {
            break; // 登録リストが変更された。
        }
        if (remove)
        {
            env.Runtime().RemoveLight(entry->second);
            break; // 登録リストが変わるので次フレームで再列挙する。
        }
    }
    ImGui::EndChild();
}

} // namespace toy::kit::gear
