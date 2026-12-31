#pragma once
#include "GearUI/Theme.h"
#include "KitStudio/EventCatalog.h"
#include "Project.h"
#include "../EventFilterEditor.h"
#include "KitEvent/StandardEvents.h"
#include <filesystem>

namespace toy::kit::gear {
class EventPanel
{
    std::shared_ptr<EventCatalog> catalog;
    std::string error, status, search;
    int selected{-1};
    std::string standard;
    bool problemsOnly{};
    std::optional<CatalogReference> jump;
    double checkAt{};

    void Refresh(bool discard = false)
    {
        error.clear();
        try
        {
            if (discard)
            {
                catalog->Open();
            }
            else
            {
                catalog->Refresh();
            }
            status.clear();
            selected = -1;
            standard.clear();
        }
        catch (const std::exception& e)
        {
            error = e.what();
        }
    }

    void Scan()
    {
        if (!error.empty())
        {
            return;
        }
        try { catalog->Scan(); }
        catch (const std::exception& e) { catalog->errors.push_back(e.what()); }
    }

    static void Fields(EventDesc& desc)
    {
        auto& fields = desc.fields;
        ImGui::SeparatorText(Tr("Fields"));
        for (size_t i = 0; i < fields.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            auto& field = fields[i];
            ImGui::InputText(Label("Field name"),&field.name);
            int type = static_cast<int>(field.type);
            if (ImGui::Combo(Label("Type"), &type, EventFieldTypeNames.data(), int(EventFieldTypeNames.size())))
            {
                field.type = static_cast<EventFieldType>(type);
                field.choices.clear();
            }
            ImGui::Checkbox(Label("Required"),&field.required);
            if (field.type == EventFieldType::String)
            {
                auto& choices = field.choices;
                for (size_t j = 0; j < choices.size(); ++j)
                {
                    ImGui::PushID(static_cast<int>(j));
                    ImGui::InputText("##choice",&choices[j]);
                    ImGui::SameLine();
                    const bool remove = ImGui::SmallButton(Label("Remove choice"));
                    ImGui::PopID();
                    if (remove)
                    {
                        choices.erase(choices.begin()+j);
                        break;
                    }
                }
                if (ImGui::SmallButton(Label("Add choice")))
                {
                    choices.emplace_back();
                }
            }
            const bool remove = ImGui::SmallButton(Label("Delete field"));
            ImGui::Separator();
            ImGui::PopID();
            if (remove)
            {
                fields.erase(fields.begin()+i);
                break;
            }
        }
        if (ImGui::Button(Label("Add field")))
        {
            fields.emplace_back();
        }
    }

    void References(const EventRegistry& registry, std::string_view name = {})
    {
        int count = 0;
        for (const auto& ref : catalog->references)
        {
            if (!name.empty() && name != ref.name)
            {
                continue;
            }
            auto issue = ref.Issue(registry);
            if (issue.empty() && ScopeMismatch(ref.use,ref.scope.value_or(registry.Get(ref.name).defaultScope)))
            {
                issue = Tr("This transition requires an explicit scope override.");
            }
            if (ref.use == EventUse::Scenario && issue.empty())
            {
                for (const auto& link : catalog->transitions)
                {
                    if (link.signal == ref)
                    {
                        if (auto warning = link.Warning(registry); !warning.empty())
                        {
                            issue += (issue.empty() ? "" : "\n") + warning;
                        }
                    }
                }
            }
            if (name.empty() && problemsOnly && issue.empty())
            {
                continue;
            }
            const auto location = ref.DisplayLocation();
            if (name.empty() && !search.empty() && ref.name.find(search) == std::string::npos &&
                location.find(search) == std::string::npos)
            {
                continue;
            }
            ++count;
            ImGui::TextColored(ref.IsSignal() ? toy::kit::gear::theme::Accent() : toy::kit::gear::theme::Info(),
                               "%s  %s",ref.IsSignal() ? "Signal" : "Slot",ref.name.c_str());
            if (navigation && ref.CanNavigate())
            {
                ImGui::PushID(&ref);
                ImGui::BeginDisabled(catalog->Dirty());
                if (ImGui::SmallButton(Label("Open")))
                {
                    jump = ref;
                }
                ImGui::EndDisabled();
                ImGui::PopID();
                ImGui::SameLine();
            }
            ImGui::TextWrapped("%s",location.c_str());
            if (!issue.empty())
            {
                EventProblem(issue);
            }
            ImGui::Separator();
        }
        if (!count)
        {
            ImGui::TextDisabled("%s",Tr("No matching references"));
        }
    }

