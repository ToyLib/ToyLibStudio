#pragma once
#include "GearUI/EventText.h"
#include "KitScenario/ScenarioDocument.h"
#include "GearUI/Theme.h"
#include "Navigation.h"

namespace flow_designer {
struct ScenarioInspector
{
    Navigation& nav;
    using View = Navigation::View;

    RenameDialog renameNode;
    int highlightedNode{-1}, highlightedRoute{-1};
    double highlightUntil{};

    void RouteHeading(int index, bool choice)
    {
        const bool focus = nav.focusRoute == index;
        if (focus)
        {
            highlightedNode = nav.selected;
            highlightedRoute = index;
            highlightUntil = ImGui::GetTime() + 3.0;
        }
        const bool highlight = nav.selected == highlightedNode && index == highlightedRoute &&
                               ImGui::GetTime() < highlightUntil;
        const auto color = highlight ? toy::kit::gear::theme::Accent() : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
        if (choice)
        {
            ImGui::TextColored(color, Tr("CHOICE %d"), index + 1);
        }
        else
        {
            ImGui::TextColored(color, "%s", Tr("NEXT"));
        }
        if (focus)
        {
            ImGui::SetScrollHereY(.15f);
            nav.focusRoute = -1;
        }
    }

    void Route(toy::kit::ScenarioRoute& route)
    {
        const auto& registry = nav.eventPanel.Registry();
        const std::string current = route.emission ? route.emission->event : "";
        const auto label = route.emission ? current : route.next.empty() ? Tr("End") : route.next;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##route", label.c_str()))
        {
            if (ImGui::Selectable(Label("End"), !route.emission && route.next.empty()))
            {
                route = {};
            }
            if (ImGui::BeginMenu(Label("Event")))
            {
                if (auto* desc = toy::kit::gear::EventMenu(registry,current,toy::kit::EventUse::Scenario); desc && current != desc->name)
                {
                    route = {.emission=toy::kit::EventEmissionDesc{desc->name,toy::kit::gear::RequiredFields(*desc),{}}};
                }
                ImGui::EndMenu();
            }
            for (const auto& node : nav.Nodes())
            {
                if (ImGui::Selectable(("> " + node.id).c_str(),route.next == node.id))
                {
                    route = {.next=node.id};
                }
            }
            ImGui::EndCombo();
        }
        if (!route.emission)
        {
            return;
        }
        if (auto* desc = registry.Find(route.emission->event))
        {
            using toy::kit::EventScope;
            auto& emission = *route.emission;
            const auto defaultLabel = std::string(Tr("Default")) + " (" + toy::kit::gear::EventScopeText(desc->defaultScope) + ")";
            if (ImGui::BeginCombo(Label("Scope"),emission.scope ? toy::kit::gear::EventScopeText(*emission.scope) : defaultLabel.c_str()))
            {
                if (ImGui::Selectable(defaultLabel.c_str(),!emission.scope))
                {
                    emission.scope.reset();
                }
                for (auto scope : {EventScope::Game,EventScope::Scene,EventScope::Phase,EventScope::Broadcast})
                {
                    if (ImGui::Selectable(toy::kit::gear::EventScopeText(scope),emission.scope == scope))
                    {
                        emission.scope = scope;
                    }
                }
                ImGui::EndCombo();
            }
            const auto scope = emission.scope.value_or(desc->defaultScope);
            if (scope == EventScope::Self || scope == EventScope::Target)
            {
                toy::kit::gear::EventProblem(Tr("Requires a character address."));
            }
            toy::kit::gear::EditEventFields(*desc,emission.payload,true);
        }
        else
        {
            toy::kit::gear::EventProblem(std::string(Tr("Undefined event"))+"  "+route.emission->event);
        }
    }

