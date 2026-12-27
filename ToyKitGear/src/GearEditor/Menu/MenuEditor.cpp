#include "MenuEditor.h"
#include "GearUI/Text.h"
#include "KitEvent/EventDocument.h"
#include <imgui.h>
#include <imgui_stdlib.h>

namespace toy::kit::gear {
void MenuEditor::Load(const std::string& id)
{
    document.Open(id);
    draft = document.Baseline();
    selected = 0;
    error.clear();
}

void MenuEditor::Open(const std::string& id)
{
    if (id.empty() || draft.id == id) return;
    if (Dirty())
    {
        error = Tr("Save or discard the current menu first.");
        return;
    }
    try { Load(id); }
    catch (const std::exception& e) { error = e.what(); }
}

void MenuEditor::Draw()
{
    ImGui::SeparatorText(Tr("Menu Designer"));
    try
    {
        ImGui::BeginDisabled(Dirty());
        if (ImGui::BeginCombo(Label("Menu ID"), draft.id.c_str()))
        {
            for (const auto& id : MenuIds(document.Paths()))
                if (ImGui::Selectable(id.c_str(), id == draft.id)) Open(id);
            ImGui::EndCombo();
        }
        ImGui::InputText(Label("New ID"), &newId);
        const bool create = ImGui::Button(Label("Create menu"));
        ImGui::EndDisabled();
        if (create)
        {
            document.Create(newId);
            draft = document.Baseline();
            draft.items.push_back({.label = Tr("Close"), .action = MenuActionType::Close});
            newId.clear();
            error.clear();
            selected = 0;
        }
        if (!draft.id.empty())
        {
            if (ImGui::Button(Label("Save")))
            {
                document.Save(draft);
                error.clear();
            }
            ImGui::SameLine();
            if (ImGui::Button(Dirty() ? Label("Discard changes") : Label("Reload")))
            {
                if (document.IsNew()) { draft = {}; error.clear(); }
                else Load(draft.id);
            }
            if (!draft.id.empty() && !document.IsNew())
            {
                ImGui::SameLine();
                if (ImGui::Button(Label("Delete"))) ImGui::OpenPopup("delete-menu");
                if (ImGui::BeginPopup("delete-menu"))
                {
                    ImGui::Text("%s  %s", Tr("Delete menu?"), draft.id.c_str());
                    if (ImGui::Button(Label("Delete")))
                    {
                        try { document.Delete(); draft = {}; error.clear(); }
                        catch (const std::exception& e) { error = e.what(); }
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(Label("Cancel"))) ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
            }
        }
        if (!draft.id.empty()) Inspector();
    }
    catch (const std::exception& e) { error = e.what(); }
    if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
}

void MenuEditor::Inspector()
{
    ImGui::InputText(Label("Title"), &draft.title);
    ImGui::Checkbox(Label("Pause game"), &draft.pauseGame);
    ImGui::SameLine();
    ImGui::Checkbox(Label("Allow cancel"), &draft.allowCancel);
    ImGui::DragFloat(Label("Width"), &draft.width, 1, 64, 4096, "%.0f");
    ImGui::DragFloat(Label("Row height"), &draft.itemHeight, 1, 16, 256, "%.0f");
    ImGui::SeparatorText(Tr("Menu items"));
    auto& items = draft.items;
    for (int i = 0; i < int(items.size()); ++i)
    {
        ImGui::PushID(i);
        if (ImGui::Selectable(items[i].label.empty() ? "..." : items[i].label.c_str(), i == selected)) selected = i;
        ImGui::PopID();
    }
    if (ImGui::Button(Label("Add menu item")))
    {
        selected = int(items.size());
        items.push_back({.label = Tr("New item")});
    }
    if (items.empty()) return;
    ImGui::SameLine();
    if (ImGui::Button(Label("Duplicate")))
    {
        auto copy = items[selected];
        items.insert(items.begin() + selected + 1, copy);
        ++selected;
    }
    ImGui::SameLine();
    if (ImGui::Button(Label("Remove")))
    {
        items.erase(items.begin() + selected);
        selected = std::max(0, selected - 1);
        return;
    }
    if (ImGui::SmallButton(Label("Move up")) && selected > 0)
    {
        std::swap(items[selected], items[selected-1]);
        --selected;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(Label("Move down")) && selected + 1 < int(items.size()))
    {
        std::swap(items[selected], items[selected+1]);
        ++selected;
    }
    auto& item = items[selected];
    ImGui::InputText(Label("Label"), &item.label);
    const char* names[] = {Tr("Emit event"), Tr("Open menu"), Tr("Close"), Tr("Close all")};
    int action = int(item.action);
    if (ImGui::Combo(Label("Action"), &action, names, 4))
    {
        item.action = MenuActionType(action);
        item.target.clear();
        item.closeMenu = true;
    }
    if (item.action == MenuActionType::EmitEvent)
    {
        if (ImGui::BeginCombo(Label("Menu event"), item.target.c_str()))
        {
            try
            {
                const auto events = ProjectEvents(document.Paths());
                for (const auto& [name, desc] : events.Definitions())
                {
                    if ((desc.defaultScope != EventScope::Scene && desc.defaultScope != EventScope::Game) ||
                        std::ranges::any_of(desc.fields, &EventFieldDesc::required)) continue;
                    if (ImGui::Selectable(name.c_str(), item.target == name)) item.target = name;
                }
            }
            catch (const std::exception& e) { ImGui::TextWrapped("%s", e.what()); }
            ImGui::EndCombo();
        }
        ImGui::Checkbox(Label("Close before event"), &item.closeMenu);
    }
    if (item.action == MenuActionType::OpenMenu && ImGui::BeginCombo(Label("Submenu"), item.target.c_str()))
    {
        for (const auto& id : MenuIds(document.Paths()))
            if (id != draft.id && ImGui::Selectable(id.c_str(), item.target == id)) item.target = id;
        ImGui::EndCombo();
    }
    ImGui::InputText(Label("Confirmation question"), &item.question);
}
} // namespace toy::kit::gear
