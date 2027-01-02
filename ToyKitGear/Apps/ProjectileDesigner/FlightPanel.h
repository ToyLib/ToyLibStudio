#pragma once

#include "KitGameplay/Projectile/ProjectileDocument.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>

namespace studio::projectile_editor
{
using namespace toy::kit;
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

struct FlightPanel
{
    ProjectileAsset& asset;
    ProjectileDocument& document;
    const DefinitionPaths& paths;
    const std::string& id;
    const std::vector<std::string>& scripts;

    void Draw()
    {
        auto& draft = asset.desc;
        ImGui::SeparatorText(Tr("Flight"));
        if (ImGui::RadioButton(Label("Single"), !draft.orbit) && draft.orbit)
        {
            draft.orbit.reset();
            draft.groupScript.clear();
            asset.groupSource.clear();
        }
        ImGui::SameLine();
        if (ImGui::RadioButton(Label("Barrage"), draft.orbit.has_value()) && !draft.orbit)
        {
            draft.orbit.emplace();
            draft.motion.chargeSec = 0;
        }
        auto field = [&](const char* label, float& value) { ImGui::DragFloat(label, &value, .05f, 0, 1000); };
        field(Label("Speed"), draft.motion.speed);
        field(Label("Lifetime (s)"), draft.flightSec);
        if (!draft.orbit)
        {
            field(Label("Charge (s)"), draft.motion.chargeSec);
        }
        field(Label("Homing"), draft.motion.homingRate);
        if (draft.orbit)
        {
            auto& o = *draft.orbit;
            if (ImGui::Button(Label("Ring")))
            {
                o = {};
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Fan")))
            {
                o = {9,.4f,0,0,30,120,true};
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Spiral")))
            {
                o = {16,2,.2f,.06f,0,360,true};
            }
            ImGui::DragInt(Label("Count"), &o.count, 1, 1, MaxProjectileCount, "%d", ImGuiSliderFlags_AlwaysClamp);
            field(Label("Radius"), o.radius);
            ImGui::DragFloat(Label("Start height"), &o.startHeight, .05f);
            ImGui::SliderFloat(Label("Start angle"), &o.startDeg, -180, 180);
            ImGui::SliderFloat(Label("Arc"), &o.arcDeg, 1, 360);
            field(Label("Orbit (s)"), o.orbitSec);
            field(Label("Interval (s)"), o.intervalSec);
            ImGui::Checkbox(Label("Radial release"), &o.radial);
            if (draft.groupScript.empty() && o.orbitSec + (o.count-1)*o.intervalSec >= draft.flightSec)
            {
                ImGui::TextWrapped("%s", Tr("Some shots expire before release."));
            }
            Script("Group Behavior", draft.groupScript, asset.groupSource, "Group",
                   "return {onTick = function(self, ctx)\n  if ctx.elapsed < 0.5 then return 'Orbit' end\n  return 'Release'\nend}");
        }
        Script("Individual Behavior", draft.individualScript, asset.individualSource, "Individual",
               "return {onTick = function(self, ctx)\n  if ctx.elapsed < .2 then return 'Straight' end\n  if ctx.elapsed < .5 then return 'Stop' end\n  return 'Home'\nend}");
    }

private:
    void Script(const char* label, std::string& name, std::string& code, const char* suffix, const char* example)
    {
        ImGui::PushID(label);
        std::string selected;
        if (ImGui::BeginCombo(Label(label), name.empty() ? Tr("Built-in") : name.c_str()))
        {
            if (ImGui::Selectable(Label("Built-in")))
            {
                name.clear();
                code.clear();
            }
            if (ImGui::Selectable(Label("New Lua...")))
            {
                name = DefinitionPaths::LuaFile((id.empty() ? "Projectile" : id) + suffix);
                code = example;
            }
            for (const auto& script : scripts)
            {
                if (ImGui::Selectable(script.c_str()))
                {
                    selected = script;
                }
            }
            ImGui::EndCombo();
        }
        if (!name.empty() || !code.empty())
        {
            ImGui::InputText(Label("Lua file"), &name);
            ImGui::TextDisabled("%s", label[0] == 'G' ? "Orbit / Release [, deg/s, height/s]" : "Straight / Stop / Home");
            ImGui::InputTextMultiline("##Lua", &code, {-1,110});
        }
        ImGui::PopID();
        if (!selected.empty())
        {
            auto source = document.SelectScript(paths, selected);
            name = selected;
            code = std::move(source);
        }
    }
};
}
