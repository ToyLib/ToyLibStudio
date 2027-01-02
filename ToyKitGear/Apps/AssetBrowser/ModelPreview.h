#pragma once

#include "CharacterDesigner/Project.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include "ToyLib.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <array>

namespace game_entry::AssetBrowser
{
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

class ModelPreview
{
public:
    bool Active() const { return mActive; }

    void Initialize(toy::Actor& actor)
    {
        mMesh = actor.CreateComponent<toy::MeshComponent>();
        mSkin = actor.CreateComponent<toy::SkeletalMeshComponent>();
        for (auto* part : std::array<toy::MeshComponent*, 2>{mMesh, mSkin})
        {
            part->SetVisible(false);
            part->SetEnableShadow(false);
            part->SetToonRender(false);
        }
    }

    void Stop()
    {
        mMesh->SetVisible(false);
        mSkin->SetVisible(false);
        if (auto* player = mSkin->Animation())
        {
            player->Pause();
        }
        mClipNames.clear();
        mActive = false;
    }

    void Release()
    {
        mMesh->SetMesh(nullptr);
        mSkin->SetMesh(nullptr);
    }

    void Show(const std::shared_ptr<toy::Mesh>& asset)
    {
        if (!asset || asset->GetVertexArray().empty())
        {
            throw std::runtime_error(Tr("Cannot load model."));
        }
        const auto& parts = asset->SkinParts();
        auto bounds = parts.empty() ? toy::BoundingVolumeComponent::MeshBounds(asset->GetVertexArray())
                                    : parts.front().bindBounds;
        for (const auto& part : parts)
        {
            const auto& b = part.bindBounds;
            bounds.min.Set(std::min(bounds.min.x,b.min.x),std::min(bounds.min.y,b.min.y),std::min(bounds.min.z,b.min.z));
            bounds.max.Set(std::max(bounds.max.x,b.max.x),std::max(bounds.max.y,b.max.y),std::max(bounds.max.z,b.max.z));
        }
        mCenter = (bounds.min + bounds.max) * .5f;
        mDistance = std::max(.1f,(bounds.max-bounds.min).Length()*1.5f);
        mPitch = .22f;
        mYaw = .45f;
        // SkinParts には顔や装備などの固定パーツも含まれる。
        if (parts.empty())
        {
            mMesh->SetMesh(asset);
            mMesh->SetVisible(true);
        }
        else
        {
            mSkin->SetMesh(asset);
            auto* player = mSkin->Animation();
            for (const auto& clip : asset->GetAnimationClips())
            {
                mClipNames.push_back(clip.mName);
            }
            const int idle = character_designer::FindClip(mClipNames, "Idle");
            if (idle >= 0)
            {
                player->Play(idle);
            }
            player->Update(0.f);
            if (idle < 0)
            {
                player->Pause();
            }
            for (size_t i = 0; i < mClipNames.size(); ++i)
            {
                mClipNames[i] = std::to_string(i + 1) + "  " + (mClipNames[i].empty() ? Tr("Unnamed") : mClipNames[i]);
            }
            mSkin->SetVisible(true);
        }
        mActive = true;
    }

    void Draw(toy::Application& app)
    {
        ImGui::TextDisabled("%s", Tr("Drag to orbit   /   Scroll to zoom"));
        auto orbit = ImGui::GetContentRegionAvail();
        if (!mClipNames.empty())
        {
            orbit.y = std::max(1.f, orbit.y - 2 * ImGui::GetFrameHeightWithSpacing() - 2 * ImGui::GetStyle().WindowPadding.y - 4);
        }
        ImGui::InvisibleButton("Orbit",orbit);
        const auto& io = ImGui::GetIO();
        if (ImGui::IsItemActive())
        {
            mYaw -= io.MouseDelta.x*.01f;
            mPitch = std::clamp(mPitch + io.MouseDelta.y*.01f,-1.5f,1.5f);
        }
        if (ImGui::IsItemHovered())
        {
            mDistance = std::max(.05f,mDistance*std::pow(.86f,io.MouseWheel));
        }
        Vector3 dir(std::sin(mYaw)*std::cos(mPitch),std::sin(mPitch),std::cos(mYaw)*std::cos(mPitch));
        app.GetCameraManager()->SetManualView(Matrix4::CreateLookAt(mCenter+dir*mDistance,mCenter,Vector3::UnitY));
        if (!mClipNames.empty())
        {
            AnimationControls();
        }
    }

private:
    void AnimationControls()
    {
        auto& player = *mSkin->Animation();
        const auto& clips = mSkin->GetMesh()->GetAnimationClips();
        bool loop = player.IsLooping();
        auto select = [&](int index, float seconds, bool paused) {
            if (loop)
            {
                player.Play(index);
            }
            else
            {
                player.PlayOnce(index, -1);
            }
            player.Seek(seconds);
            if (paused)
            {
                player.Pause();
            }
            else
            {
                player.Resume();
            }
        };

        ImGui::BeginChild("Animation", {0,0}, ImGuiChildFlags_Borders);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(Tr("Animation"));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::max(100.f, ImGui::GetContentRegionAvail().x - 245.f));
        if (ImGui::BeginCombo("##clip", mClipNames[player.CurrentClip()].c_str()))
        {
            for (int i = 0; i < int(mClipNames.size()); ++i)
            {
                const bool current = player.CurrentClip() == i;
                if (ImGui::Selectable(mClipNames[i].c_str(), current))
                {
                    select(i, 0.f, false);
                }
                if (current)
                {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        const int index = player.CurrentClip();
        const float duration = clips[index].mDurationSeconds;
        float time = duration * player.GetNormalizedTime();
        ImGui::SameLine();
        if (ImGui::Checkbox(Label("Loop"), &loop))
        {
            select(index, time, player.IsPaused() || player.IsFinished());
        }
        ImGui::SameLine();
        float speed = player.Speed();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##speed", &speed, .25f, 2.f, Tr("Speed  %.2fx"), ImGuiSliderFlags_AlwaysClamp))
        {
            player.SetSpeed(speed);
        }

        ImGui::BeginDisabled(duration <= 0.f);
        const bool playing = !player.IsPaused() && !player.IsFinished();
        if (ImGui::Button(playing ? Label("Pause") : Label("Play"), {80,0}))
        {
            if (playing)
            {
                player.Pause();
            }
            else
            {
                if (time >= duration)
                {
                    player.Seek(0.f);
                }
                player.Resume();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Rewind")))
        {
            player.Pause();
            player.Seek(0.f);
            time = 0.f;
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::max(50.f, ImGui::GetContentRegionAvail().x - 155.f));
        if (ImGui::SliderFloat("##time", &time, 0.f, duration, "", ImGuiSliderFlags_AlwaysClamp))
        {
            player.Pause();
            player.Seek(time);
        }
        ImGui::SameLine();
        ImGui::Text("%.2f / %.2f s", time, duration);
        ImGui::EndDisabled();
        ImGui::EndChild();
    }

    toy::MeshComponent* mMesh{};
    toy::SkeletalMeshComponent* mSkin{};
    Vector3 mCenter{};
    float mDistance{}, mYaw{}, mPitch{};
    std::vector<std::string> mClipNames;
    bool mActive{};
};
}
