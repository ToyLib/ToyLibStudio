#include "BehaviorDesigner.h"
#include "GearUI/Theme.h"
#include "KitScript/LuaEngine.h"
#include <algorithm>
#include <array>
#include "GearUI/EditorUI.h"

namespace character_designer
{
void BehaviorDesigner::Graph(const CharacterDesc& actor, const rt::CharacterRegistry& registry, bool narrow, float footer)
{
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = ImGui::GetContentRegionAvail().y - footer;
    if (ImGui::BeginChild("Overview", {narrow ? 0.f : width * .56f, narrow ? height * .5f : -footer},
                          ImGuiChildFlags_Borders))
    {
        const float canvas = std::max(100.f, ImGui::GetContentRegionAvail().y * .7f);
        const int clicked = DrawGraph(draft, draft.states[selected].id, {}, {}, canvas);
        if (clicked >= 0)
        {
            selected = clicked;
        }
    }
    ImGui::EndChild();
    if (!narrow)
    {
        ImGui::SameLine();
    }
    if (ImGui::BeginChild("Graph rules", {0, -footer}, ImGuiChildFlags_Borders))
    {
        ImGui::SeparatorText(draft.states[selected].id.c_str());
        if (!nativeSource)
        {
            Connect(actor, registry);
        }
        else
        {
            ImGui::TextDisabled("%s", Tr("C++  /  Read-only graph"));
            BehaviorTip(Tr(StructureTip));
        }
        ImGui::SeparatorText(Tr("Transitions"));
        Rules(actor, registry);
    }
    ImGui::EndChild();
}

void BehaviorDesigner::Trigger(const CharacterDesc& actor, std::string& name, rt::TransitionTrigger& trigger, const std::vector<std::string>& conditions)
{
    bool event = trigger == rt::TransitionTrigger::Event;
    if (ImGui::Checkbox(Label("Behavior event"), &event))
    {
        trigger = event ? rt::TransitionTrigger::Event : rt::TransitionTrigger::Condition;
        name = event ? "" : conditions.front();
    }
    BehaviorTip(Tr("Evaluate signals emitted by the current behavior on the next agent update."));
    if (!event)
    {
        Choose("Condition", name, conditions);
        return;
    }
    toy::kit::gear::PickEvent(eventPanel.Registry(),name);
    const auto* desc = eventPanel.Registry().Find(name);
    if (desc && desc->defaultScope == toy::kit::EventScope::Scene)
    {
        const auto subscribed = std::ranges::any_of(actor.sceneSlots, [&](const auto& slot) {
            return slot.when.event == name;
        });
        ImGui::TextWrapped("%s", subscribed ? Tr("Subscribed in Character Designer.") :
            Tr("To receive this scene event, add a slot under Attributes."));
    }
    if (desc && ImGui::SmallButton(Label("Copy Lua emitSignal")))
    {
        ImGui::SetClipboardText(("ctx:emitSignal(\"" + name + "\")").c_str());
    }
}

void BehaviorDesigner::Connect(const CharacterDesc& actor, const rt::CharacterRegistry& registry)
{
    if (registry.conditions.empty() || draft.states.size() < 2)
    {
        return;
    }
    if (fromNode.empty())
    {
        if (ImGui::Button(Label("Connect from selected")))
        {
            fromNode = draft.states[selected].id;
        }
        return;
    }
    std::vector<std::string> conditions;
    for (const auto& [id, fn] : registry.conditions)
    {
        conditions.push_back(id);
    }
    if (linkTrigger == rt::TransitionTrigger::Condition && !registry.conditions.contains(linkCondition))
    {
        linkCondition = conditions.front();
    }
    ImGui::TextWrapped(Tr("Select a destination node from %s"), fromNode.c_str());
    Trigger(actor, linkCondition, linkTrigger, conditions);
    ImGui::BeginDisabled(fromNode == draft.states[selected].id ||
        (linkTrigger == rt::TransitionTrigger::Event && !eventPanel.Registry().Find(linkCondition)));
    if (ImGui::Button(Label("Connect")))
    {
        if (ConnectStates(draft, fromNode, draft.states[selected].id, linkCondition, linkTrigger))
        {
            fromNode.clear();
        }
        else
        {
            message = Tr("This transition already exists. Check Transitions.");
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(Label("Cancel link")))
    {
        fromNode.clear();
    }
}
}