    void Environment(toy::kit::ScenarioNode& node)
    {
        ImGui::SeparatorText(Tr("ENVIRONMENT"));
        const auto id = node.environment.value_or("");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##environment", id.empty() ? Tr("Keep current") : id.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                nav.Try([&] { nav.environments = ScanEnvironments(nav.project.Paths()); });
            }
            if (ImGui::Selectable(Label("Keep current"), id.empty()))
            {
                node.environment.reset();
                node.environmentDuration = 0.f;
            }
            if (ImGui::Selectable(Label("Default"), id == "Default"))
            {
                node.environment = "Default";
            }
            for (const auto& [preset, scenes] : nav.environments)
            {
                std::string label = preset + "   /   ";
                for (const auto& scene : scenes)
                {
                    if (scene != scenes.front())
                    {
                        label += ", ";
                    }
                    label += scene;
                }
                if (ImGui::Selectable(label.c_str(), id == preset))
                {
                    node.environment = preset;
                }
            }
            if (nav.environments.empty())
            {
                ImGui::TextWrapped("%s", Tr("Add with F10 → Environment → + Preset."));
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("%s", Tr("Loads the chosen environment from the running scene when this line starts."));
        if (node.environment)
        {
            ImGui::DragFloat(Label("Weather and local light blend (s)"), &node.environmentDuration, 0.05f, 0.f, 0.f, "%.2f");
            node.environmentDuration = std::max(0.f, node.environmentDuration);
        }
        if (!id.empty() && id != "Default" && !nav.environments.contains(id))
        {
            ImGui::TextWrapped("%s", Tr("The environment was not found."));
        }
    }

