#include "KitScene/Audio/SceneAudioDocument.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitCore/Project/ProjectPaths.h"
#include "AudioPanel.h"
#include "Common/SceneFileControls.h"
#include "Engine/Core/Application.h"
#include "Audio/AudioSystem.h"
#include "Asset/AssetManager.h"
#include "GearUI/BGMFields.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

void AudioPanel::Revert(Application& app)
{
    app.GetAudioSystem()->StopMusic(toy::MusicLayer::Preview);
    mPreviewFailed = false;
    bgm = mScene.GetAudio().Settings();
    mStatus = Tr("Restored last saved settings");
}

void AudioPanel::Draw(Application& app, SceneFileControls& files)
{
    const bool hasPath = !mScene.Editing().Audio().Path().empty();
    const auto action = SceneFileBar{Dirty(), hasPath, hasPath}.Draw();
    if (action == SceneFileBar::Action::Save)
    {
        const bool saved = mScene.Editing().SaveAudio(bgm);
        if (saved)
        {
            mPreviewFailed = false;
        }
        mStatus = saved ? Tr("Saved") : Tr("Save failed. Check file and values.");
    }
    files.SaveAs(action, toy::kit::DefinitionPaths::SceneFile::Audio, mStatus, [&](const std::string& path) {
        return mScene.Editing().SaveAudioAs(path, bgm);
    });
    if (action == SceneFileBar::Action::Reload)
    {
        if (mScene.ReloadDefinitions(toy::kit::SceneReloadScope::Audio))
        {
            bgm = mScene.GetAudio().Settings();
            mPreviewFailed = false;
            mStatus = Tr("Reloaded");
        }
        else
        {
            mStatus = Tr("Reload failed. Check Audio.json.");
        }
    }
    if (action == SceneFileBar::Action::Revert)
    {
        Revert(app);
    }
    SceneFileBar::Status(mScene.Editing().Audio().Path(), Dirty(), mStatus);
    ImGui::BeginChild("AudioTab");
    ImGui::SeparatorText("BGM");
    DrawBGM(app);
    ImGui::EndChild();
}

void AudioPanel::DrawBGM(Application& app)
{
    auto& audioSystem = *app.GetAudioSystem();
    const auto before = bgm;
    DrawBGMFields(bgm, mScene.Paths(), mTracks, "Stop music on entry.");
    if (before.mode != bgm.mode || before.file != bgm.file)
    {
        audioSystem.StopMusic(toy::MusicLayer::Preview);
        mPreviewFailed = false;
    }
    if (bgm.mode != BGMMode::Play)
    {
        return;
    }
    if (before.volume != bgm.volume)
    {
        audioSystem.SetLayerVolume(MusicLayer::Preview, bgm.volume);
    }
    ImGui::BeginDisabled(!bgm.Valid());
    if (ImGui::Button(Label("Preview##bgm")))
    {
        mPreviewFailed = !SceneAudio::Play(audioSystem, MusicLayer::Preview, bgm);
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("%s", Tr("Plays the selected track. Save Audio to apply it to the scene."));
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!audioSystem.IsPlaying(toy::MusicLayer::Preview));
    if (ImGui::Button(Label("Stop##bgm")))
    {
        audioSystem.StopMusic(toy::MusicLayer::Preview);
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("%s", Tr("Ends the preview and returns to the original BGM."));
    }
    if (!bgm.file.empty())
    {
        ImGui::TextDisabled("%s", audioSystem.IsPlaying(toy::MusicLayer::Preview) ? Tr("Previewing. Stop to resume.") : Tr("Save to apply. Fade in on track start."));
    }
    if (mPreviewFailed)
    {
        ImGui::TextWrapped("%s", Tr("Cannot preview. Check the Ogg file and audio device."));
    }
}

} // namespace toy::kit::gear
