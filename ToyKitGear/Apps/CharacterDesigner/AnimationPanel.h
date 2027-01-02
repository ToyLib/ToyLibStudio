#pragma once

#include "Project.h"
#include "BehaviorDesigner.h"
#include "KitCharacter/Definition/ColliderLimits.h"
#include "Asset/Geometry/Mesh.h"
#include "Animation/AnimationPlayer.h"
#include "Asset/Animation/AnimationClip.h"
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"
#include "ToyLib.h"
#include <imgui_stdlib.h>

namespace character_designer
{
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

struct AnimationPanel
{
    CharacterDesc& character;
    const CharacterDesc& defaults;
    toy::SkeletalMeshComponent* skin{};
    int& clip;
    float& rate;
    std::string& error;
    std::string& newMotionKey;
    std::string& trialMotion;
    bool& requiredMotionsOnly;

    // モデルのアニメーションクリップを選び、キャラクターが各動作で使う割り当てを編集する。
    void MotionTransitions(toy::AnimationPlayer& player, std::size_t clipCount)
    {
        ImGui::SeparatorText(Tr("Motion transitions"));
        auto& rules = character.motionTransitions;
        if (ImGui::Button(Label("Add transition")))
        {
            rules.emplace_back();
        }
        if (rules.empty())
        {
            return;
        }
        const auto clips = toy::kit::character::ResolveMotionClips(character);
        auto selectMotion = [&](const char* title, std::string& key)
        {
            ImGui::SetNextItemWidth(-120.f);
            if (ImGui::BeginCombo(Label(title), key.empty() ? "---" : key.c_str()))
            {
                for (const auto& [name, index] : clips)
                {
                    const auto item = name + "  (" + std::to_string(index) + ")";
                    if (ImGui::Selectable(item.c_str(), name == key))
                    {
                        key = name;
                    }
                }
                ImGui::EndCombo();
            }
        };
        for (std::size_t i = 0; i < rules.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            auto& rule = rules[i];
            ImGui::Separator();
            selectMotion("Source motion", rule.from);
            selectMotion("Destination motion", rule.to);
            ImGui::SetNextItemWidth(-150.f);
            ImGui::DragFloat(Label("Transition blend (s)"), &rule.blendSec, .01f, 0.f,
                             std::numeric_limits<float>::max(), "%.3f", ImGuiSliderFlags_AlwaysClamp);
            const bool preview = ImGui::Button(Label("Preview transition"));
            ImGui::SameLine();
            const bool remove = ImGui::Button(Label("Delete"));
            ImGui::PopID();
            if (remove)
            {
                rules.erase(rules.begin() + i);
                player.SetTransitions({});
                break;
            }
            if (preview)
            {
                try
                {
                    const auto resolved = toy::kit::character::ResolveMotionTransitions(character);
                    const auto& transition = resolved.at(i);
                    if (std::size_t(transition.from) >= clipCount || std::size_t(transition.to) >= clipCount)
                    {
                        error = Tr("Outside the model's clip range. Check the assignment.");
                        continue;
                    }
                    player.SetTransitions({});
                    player.Play(transition.from);
                    player.Seek(0.f);
                    player.SetTransitions(resolved);
                    clip = transition.to;
                    player.Play(clip);
                    player.Resume();
                }
                catch (const std::invalid_argument& issue)
                {
                    error = issue.what();
                }
            }
        }
    }

