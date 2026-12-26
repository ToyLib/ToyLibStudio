#include "KitScene/SceneAudioDocument.h"
#include "KitCore/DefinitionPaths.h"
#include "KitCore/ProjectPaths.h"
#include "AudioPanel.h"
#include "Common/SceneFileControls.h"
#include "Engine/Core/Application.h"
#include "Audio/AudioSystem.h"
#include "Asset/AssetManager.h"
#include <limits>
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
    const bool hasPath = !mScene.AudioDocument().Path().empty();
    const auto action = SceneFileBar{Dirty(), hasPath, hasPath}.Draw();
    if (action == SceneFileBar::Action::Save)
    {
        const bool saved = mScene.SaveAudio(bgm);
        if (saved) mPreviewFailed = false;
        mStatus = saved ? Tr("Saved") : Tr("Save failed. Check file and values.");
    }
    files.SaveAs(action, toy::kit::DefinitionPaths::AudioFile, mStatus, [&](const std::string& path) {
        const auto dest = DefinitionPaths::ResolveMounted(*app.GetAssetManager(), path).string();
        if (dest != mScene.AudioDocument().Path())
        {
            return SceneAudioDocument::SaveAs(dest, bgm);
        }
        return !std::filesystem::exists(dest) && mScene.SaveAudio(bgm);
    });
    if (action == SceneFileBar::Action::Reload)
    {
        if (mScene.ReloadAudio())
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
    SceneFileBar::Status(mScene.AudioDocument().Path(), Dirty(), mStatus);
    ImGui::BeginChild("AudioTab");
    ImGui::SeparatorText("BGM");
    DrawBGM(app);
    ImGui::EndChild();
}

void AudioPanel::DrawBGM(Application& app)
{
    auto& audioSystem = *app.GetAudioSystem();
    int mode = static_cast<int>(bgm.mode);
    // 保存値の BGMModeNames はそのままに、表示だけ訳す。
    const char* modes[IM_ARRAYSIZE(BGMModeNames)];
    for (int i = 0; i < IM_ARRAYSIZE(BGMModeNames); ++i)
    {
        modes[i] = Tr(BGMModeNames[i]);
    }
    if (ImGui::Combo(Label("Mode##bgm"), &mode, modes, IM_ARRAYSIZE(modes)))
    {
        audioSystem.StopMusic(toy::MusicLayer::Preview);
        mPreviewFailed = false;
        bgm.mode = static_cast<BGMMode>(mode);
    }
    if (bgm.mode != BGMMode::Play)
    {
        ImGui::TextDisabled("%s", bgm.mode == BGMMode::Stop ? Tr("Stop music on entry.") : Tr("Keep the previous music and volume."));
        return;
    }

    if (ImGui::BeginCombo(Label("Music"), bgm.file.empty() ? Tr("Select Ogg Vorbis...") : bgm.file.c_str()))
    {
        if (ImGui::IsWindowAppearing())
        {
            const DefinitionPaths paths(*app.GetAssetManager());
            mTracks = paths.Files(DefinitionPaths::BGM, {".ogg"});
        }
        if (mTracks.empty())
        {
            ImGui::TextDisabled("%s", Tr("No .ogg files in the BGM folder"));
        }
        for (const auto& file : mTracks)
        {
            if (ImGui::Selectable(file.c_str(), bgm.file == file))
            {
                audioSystem.StopMusic(toy::MusicLayer::Preview);
                mPreviewFailed = false;
                bgm.file = file;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::SliderFloat(Label("Volume##bgm"), &bgm.volume, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp))
    {
        audioSystem.SetLayerVolume(MusicLayer::Preview, bgm.volume);
    }
    ImGui::DragFloat(Label("Fade In (sec)"), &bgm.fadeInSec, .1f, 0, std::numeric_limits<float>::max(), "%.1f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("%s", Tr("Seconds from the start of the track until it reaches the set volume."));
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
    if (bgm.file.empty())
    {
        ImGui::TextDisabled("%s", Tr("Select music before saving."));
    }
    else
    {
        ImGui::TextDisabled("%s", audioSystem.IsPlaying(toy::MusicLayer::Preview) ? Tr("Previewing. Stop to resume.") : Tr("Save to apply. Fade in on track start."));
    }
    if (mPreviewFailed)
    {
        ImGui::TextWrapped("%s", Tr("Cannot preview. Check the Ogg file and audio device."));
    }
}

} // namespace toy::kit::gear