    void Definitions(const EventRegistry& registry)
    {
        auto& rows = catalog->Definitions();
        ImGui::BeginChild("Names",{ImGui::GetContentRegionAvail().x*.34f,0},true);
        if (ImGui::Button(Label("Add event definition")))
        {
            selected = static_cast<int>(rows.size());
            standard.clear();
            rows.emplace_back();
        }
        ImGui::SeparatorText(Tr("Project events"));
        for (int i=0; i<static_cast<int>(rows.size()); ++i)
        {
            ImGui::PushID(i);
            if (ImGui::Selectable(rows[i].name.empty() ? Tr("New event definition") : rows[i].name.c_str(), selected == i))
            {
                selected = i;
                standard.clear();
            }
            ImGui::PopID();
        }
        ImGui::SeparatorText(Tr("Standard events"));
        for (const auto& desc : StandardEvents())
        {
            if (ImGui::Selectable(desc.name.c_str(),standard == desc.name))
            {
                standard = desc.name;
                selected = -1;
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Details",{},true);
        std::string name;
        if (!standard.empty() || (selected >= 0 && selected < static_cast<int>(rows.size())))
        {
            const bool locked = !standard.empty();
            auto copy = locked ? catalog->Registry().Get(standard) : EventDesc{};
            auto& desc = locked ? copy : rows[selected];
            ImGui::PushID(locked ? standard.c_str() : std::to_string(selected).c_str());
            if (locked)
            {
                ImGui::TextDisabled("%s",Tr("Read only"));
            }
            ImGui::BeginDisabled(locked);
            ImGui::InputTextWithHint(Label("Name"),"Category.EventName",&desc.name);
            ImGui::InputText(Label("Description"),&desc.description);
            int scope = static_cast<int>(desc.defaultScope);
            if (ImGui::Combo(Label("Default scope"),&scope,EventScopeNames.data(), int(EventScopeNames.size())))
            {
                desc.defaultScope = static_cast<EventScope>(scope);
            }
            Fields(desc);
            ImGui::EndDisabled();
            name = desc.name;
            if (!locked && ImGui::Button(Label("Delete definition")))
            {
                rows.erase(rows.begin()+selected);
                selected = -1;
                name.clear();
            }
            ImGui::PopID();
        }
        else
        {
            ImGui::TextWrapped("%s",Tr("Select event"));
        }
        if (!name.empty())
        {
            ImGui::SeparatorText(Tr("Saved references"));
            References(registry,name);
        }
        ImGui::EndChild();
    }

public:
    bool navigation{};
    std::optional<CatalogReference> TakeJump()
    {
        auto result = std::move(jump);
        jump.reset();
        return result;
    }

    const EventRegistry& Registry() const
    {
        static const EventRegistry empty;
        return catalog ? catalog->Registry() : empty;
    }

    void Draw(const studio::Project& project)
    {
        const auto& game = project.game;
        if (game.empty())
        {
            return;
        }
        const auto title = Label("Event definitions");
        if (catalog != project.Events())
        {
            catalog = project.Events();
            search.clear();
            Refresh();
        }
        if (!ImGui::IsPopupOpen(title) && ImGui::GetTime() >= checkAt)
        {
            checkAt = ImGui::GetTime()+1;
            if (!catalog->Dirty())
            {
                Refresh();
            }
        }
        if (ImGui::Button(title))
        {
            if (!catalog->Dirty())
            {
                Refresh();
            }
            Scan();
            if (!catalog->Definitions().empty())
            {
                selected = 0;
            }
            else
            {
                standard = StandardEvents().front().name;
            }
            ImGui::OpenPopup(title);
        }
        if (!error.empty())
        {
            EventProblem(error);
        }
        const auto display = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSize({std::min(920.f,display.x*.92f),std::min(720.f,display.y*.9f)},ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(title,nullptr,ImGuiWindowFlags_NoSavedSettings))
        {
            return;
        }
        EventRegistry preview;
        std::string issue = error;
        try { preview = EventDocument{catalog->Definitions()}.Build(); }
        catch (const std::exception& e) { issue = e.what(); }
        const bool dirty = catalog->Dirty();
        ImGui::Text("%s%s", studio::Utf8(DefinitionPaths::Events()).c_str(), dirty ? " *" : "");
        ImGui::SameLine();
        ImGui::BeginDisabled(!dirty || !issue.empty());
        if (ImGui::Button(Label("Save")))
        {
            try { catalog->Save(); status.clear(); }
            catch (const std::exception& e) { status = e.what(); }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label(dirty ? "Discard" : "Reload")))
        {
            Refresh(true);
            Scan();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(catalog->Dirty());
        if (ImGui::Button(Label("Close")))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        if (!issue.empty())
        {
            EventProblem(issue);
        }
        if (!status.empty())
        {
            EventProblem(status);
        }
        if (!error.empty())
        {
            ImGui::EndPopup();
            return;
        }
        if (ImGui::BeginTabBar("Event tabs"))
        {
            if (ImGui::BeginTabItem(Label("Definitions")))
            {
                Definitions(preview);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Label("Signal / Slot")))
            {
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x*.5f);
                ImGui::InputTextWithHint("##search",Tr("Event or file"),&search);
                ImGui::SameLine();
                ImGui::Checkbox(Label("Problems only"),&problemsOnly);
                ImGui::TextWrapped("%s",Tr("Saved files only. Dynamically computed names are not listed."));
                ImGui::BeginChild("Refs",{},true);
                for (const auto& message : catalog->errors)
                {
                    EventProblem(message);
                }
                References(preview);
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        if (jump)
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
};
}