    void Animations()
    {
        auto* player = skin->Animation();
        if (!player)
        {
            return;
        }
        const auto& clips = skin->GetMesh()->GetAnimationClips();
        auto label = [&](int i) {
            return std::to_string(i) + "   " + (size_t(i) < clips.size() ? clips[i].mName : Tr("Invalid clip"));
        };
        auto preview = [&](int index, bool once)
        {
            if (size_t(index) >= clips.size())
            {
                error = Tr("Outside the model's clip range. Check the assignment.");
                return;
            }
            player->SetTransitions({});
            clip = index;
            // 単発モーションは終端で止め、同じ行の再生ボタンで何度でも確認できる。
            if (once)
            {
                player->PlayOnce(clip, -1);
            }
            else
            {
                player->Play(clip);
            }
            player->Resume();
        };
        ImGui::Text(Tr("Preview   %s"), label(clip).c_str());
        if (player->IsFinished() && !player->IsLooping())
        {
            if (ImGui::Button(Label("Replay")))
            {
                preview(clip, true);
            }
        }
        else if (ImGui::Button(player->IsPaused() ? Label("Play") : Label("Pause")))
        {
            player->IsPaused() ? player->Resume() : player->Pause();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-145.f);
        ImGui::SliderFloat(Label("Preview speed only"), &rate, .1f, 2, "%.1fx", ImGuiSliderFlags_AlwaysClamp);
        player->SetSpeed(rate);

        if (ImGui::BeginCombo(Label("Browse clips"), label(clip).c_str()))
        {
            for (int i = 0; i < int(clips.size()); ++i)
            {
                if (ImGui::Selectable(label(i).c_str(), clip == i))
                {
                    preview(i, false);
                }
            }
            ImGui::EndCombo();
        }
        MotionTransitions(*player, clips.size());
        ImGui::SeparatorText(Tr("Action assignments"));
        if (ImGui::Button(Label("Revert assignments")))
        {
            trialMotion.clear();
            toy::kit::character::ResetMotionAssignments(character, defaults);
            player->SetClipSpeeds(toy::kit::character::ResolveMotionSpeeds(character));
            player->SetTransitions({});
            preview(character.ResolveMotions().idle, false);
        }
        const auto& custom = character.motions.custom;
        if (character.role == toy::kit::CharacterRole::Enemy || character.role == toy::kit::CharacterRole::Companion || character.flight)
        {
            bool enabled = character.flight.has_value();
            if (ImGui::Checkbox(Label("Flight##Character"), &enabled))
            {
                if (enabled)
                {
                    character.flight.emplace();
                    for (const auto& binding : toy::kit::character::MotionBindings)
                    {
                        auto& setting = character.motions.*binding.setting;
                        if (!setting && binding.category == std::string_view("Flight"))
                        {
                            toy::kit::character::SetMotionClip(character, binding.key, character.ResolveMotions().idle);
                        }
                    }
                }
                else
                {
                    character.flight.reset();
                }
            }
            if (auto& flight = character.flight)
            {
                ImGui::InputFloat(Label("Height above ground"), &flight->height);
                ImGui::InputFloat(Label("Rise speed"), &flight->riseSpeed);
                ImGui::InputFloat(Label("Descent speed"), &flight->fallSpeed);
                ImGui::TextUnformatted("PlayMotion: takeOff / hover / glide / land");
            }
        }
        ImGui::SeparatorText("PlayMotion");
        ImGui::SetNextItemWidth(-100);
        ImGui::InputTextWithHint("##motionKey", Tr("Motion key"), &newMotionKey);
        BehaviorTip(Tr("Enter a key starting with a letter. Registers the clip selected in Browse clips."));
        ImGui::SameLine();
        const bool validKey = toy::kit::character::ValidCustomMotionKey(newMotionKey) && !custom.contains(newMotionKey);
        ImGui::BeginDisabled(!validKey || size_t(clip) >= clips.size());
        if (ImGui::Button(Label("Add key")))
        {
            toy::kit::character::SetMotionClip(character, newMotionKey, clip);
            newMotionKey.clear();
        }
        ImGui::EndDisabled();
        if (!newMotionKey.empty() && !validKey)
        {
            ImGui::TextWrapped("%s", Tr("The key is used, reserved or invalid."));
        }
        ImGui::Checkbox(Label("Required motions only"), &requiredMotionsOnly);
        ImGui::TextWrapped("%s", Tr("Motions using the same clip share its speed."));
        if (!ImGui::BeginTable("Motion clips", 4, ImGuiTableFlags_RowBg))
        {
            return;
        }
        ImGui::TableSetupColumn(Label("Action"), ImGuiTableColumnFlags_WidthFixed, 112);
        ImGui::TableSetupColumn(Label("Clip"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(Label("Motion speed"), ImGuiTableColumnFlags_WidthFixed, 78);
        ImGui::TableSetupColumn(Label("Preview"), ImGuiTableColumnFlags_WidthFixed, 58);
        ImGui::TableHeadersRow();
        auto refreshSpeeds = [&]()
        {
            player->SetClipSpeeds(toy::kit::character::ResolveMotionSpeeds(character));
        };
        auto row = [&](const auto& binding, int index, const std::optional<int>* setting = nullptr)
        {
            ImGui::PushID(binding.key);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(binding.label);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            const bool inherited = setting && !setting->has_value();
            std::string title = index < 0 ? Tr("Unassigned") : label(index);
            if (inherited && index >= 0)
            {
                auto source = binding.fallback;
                while (source != toy::kit::MotionKey::Count)
                {
                    const auto& fallback = toy::kit::character::MotionBindings[static_cast<std::size_t>(source)];
                    if (character.motions.*fallback.setting)
                    {
                        title = std::string(fallback.key) + " → " + title;
                        break;
                    }
                    source = fallback.fallback;
                }
            }
            if (ImGui::BeginCombo("##clip", title.c_str()))
            {
                if (setting && ImGui::Selectable(Label("Default"), inherited) && !inherited)
                {
                    toy::kit::character::SetMotionClip(character, binding.key, std::nullopt);
                    index = character.ResolveMotions().*binding.member;
                    refreshSpeeds();
                    if (index >= 0)
                    {
                        preview(index, binding.once);
                    }
                }
                for (int i = 0; i < int(clips.size()); ++i)
                {
                    if (ImGui::Selectable(label(i).c_str(), !inherited && index == i))
                    {
                        toy::kit::character::SetMotionClip(character, binding.key, i);
                        index = i;
                        refreshSpeeds();
                        preview(i, binding.once);
                    }
                    if (i == index)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(index < 0);
            float speed = toy::kit::character::GetMotionSpeed(character, binding.key);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::DragFloat("##speed", &speed, .01f, .001f, std::numeric_limits<float>::max(),
                                 "%.3fx", ImGuiSliderFlags_AlwaysClamp))
            {
                toy::kit::character::SetMotionSpeed(character, binding.key, speed);
                refreshSpeeds();
            }
            ImGui::TableNextColumn();
            if (ImGui::Button(binding.once ? Label("Once") : Label("Loop"), {-1, 0}))
            {
                preview(index, binding.once);
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        };
        for (const std::string_view category : {"Basic", "Combat", "AI", "Skill", "Flight"})
        {
            bool heading = false;
            for (const auto& binding : toy::kit::character::MotionBindings)
            {
                if (category != binding.category)
                {
                    continue;
                }
                if (requiredMotionsOnly && !character.RequiresMotion(binding.id) &&
                    !std::ranges::any_of(character.ActionsOf<toy::kit::SkillDesc>(), [&](const auto& skill)
                    {
                        return skill.motion == binding.key;
                    }))
                {
                    continue;
                }
                if (!heading)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", category.data());
                    heading = true;
                }
                row(binding, character.ResolveMotions().*binding.member, &(character.motions.*binding.setting));
            }
        }
        ImGui::PushID("custom");
        std::string removed;
        for (auto& [key, index] : custom)
        {
            const toy::kit::character::MotionBinding binding{toy::kit::MotionKey::Count, key.c_str(), key.c_str(), "Custom", nullptr, nullptr, toy::kit::MotionKey::Count, true};
            row(binding, index);
            ImGui::PushID(key.c_str());
            if (toy::kit::gear::editor::DangerButton(Label("Remove"), {}, true))
            {
                removed = key;
            }
            ImGui::PopID();
        }
        if (!removed.empty())
        {
            toy::kit::character::SetMotionClip(character, removed, std::nullopt);
            refreshSpeeds();
            if (trialMotion == removed)
            {
                trialMotion.clear();
            }
        }
        ImGui::PopID();
        ImGui::EndTable();
        if (character.role == CharacterRole::Player && character.ResolveMotions().jump == character.ResolveMotions().idle)
        {
            ImGui::TextWrapped("%s", Tr("Jump and Idle are the same. Check the jump clip."));
        }
    }
};
}
