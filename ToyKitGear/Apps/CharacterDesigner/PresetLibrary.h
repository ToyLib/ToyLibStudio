#pragma once

#include "GearUI/Theme.h"
#include "Project.h"
#include "Utils/StringUtil.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <set>
#include <sstream>
#include "GearUI/Text.h"

using toy::kit::gear::Tr;

namespace character_designer {
using toy::kit::gear::Label;

// 検索条件は Designer 内だけに保持し、状態の割り当てや保存データには含めない。
struct PresetLibrary
{
    using Spec = rt::CharacterRegistry::BehaviorSpec;
    std::string query, category, tag;

    bool Matches(const std::string& id, const Spec& spec) const
    {
        const auto& info = spec.library;
        if (!spec.preset || (!category.empty() && info.category != category) ||
            (!tag.empty() && std::ranges::find(info.tags, tag) == info.tags.end()))
        {
            return false;
        }
        if (query.empty())
        {
            return true;
        }
        const auto text = StringUtil::ToLower(id + " " + info.displayName + " " + info.category + " " +
            StringUtil::Join(info.tags, " ") + " " + spec.description + " " + info.requirements + " " +
            StringUtil::Join(spec.DefaultActionIds(), " ") + (spec.create ? " C++" : "") + (spec.script.empty() ? "" : " Lua"));
        std::istringstream words(StringUtil::ToLower(query));
        for (std::string word; words >> word; )
        {
            if (text.find(word) == std::string::npos)
            {
                return false;
            }
        }
        return true;
    }

    static std::string Unavailable(const rt::CharacterRegistry& registry, const Spec& spec, CharacterRole role)
    {
        if (spec.UsesLeaderDistances() &&
            role != CharacterRole::Companion)
        {
            return Tr("Companion only.");
        }
        for (const auto& [name, slot] : spec.actionSlots)
        {
            if (slot.required && slot.defaultId.empty() &&
                std::ranges::none_of(registry.actions, [&](const auto& entry)
                {
                    return slot.Accepts(entry.second) && (!entry.second.playerOnly || role == CharacterRole::Player);
                }))
            {
                return Tr("This character does not have ") + slot.preset + Tr(".");
            }
        }
        for (const auto& id : spec.DefaultActionIds())
        {
            auto it = registry.actions.find(id);
            if (it == registry.actions.end())
            {
                return Tr("This character does not have ") + id + Tr(".");
            }
            if (it->second.playerOnly && role != CharacterRole::Player)
            {
                return id + Tr(" is Player only.");
            }
        }
        return {};
    }

    void DrawFilters(const rt::CharacterRegistry& registry)
    {
        std::set<std::string> categories, tags;
        for (const auto& [id, spec] : registry.behaviors)
        {
            if (spec.preset)
            {
                if (!spec.library.category.empty())
                {
                    categories.insert(spec.library.category);
                }
                tags.insert(spec.library.tags.begin(), spec.library.tags.end());
            }
        }
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##PresetSearch", Tr("Search name, description, tag or action"), &query);
        const auto choose = [](const char* label, const char* all, std::string& value, const auto& items)
        {
            if (ImGui::BeginCombo(label, value.empty() ? all : value.c_str()))
            {
                if (ImGui::Selectable(all, value.empty()))
                {
                    value.clear();
                }
                for (const auto& item : items)
                {
                    if (ImGui::Selectable(item.c_str(), value == item))
                    {
                        value = item;
                    }
                }
                ImGui::EndCombo();
            }
        };
        const auto& style = ImGui::GetStyle();
        const float clearWidth = ImGui::CalcTextSize(Tr("Clear")).x + 2 * style.FramePadding.x;
        const float width = (ImGui::GetContentRegionAvail().x - clearWidth - 2 * style.ItemSpacing.x) / 2;
        ImGui::SetNextItemWidth(width);
        choose("##Category", Tr("All categories"), category, categories);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(width);
        choose("##Tag", Tr("All tags"), tag, tags);
        ImGui::SameLine();
        if (ImGui::Button(Label("Clear")))
        {
            *this = {};
        }
        ImGui::Separator();
    }

    static bool Choice(const std::string& id, const Spec& spec, bool active, const std::string& reason)
    {
        auto label = id;
        if (spec.preset)
        {
            if (!spec.library.displayName.empty())
            {
                label = spec.library.displayName + "  " + id;
            }
            label += spec.script.empty() ? "  [C++]" : spec.create ? "  [C++ / Lua]" : "  [Lua]";
            label += "###" + id;
        }
        ImGui::BeginDisabled(!reason.empty());
        const bool chosen = ImGui::Selectable(label.c_str(), active);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
            ImGui::TextUnformatted(id.c_str());
            if (!reason.empty())
            {
                ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", reason.c_str());
            }
            Details(spec);
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        return chosen;
    }

    static void Details(const Spec& spec)
    {
        const auto& info = spec.library;
        if (!info.category.empty() || !info.tags.empty())
        {
            const auto separator = !info.category.empty() && !info.tags.empty() ? "  /  " : "";
            ImGui::TextWrapped("%s%s%s", info.category.c_str(), separator, StringUtil::Join(info.tags, ", ").c_str());
        }
        if (!spec.description.empty())
        {
            ImGui::TextWrapped("%s", spec.description.c_str());
        }
        if (!info.requirements.empty())
        {
            ImGui::TextWrapped(Tr("Requirements  %s"), info.requirements.c_str());
        }
        if (!spec.DefaultActionIds().empty())
        {
            ImGui::TextWrapped(Tr("Actions  %s"), StringUtil::Join(spec.DefaultActionIds(), ", ").c_str());
        }
    }
};

} // namespace character_designer
