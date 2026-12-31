#pragma once

#include "KitStudio/DirectionDocument.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <optional>

namespace toy::kit::gear
{
class DirectionPanel
{
public:
    bool Dirty() const { return mDocument && mDraft != mDocument->Baseline(); }

    void Draw(const DefinitionPaths& paths, const std::string& scene)
    {
        const bool reload = ImGui::Button(Label("Reload from disk"));
        if (!mAttempted || reload)
        {
            mAttempted = true;
            try
            {
                DirectionDocument next(paths, scene);
                mDraft = next.Baseline();
                mDocument = std::move(next);
                mMessage.clear();
            }
            catch (const std::exception& error)
            {
                mMessage = error.what();
            }
        }
        if (!mDocument)
        {
            ImGui::TextWrapped("%s", mMessage.c_str());
            return;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!Dirty());
        if (ImGui::Button(Label("Revert")))
        {
            mDraft = mDocument->Baseline();
            mMessage.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Save")))
        {
            try
            {
                if (mDocument->ChangedOnDisk())
                {
                    throw std::runtime_error(Tr("File changed on disk. Reload before saving."));
                }
                mDocument->Save(mDraft);
                mMessage = Tr("Saved. Restart the scene to apply.");
            }
            catch (const std::exception& error)
            {
                mMessage = error.what();
            }
        }
        ImGui::EndDisabled();
        ImGui::TextWrapped("%s", mMessage.c_str());
        ImGui::TextDisabled(Tr("Scene: %s   |   Changes take effect on scene entry"), scene.c_str());
        if (ImGui::BeginTabBar("DirectionTabs"))
        {
            if (ImGui::BeginTabItem(Label("Cutscenes")))
            {
                AddEntry(mDraft.cuts, CutDesc{{ShotDesc{}}, {}});
                for (auto& [id, cut] : mDraft.cuts)
                {
                    ImGui::PushID(id.c_str());
                    if (ImGui::CollapsingHeader(id.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
                    {
                        DrawCut(cut);
                    }
                    ImGui::PopID();
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Label("Boss battles")))
            {
                AddEntry(mDraft.battles, BattleDesc{});
                ImGui::InputInt(Label("Preview max HP"), &mMaxHp);
                mMaxHp = std::clamp(mMaxHp, 2, 1000000);
                for (auto& [id, battle] : mDraft.battles)
                {
                    ImGui::PushID(id.c_str());
                    ImGui::Separator();
                    ImGui::TextUnformatted(id.c_str());
                    ImGui::SliderInt(Label("Transition HP"), &battle.transitionPercent, 1, 99, "%d%%", ImGuiSliderFlags_AlwaysClamp);
                    const int hp = battle.TransitionHP(mMaxHp);
                    const auto text = std::to_string(hp) + " / " + std::to_string(mMaxHp);
                    ImGui::ProgressBar(static_cast<float>(hp) / mMaxHp, {-1, 0}, text.c_str());
                    ImGui::PopID();
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }

private:
    template<class Value>
    void AddEntry(std::map<std::string, Value>& entries, Value value)
    {
        ImGui::InputText(Label("New ID"), &mId);
        ImGui::SameLine();
        ImGui::BeginDisabled(!DefinitionPaths::ValidId(mId) || entries.contains(mId));
        if (ImGui::Button(Label("Add")))
        {
            entries.emplace(mId, std::move(value));
            mId.clear();
        }
        ImGui::EndDisabled();
    }

    // 各ショットを実時間に比例した幅で表示し、効果の発火位置を重ねる。
    static void DrawCut(CutDesc& cut)
    {
        const float total = cut.Duration();
        ImGui::Text(Tr("Timeline   %.2f s"), total);
        const auto pos = ImGui::GetCursorScreenPos();
        const float width = std::max(1.f, ImGui::GetContentRegionAvail().x);
        const float height = ImGui::GetFrameHeight();
        auto* draw = ImGui::GetWindowDrawList();
        float at{};
        for (std::size_t i = 0; i < cut.shots.size(); ++i)
        {
            const float x = pos.x + width * (at / total);
            at += cut.shots[i].duration;
            const auto color = i % 2 ? IM_COL32(46, 112, 151, 255) : IM_COL32(38, 139, 125, 255);
            draw->AddRectFilled({x, pos.y}, {pos.x + width * (at / total), pos.y + height}, color);
        }
        for (const auto& [name, time] : cut.cues)
        {
            const float x = pos.x + width * std::clamp(time / total, 0.f, 1.f);
            draw->AddLine({x, pos.y}, {x, pos.y + height}, IM_COL32(255, 211, 84, 255), 2.f);
        }
        ImGui::Dummy({width, height});
        for (auto& [name, time] : cut.cues)
        {
            ImGui::SliderFloat(name.c_str(), &time, 0.f, total, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
        }
        for (std::size_t i = 0; i < cut.shots.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            auto& shot = cut.shots[i];
            ImGui::Separator();
            ImGui::Text(Tr("Shot %d   |   local X Y Z"), static_cast<int>(i + 1));
            ImGui::DragFloat3(Label("Camera"), shot.eye.data(), .05f);
            ImGui::DragFloat3(Label("Look at"), shot.target.data(), .05f);
            ImGui::DragFloat(Label("Duration"), &shot.duration, .05f, .05f, 600.f, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
            ImGui::DragFloat(Label("Blend"), &shot.blend, .05f, 0.f, shot.duration, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
            if (i > 0 && ImGui::Button(Label("Move up")))
            {
                std::swap(shot, cut.shots[i - 1]);
            }
            if (cut.shots.size() > 1 && ImGui::Button(Label("Remove shot")))
            {
                cut.shots.erase(cut.shots.begin() + i);
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
        if (ImGui::Button(Label("Add shot")))
        {
            cut.shots.emplace_back();
        }
    }

    std::optional<DirectionDocument> mDocument;
    DirectionDesc mDraft;
    std::string mId;
    std::string mMessage;
    int mMaxHp{100};
    bool mAttempted{};
};
}