    // 会話シーンで使うカメラの位置や注視先を編集し、ショットの見え方を調整する。
    void Camera(toy::kit::ScenarioNode& node)
    {
        ImGui::Separator();
        bool enabled = node.camera.has_value();
        if (ImGui::Checkbox(Label("Camera"), &enabled))
        {
            if (enabled)
            {
                node.camera.emplace();
            }
            else
            {
                node.camera.reset();
            }
        }
        ImGui::SetItemTooltip("%s", Tr("Lines with this off keep the previous shot."));
        if (!enabled)
        {
            return;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(Label("Refresh markers")))
        {
            nav.Try([&] { nav.cameras = CameraOptions::Scan(nav.project.Paths()); });
        }

        auto& camera = *node.camera;
        auto& position = camera.position;
        const auto actor = camera.actor;
        const auto sceneID = nav.fromPhase ? nav.phases.draft.file.parent_path().filename().string() : std::string{};
        const auto& actors = nav.cameras.ActorsFor(sceneID);
        ImGui::TextDisabled("%s", Tr("POSITION  /  Scene Marker"));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##position", position.empty() ? Tr("Scene Marker...") : position.c_str()))
        {
            for (const auto& [scene, ids] : nav.cameras.scenes)
            {
                ImGui::SeparatorText(scene.c_str());
                ImGui::PushID(scene.c_str());
                for (const auto& id : ids)
                {
                    if (ImGui::Selectable(id.c_str(), position == id))
                    {
                        position = id;
                    }
                }
                ImGui::PopID();
            }
            if (nav.cameras.scenes.empty())
            {
                ImGui::TextDisabled("%s", Tr("No scene markers"));
            }
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("%s", Tr("LOOK AT  /  Actor"));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##actor", actor.empty() ? Tr("Look at actor...") : actor.c_str()))
        {
            for (const auto& [id, data] : actors)
            {
                if (ImGui::Selectable((id + "  /  " + data.name).c_str(), id == actor) && id != actor)
                {
                    nav.cameras.ChangeActor(camera, id, sceneID);
                }
            }
            ImGui::EndCombo();
        }
        const auto it = actors.find(camera.actor);
        ImGui::TextDisabled("%s", Tr("TARGET  /  Character Marker"));
        const auto marker = camera.marker;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##characterMarker", marker.empty() ? Tr("No Character Marker") : marker.c_str()))
        {
            if (ImGui::Selectable(Label("No Character Marker"), marker.empty()))
            {
                camera.marker.clear();
            }
            if (it != actors.end())
            {
                for (const auto& id : it->second.markers)
                {
                    if (ImGui::Selectable(id.c_str(), marker == id))
                    {
                        camera.marker = id;
                    }
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::TreeNode(Label("Manual IDs")))
        {
            ImGui::InputText(Label("Position"), &position);
            ImGui::InputText(Label("Actor"), &camera.actor);
            ImGui::InputText(Label("Marker"), &camera.marker);
            ImGui::TreePop();
        }
        if (position.empty() || camera.actor.empty())
        {
            ImGui::TextWrapped("%s", Tr("Select a camera position and an actor."));
        }
        else if (!std::ranges::any_of(nav.cameras.scenes, [&](const auto& pair) {
                     return std::ranges::find(pair.second, position) != pair.second.end(); }))
        {
            ImGui::TextWrapped("%s", Tr("The camera position is not in the list."));
        }
        else if (it == actors.end())
        {
            ImGui::TextWrapped("%s", Tr("The actor ID is not in the character list."));
        }
        else if (!marker.empty() && std::ranges::find(it->second.markers, marker) == it->second.markers.end())
        {
            ImGui::TextWrapped("%s", Tr("This character has no such marker."));
        }

        float duration = camera.duration;
        if (ImGui::DragFloat(Label("Seconds"), &duration, .01f, 0, 0, "%.2f") && std::isfinite(duration))
        {
            camera.duration = std::max(0.f, duration);
        }
        ImGui::SetItemTooltip("%s", Tr("0 s cuts instantly. A positive value blends."));
        auto values = camera.offset;
        ImGui::TextUnformatted(Tr("Offset"));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::DragFloat3("##offset", values.data(), .01f, 0, 0, "%.3f") &&
            std::ranges::all_of(values, [](float v) { return std::isfinite(v); }))
        {
            camera.offset = values;
        }
        ImGui::Separator();
    }

    void Staging(toy::kit::ScenarioStaging& stage)
    {
        if (!ImGui::CollapsingHeader(Label("Scenario staging")))
        {
            return;
        }
        ImGui::PushID("staging");
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * .53f);
        auto& shot = stage.shot;
        ImGui::InputFloat(Label("Side distance"), &shot.sideDistance);
        ImGui::InputFloat(Label("Toward first"), &shot.towardFirst);
        ImGui::InputFloat(Label("Eye height"), &shot.eyeHeight);
        ImGui::InputFloat(Label("Target height"), &shot.targetHeight);
        ImGui::InputFloat(Label("Blend seconds"), &shot.duration);
        if (stage.firstXZ)
        {
            ImGui::InputFloat2(Label("First XZ"), stage.firstXZ->data());
        }
        if (stage.secondXZ)
        {
            ImGui::InputFloat2(Label("Second XZ"), stage.secondXZ->data());
        }
        if (stage.secondScale)
        {
            ImGui::InputFloat(Label("Second scale"), &*stage.secondScale);
        }
        if (stage.returnView)
        {
            ImGui::InputText(Label("Return eye marker"), &stage.returnView->eye);
            ImGui::InputText(Label("Return target marker"), &stage.returnView->target);
        }
        if (stage.motion)
        {
            ImGui::InputFloat(Label("Motion delay"), &stage.motion->delay);
            ImGui::InputFloat(Label("Motion seconds"), &stage.motion->duration);
        }
        if (stage.light)
        {
            ImGui::ColorEdit3(Label("Light RGB"), stage.light->color.data());
            ImGui::InputFloat(Label("Light power"), &stage.light->intensity);
        }
        if (stage.sound)
        {
            ImGui::InputText(Label("Start SE"), &stage.sound->path);
            ImGui::SliderFloat(Label("SE gain"), &stage.sound->volume, 0.f, 1.f);
        }
        if (stage.particles)
        {
            ImGui::InputText(Label("Intro particle"), &stage.particles->intro);
            ImGui::InputFloat(Label("Intro height"), &stage.particles->height);
            ImGui::InputText(Label("Start particle"), &stage.particles->start);
            ImGui::InputText(Label("End particle"), &stage.particles->end);
        }
        if (stage.message)
        {
            ImGui::InputText(Label("End message"), &stage.message->text);
            ImGui::InputFloat(Label("Message seconds"), &stage.message->seconds);
        }
        if (stage.glow)
        {
            auto& glow = *stage.glow;
            ImGui::ColorEdit3(Label("Glow 1"), glow.colors[0].data());
            ImGui::ColorEdit3(Label("Glow 2"), glow.colors[1].data());
            ImGui::ColorEdit3(Label("Glow 3"), glow.colors[2].data());
            ImGui::InputFloat(Label("Pulse speed"), &glow.pulseSpeed);
            ImGui::InputFloat(Label("Glow spacing"), &glow.spacing);
            ImGui::InputFloat(Label("Glow height"), &glow.height);
            ImGui::InputFloat(Label("Rise distance"), &glow.rise);
            ImGui::InputFloat(Label("Stagger seconds"), &glow.stagger);
            ImGui::InputFloat(Label("Rise seconds"), &glow.seconds);
            ImGui::InputFloat(Label("Beam delay"), &glow.beamDelay);
            ImGui::InputFloat(Label("Glow intensity"), &glow.intensity);
            ImGui::InputFloat(Label("Pulse intensity"), &glow.pulseIntensity);
        }
        ImGui::PopItemWidth();
        ImGui::PopID();
    }

    void Draw()
    {
        auto& node = nav.Nodes()[nav.selected];
        ImGui::PushID(nav.selected);
        renameNode.Draw("NODE ID",node.id,[&](const std::string& id) {
            nav.doc.data.Rename(nav.selected,id);
        });
        if (nav.doc.data.start == node.id)
        {
            ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", Tr("Start node"));
        }
        else if (ImGui::Button(Label("Set as start")))
        {
            nav.doc.data.start = node.id;
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", Tr("SPEAKER  /  blank for narration"));
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##speaker", &node.speaker);
        ImGui::TextDisabled("%s", Tr("TEXT"));
        ImGui::InputTextMultiline("##text", &node.text, {-1, ImGui::GetTextLineHeight() * 6});
        if (nav.doc.data.staging)
        {
            Staging(*nav.doc.data.staging);
        }
        Environment(node);
        Camera(node);
        if (node.choices.empty())
        {
            RouteHeading(0, false);
            Route(node.routes.front());
        }
        else
        {
            auto& choices = node.choices;
            int remove = -1, up = -1;
            for (int i = 0; i < static_cast<int>(choices.size()); ++i)
            {
                ImGui::PushID(i);
                ImGui::Separator();
                RouteHeading(i, true);
                ImGui::SameLine();
                if (ImGui::RadioButton(Label("Default"), node.defaultChoice == i))
                {
                    node.defaultChoice = i;
                }
                ImGui::SameLine();
                if (toy::kit::gear::editor::DangerButton(Label("Remove"), {}, true))
                {
                    remove = i;
                }
                if (i > 0)
                {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(Label("Up")))
                    {
                        up = i;
                    }
                }
                ImGui::SetNextItemWidth(-1);
                ImGui::InputText("##choice", &choices[i]);
                Route(node.routes[i]);
                ImGui::PopID();
            }
            if (up > 0)
            {
                nav.doc.data.MoveChoiceUp(nav.selected, up);
            }
            if (remove >= 0)
            {
                nav.doc.data.RemoveChoice(nav.selected, remove);
            }
        }
        if (ImGui::Button(Label("+ Choice")))
        {
            nav.doc.data.AddChoice(nav.selected);
        }
        ImGui::Spacing();
        ImGui::Separator();
        if (toy::kit::gear::editor::DangerButton(Label("Delete node")))
        {
            ImGui::OpenPopup(Label("Delete?"));
        }
        if (ImGui::BeginPopup(Label("Delete?")))
        {
            if (ImGui::Button(Label("Confirm delete")))
            {
                nav.Try([&] {
                    nav.doc.data.Remove(nav.selected);
                    nav.positions.erase(nav.positions.begin() + nav.selected);
                    nav.Select(nav.doc.data.Find(nav.doc.data.start));
                });
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
};
} // namespace flow_designer
