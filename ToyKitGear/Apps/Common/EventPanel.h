#pragma once
#include "GearUI/EventText.h"
#include "GearUI/Theme.h"
#include "KitEvent/EventCatalog.h"
#include "Project.h"
#include "../EventFilterEditor.h"
#include "KitEvent/StandardEvents.h"
#include <filesystem>
#include <utility>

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
    std::string focusName;
    bool focusKey{}, openDefinition{}, focusTab{};

    void SelectDefinition()
    {
        selected = -1;
        standard.clear();
        status.clear();
        focusTab = true;
        if (focusKey)
        {
            if (std::ranges::count(catalog->ProgressKeys(), focusName, &ProgressKeyDesc::key) == 1)
            {
                return;
            }
        }
        else
        {
            const auto& rows = catalog->Definitions();
            if (std::ranges::count(rows, focusName, &EventDesc::name) == 1)
            {
                selected = static_cast<int>(std::ranges::find(rows, focusName, &EventDesc::name) - rows.begin());
                return;
            }
            if (std::ranges::any_of(StandardEvents(), [&](const auto& row) { return row.name == focusName; }))
            {
                standard = focusName;
                return;
            }
        }
        status = Tr("Cannot identify the definition. ") + focusName;
        focusName.clear();
    }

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
            auto types = EventFieldTypeNames;
            for (auto& name : types)
            {
                name = Tr(name);
            }
            if (ImGui::Combo(Label("Type"), &type, types.data(), static_cast<int>(types.size())))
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
                               "%s  %s",ref.IsSignal() ? Tr("Signal") : Tr("Slot"),ref.name.c_str());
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

    void ProgressUpdates(const EventRegistry& registry, std::vector<ProgressUpdate>& rules)
    {
        ImGui::PushID("updates");
        if (ImGui::SmallButton(Label("Add automatic update on event")))
        {
            rules.emplace_back();
            status.clear();
        }
        if (rules.size() > 1)
        {
            ImGui::TextDisabled("%s", Tr("Updates are checked from top to bottom. Only the first match is applied."));
        }
        for (size_t i = 0; i < rules.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            auto& rule = rules[i];
            ImGui::Text(Tr("Event %zu"), i + 1);
            ImGui::SameLine();
            const bool remove = ImGui::SmallButton(Label("Remove update"));
            bool moveUp{};
            if (i > 0)
            {
                ImGui::SameLine();
                moveUp = ImGui::SmallButton(Label("Move up"));
            }
            if (PickEvent(registry, rule.when.event, EventUse::PhaseTransition))
            {
                rule.when.filter.clear();
                status.clear();
            }
            if (const auto* event = registry.Find(rule.when.event))
            {
                if (EditEventFields(*event, rule.when.filter, false))
                {
                    status.clear();
                }
            }
            int operation = static_cast<int>(rule.operation);
            if (ImGui::Combo(Label("Operation"), &operation, toy::kit::gear::Items("Add value\0Set value\0")))
            {
                rule.operation = static_cast<ProgressUpdate::Operation>(operation);
                status.clear();
            }
            if (ImGui::InputInt(Label("Value"), &rule.value))
            {
                status.clear();
            }
            ImGui::PopID();
            if (remove)
            {
                rules.erase(rules.begin() + i);
                status.clear();
                break;
            }
            if (moveUp)
            {
                std::swap(rules[i - 1], rules[i]);
                status.clear();
            }
        }
        ImGui::PopID();
    }

    void ProgressKeys(const EventRegistry& registry)
    {
        auto& rows = catalog->ProgressKeys();
        if (ImGui::Button(Label("Add progress key")))
        {
            rows.emplace_back();
            status.clear();
        }
        ImGui::TextWrapped("%s", Tr("Event updates are applied before phase transitions are evaluated for the same event."));
        ImGui::BeginChild("ProgressKeys");
        for (size_t i = 0; i < rows.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            ImGui::Separator();
            auto& row = rows[i];
            if (focusKey && !focusName.empty() && row.key == focusName)
            {
                ImGui::TextColored(theme::Accent(), "▶ %s", row.key.c_str());
                if (focusTab)
                {
                    ImGui::SetScrollHereY(.2f);
                }
            }
            const auto refs = catalog->progressReferences.find(row.key);
            const bool used = refs != catalog->progressReferences.end();
            const bool locked = used && catalog->Registry().ProgressKeys().contains(row.key) &&
                std::ranges::count(rows, row.key, &ProgressKeyDesc::key) == 1;
            ImGui::BeginDisabled(locked);
            if (ImGui::InputTextWithHint(Label("Progress key"), "QuestCount", &row.key))
            {
                status.clear();
            }
            ImGui::SameLine();
            const bool remove = ImGui::SmallButton(Label("Remove"));
            ImGui::EndDisabled();
            if (ImGui::InputTextWithHint(Label("Display name"), Tr("Quests completed"), &row.label))
            {
                status.clear();
            }
            ProgressUpdates(registry, row.updates);
            if (locked)
            {
                ImGui::TextDisabled("%s", Tr("References (keys in use cannot be renamed or deleted)"));
                for (const auto& location : refs->second)
                {
                    ImGui::BulletText("%s", location.c_str());
                }
            }
            ImGui::PopID();
            if (remove)
            {
                rows.erase(rows.begin() + i);
                status.clear();
                break;
            }
        }
        ImGui::EndChild();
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
            if (focusTab && selected == i)
            {
                ImGui::SetScrollHereY(.3f);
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
            if (focusTab && standard == desc.name)
            {
                ImGui::SetScrollHereY(.3f);
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Details",{},true);
        if (focusTab && !focusKey)
        {
            ImGui::SetScrollY(0.f);
        }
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
            auto scopes = EventScopeNames;
            for (size_t i = 0; i < scopes.size(); ++i)
            {
                scopes[i] = EventScopeText(static_cast<EventScope>(i));
            }
            if (ImGui::Combo(Label("Default scope"), &scope, scopes.data(), static_cast<int>(scopes.size())))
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
    void FocusDefinition(const std::string& name, bool key)
    {
        focusName = name;
        focusKey = key;
        openDefinition = true;
    }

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
        if (ImGui::Button(title) || openDefinition)
        {
            if (!catalog->Dirty())
            {
                Refresh();
            }
            Scan();
            if (std::exchange(openDefinition, false))
            {
                SelectDefinition();
            }
            else
            {
                focusName.clear();
                focusTab = false;
                standard.clear();
                selected = -1;
                if (!catalog->Definitions().empty())
                {
                    selected = 0;
                }
                else
                {
                    standard = StandardEvents().front().name;
                }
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
        try
        {
            // 更新先のキーやイベントが未選択でも、編集中のイベントを候補に残す。
            preview = EventDocument{catalog->Definitions()}.Build();
            for (const auto& key : catalog->ProgressKeys())
            {
                preview.RegisterProgressKey(key.key, key.label, key.updates);
            }
        }
        catch (const std::exception& e)
        {
            issue = e.what();
        }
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
            if (ImGui::BeginTabItem(Label("Definitions"), nullptr, focusTab && !focusKey ? ImGuiTabItemFlags_SetSelected : 0))
            {
                Definitions(preview);
                if (!focusKey)
                {
                    focusTab = false;
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Label("Progress key"), nullptr, focusTab && focusKey ? ImGuiTabItemFlags_SetSelected : 0))
            {
                ProgressKeys(preview);
                if (focusKey)
                {
                    focusTab = false;
                }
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
