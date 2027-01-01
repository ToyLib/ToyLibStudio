#pragma once

#include "DirectionPreview.h"
#include "KitScene/Layout/SceneLayoutDesc.h"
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
    static bool CanMoveShotUp(const CutDesc& cut, std::size_t index)
    {
        if (index == 0 || index >= cut.shots.size())
        {
            return false;
        }
        const auto& fixed = cut.rules.fixedBlends;
        const auto isFixed = [&](std::size_t i)
        {
            return std::ranges::find(fixed, i) != fixed.end();
        };
        return isFixed(index) == isFixed(index - 1);
    }

    bool Dirty() const { return mDocument && mDraft != mDocument->Baseline(); }

    void Check(const DefinitionPaths& paths, const std::string& scene, const SceneLayoutDesc& layout,
               std::vector<std::string>& issues) const
    {
        try
        {
            if (mDocument)
            {
                mDocument->ValidateReferences(mDraft, &layout);
            }
            else
            {
                const DirectionDocument document(paths, scene, DirectionDocument::LoadMode::Edit);
                document.ValidateReferences(document.Baseline(), &layout);
            }
        }
        catch (const std::exception& error)
        {
            issues.emplace_back(error.what());
        }
    }

    void Stop(IRenderer& renderer)
    {
        mPlaying = false;
        mShow = false;
        mPreview.Restore(renderer);
    }

    void Draw(const DefinitionPaths& paths, const std::string& scene, const SceneLayoutDesc& layout, IRenderer& renderer)
    {
        const bool reload = ImGui::Button(Label("Reload from disk"));
        if (!mAttempted || reload)
        {
            Stop(renderer);
            mAttempted = true;
            try
            {
                DirectionDocument next(paths, scene, DirectionDocument::LoadMode::Edit);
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
        std::vector<std::string> issues;
        Check(paths, scene, layout, issues);
        ImGui::BeginDisabled(!Dirty());
        if (ImGui::Button(Label("Revert")))
        {
            Stop(renderer);
            mDraft = mDocument->Baseline();
            mMessage.clear();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!issues.empty());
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
        ImGui::EndDisabled();
        for (const auto& issue : issues)
        {
            ImGui::TextWrapped("%s", issue.c_str());
        }
        ImGui::TextWrapped("%s", mMessage.c_str());
        ImGui::TextDisabled(Tr("Scene: %s   |   Changes take effect on scene entry"), scene.c_str());
        if (ImGui::BeginTabBar("DirectionTabs"))
        {
            if (ImGui::BeginTabItem(Label("Cutscenes")))
            {
                AddEntry(mDraft.cuts, CutDesc{.shots = {ShotDesc{}}});
                if (!mDraft.cuts.empty())
                {
                    if (!mDraft.cuts.contains(mCut))
                    {
                        mCut = mDraft.cuts.begin()->first;
                    }
                    if (ImGui::BeginCombo(Label("Cut ID"), mCut.c_str()))
                    {
                        for (const auto& [id, cut] : mDraft.cuts)
                        {
                            if (ImGui::Selectable(id.c_str(), id == mCut))
                            {
                                Stop(renderer);
                                mTime = 0.f;
                                mOffset = Vector3::Zero;
                                mCut = id;
                            }
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::PushID(mCut.c_str());
                    DrawCut(mDraft.cuts.at(mCut), layout, renderer, issues.empty());
                    ImGui::PopID();
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(Label("Boss battles")))
            {
                Stop(renderer);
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
    void DrawCut(CutDesc& cut, const SceneLayoutDesc& layout, IRenderer& renderer, bool valid)
    {
        const float total = std::max(.05f, cut.Duration());
        Vector3 origin{};
        if (!cut.origin.empty())
        {
            ImGui::Text(Tr("Origin: %s"), cut.origin.c_str());
            const auto it = std::ranges::find(layout.staticObjects, cut.origin, &PlacementDesc::targetId);
            if (it != layout.staticObjects.end())
            {
                origin = it->position;
            }
        }
        else
        {
            ImGui::DragFloat3(Label("Preview origin"), &mOffset.x, .1f);
            origin = mOffset;
        }
        if (cut.rules.basePreviewOnly)
        {
            ImGui::TextWrapped("%s", Tr("Camera motion follows game actors or effects. Preview shows base shots only."));
        }
        ImGui::BeginDisabled(!valid);
        ImGui::Checkbox(Label("Camera Preview"), &mShow);
        if (!mShow)
        {
            mPlaying = false;
        }
        ImGui::SameLine();
        if (ImGui::Button(mPlaying ? Label("Pause") : Label("Play")))
        {
            mShow = true;
            mPlaying = !mPlaying;
            if (mTime >= total)
            {
                mTime = 0.f;
            }
        }
        ImGui::EndDisabled();
        if (mPlaying)
        {
            mTime += ImGui::GetIO().DeltaTime;
            mPlaying = mTime < total;
        }
        mTime = std::clamp(mTime, 0.f, total);
        if (ImGui::SliderFloat(Label("Playhead"), &mTime, 0.f, total, "%.2f s", ImGuiSliderFlags_AlwaysClamp))
        {
            mPlaying = false;
        }
        ImGui::Text(Tr("Timeline   %.2f s"), total);
        const auto pos = ImGui::GetCursorScreenPos();
        const float width = std::max(1.f, ImGui::GetContentRegionAvail().x);
        const float height = ImGui::GetFrameHeight();
        auto* draw = ImGui::GetWindowDrawList();
        float at = cut.LeadIn();
        for (std::size_t i = 0; i < cut.shots.size(); ++i)
        {
            const float x = pos.x + width * (at / total);
            at += cut.shots[i].duration;
            const auto color = i % 2 ? IM_COL32(46, 112, 151, 255) : IM_COL32(38, 139, 125, 255);
            const float end = pos.x + width * (at / total);
            draw->AddRectFilled({x, pos.y}, {end, pos.y + height}, color);
            const float blend = std::min(end, x + width * cut.shots[i].blend / total);
            draw->AddRectFilled({x, pos.y + height - 4}, {blend, pos.y + height}, IM_COL32(132, 204, 255, 255));
            if (end - x > ImGui::GetFontSize() * 1.6f)
            {
                draw->AddText({x + 3, pos.y + 2}, IM_COL32_WHITE, std::to_string(i + 1).c_str());
            }
        }
        for (const auto& [name, time] : cut.cues)
        {
            const float x = pos.x + width * std::clamp(time / total, 0.f, 1.f);
            draw->AddLine({x, pos.y}, {x, pos.y + height}, IM_COL32(255, 211, 84, 255), 2.f);
        }
        float bottom = pos.y + height;
        for (const auto& [name, track] : cut.parallel)
        {
            const auto [begin, end] = cut.Interval(name);
            bottom += 2.f;
            if (begin < end && end <= total)
            {
                draw->AddRectFilled({pos.x + width * begin / total, bottom},
                                    {pos.x + width * end / total, bottom + height}, IM_COL32(137, 88, 177, 255));
            }
            draw->AddText({pos.x + 3, bottom + 2}, IM_COL32_WHITE, name.c_str());
            bottom += height;
        }
        ImGui::InvisibleButton("##timeline", {width, bottom - pos.y});
        const float hover = total * std::clamp((ImGui::GetIO().MousePos.x - pos.x) / width, 0.f, 1.f);
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("%.2f s", hover);
            for (const auto& [name, time] : cut.cues)
            {
                if (std::abs(time - hover) * width <= 5.f * total)
                {
                    ImGui::Text("%s  %.2f s", name.c_str(), time);
                }
            }
            ImGui::EndTooltip();
        }
        if (ImGui::IsItemActive())
        {
            mTime = hover;
            mPlaying = false;
        }
        const float cursor = pos.x + width * mTime / total;
        draw->AddLine({cursor, pos.y}, {cursor, bottom}, IM_COL32_WHITE, 2.f);
        for (const auto& [name, track] : cut.parallel)
        {
            ImGui::TextWrapped("%s  %s → %s  [%s]", name.c_str(), track.begin.c_str(), track.end.c_str(), track.target.c_str());
        }
        if (valid && mShow)
        {
            mPreview.Show(renderer, cut, origin, mTime, &layout);
        }
        else
        {
            Stop(renderer);
        }
        for (std::size_t i = 0; i < cut.captionLines.size(); ++i)
        {
            const auto& label = i ? cut.rules.captions.at(i - 1) : std::string("@0");
            ImGui::PushID("CaptionLines");
            ImGui::InputText(label.c_str(), &cut.captionLines[i]);
            ImGui::PopID();
        }
        for (auto& [name, time] : cut.cues)
        {
            ImGui::SliderFloat(name.c_str(), &time, 0.f, total, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
        }
        float start = cut.LeadIn();
        for (std::size_t i = 0; i < cut.shots.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            auto& shot = cut.shots[i];
            ImGui::Separator();
            ImGui::Text(Tr("Shot %d   |   local X Y Z"), static_cast<int>(i + 1));
            ImGui::SameLine();
            if (ImGui::SmallButton(Label("Go to shot")))
            {
                mTime = start + shot.blend;
                mPlaying = false;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%.2f – %.2f s", start, start + shot.duration);
            start += shot.duration;
            if (shot.tracking)
            {
                auto& track = *shot.tracking;
                ImGui::InputText(Label("Tracking subject"), &track.subject);
                ImGui::InputText(Label("Destination marker"), &track.destination);
                ImGui::DragFloat(Label("Lead Z"), &track.leadZ, .01f);
                ImGui::DragFloat(Label("Bob height"), &track.bobHeight, .01f);
                ImGui::DragFloat(Label("Angular speed"), &track.angularSpeed, .01f);
                ImGui::Checkbox(Label("Travel eye"), &track.travelEye);
            }
            ImGui::DragFloat3(Label("Camera"), shot.eye.data(), .05f);
            ImGui::DragFloat3(Label("Look at"), shot.target.data(), .05f);
            ImGui::DragFloat(Label("Duration"), &shot.duration, .05f, .05f, 600.f, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
            const auto& fixed = cut.rules.fixedBlends;
            if (std::ranges::find(fixed, i) != fixed.end())
            {
                ImGui::TextDisabled("%s", Tr("Blend controlled by game"));
            }
            else
            {
                ImGui::DragFloat(Label("Blend"), &shot.blend, .05f, 0.f, shot.duration, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
            }
            if (i > 0)
            {
                // 固定補間の境界を越えてショット固有の補間値を失わないようにする。
                ImGui::BeginDisabled(!CanMoveShotUp(cut, i));
                if (ImGui::Button(Label("Move up")))
                {
                    std::swap(shot, cut.shots[i - 1]);
                }
                ImGui::EndDisabled();
            }
            if (!cut.rules.shotCount && cut.shots.size() > 1 && ImGui::Button(Label("Remove shot")))
            {
                cut.shots.erase(cut.shots.begin() + i);
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
        if (!cut.rules.shotCount && ImGui::Button(Label("Add shot")))
        {
            cut.shots.emplace_back();
        }
    }

    DirectionPreview mPreview;
    Vector3 mOffset{};
    float mTime{};
    bool mShow{};
    bool mPlaying{};
    std::string mCut;
    std::optional<DirectionDocument> mDocument;
    DirectionDesc mDraft;
    std::string mId;
    std::string mMessage;
    int mMaxHp{100};
    bool mAttempted{};
};
}
