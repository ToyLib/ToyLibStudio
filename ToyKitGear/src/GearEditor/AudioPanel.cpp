#include "KitCore/ProjectPaths.h"
#include "AudioPanel.h"
#include "Common/SceneFileControls.h"
#include "Engine/Core/Application.h"
#include "Audio/AudioSystem.h"
#include "Asset/AssetManager.h"
#include <limits>

namespace toy::kit::gear {

void AudioPanel::Revert(Application& app)
{
    app.GetAudioSystem()->StopMusic(toy::MusicLayer::Preview);
    mPreviewFailed = false;
    bgm = mAudio.Settings();
    mStatus = "Restored last saved settings";
}

void AudioPanel::Draw(Application& app, SceneFileControls& files)
{
    ImGui::TextWrapped("%s", mAudio.Path().empty() ? "Current scene (unsaved)" : mAudio.Path().c_str());
    ImGui::SeparatorText("BGM");
    DrawBGM(app);
    ImGui::Separator();
    const bool hasPath = !mAudio.Path().empty();
    if (hasPath && editor::FileButton("Save", editor::Action::FirstSave))
    {
        const bool saved = mAudio.Save(bgm);
        if (saved) mPreviewFailed = false;
        mStatus = saved ? "Saved" : "Save failed. Check file and values.";
    }
    files.SaveAs("Audio.json", mStatus, [&](const std::string& path) {
        const auto dest = app.GetAssetManager()->ResolveLogicalPath(path).string();
        if (dest != mAudio.Path())
        {
            return SceneAudio::SaveAs(dest, bgm);
        }
        return !std::filesystem::exists(dest) && mAudio.Save(bgm);
    }, hasPath ? editor::Action::Next : editor::Action::First);
    if (hasPath && editor::FileButton("Reload"))
    {
        if (mAudio.Reload())
        {
            bgm = mAudio.Settings();
            mPreviewFailed = false;
            mStatus = "Reloaded";
        }
        else
        {
            mStatus = "Reload failed. Check Audio.json.";
        }
    }
    if (editor::FileButton("Revert"))
    {
        Revert(app);
    }
    ImGui::TextWrapped("%s", mStatus.c_str());
}

void AudioPanel::DrawBGM(Application& app)
{
    auto& audioSystem = *app.GetAudioSystem();
    int mode = static_cast<int>(bgm.mode);
    if (ImGui::Combo("Mode##bgm", &mode, BGMModeNames, IM_ARRAYSIZE(BGMModeNames)))
    {
        audioSystem.StopMusic(toy::MusicLayer::Preview);
        mPreviewFailed = false;
        bgm.mode = static_cast<BGMMode>(mode);
    }
    if (bgm.mode != BGMMode::Play)
    {
        ImGui::TextDisabled(bgm.mode == BGMMode::Stop ? "Stop music on entry." : "Keep the previous music and volume.");
        return;
    }

    if (ImGui::BeginCombo("Music", bgm.file.empty() ? "Select Ogg Vorbis..." : bgm.file.c_str()))
    {
        if (ImGui::IsWindowAppearing())
        {
            const StudioPaths paths(ProjectPaths::Base(*app.GetAssetManager()).string());
            mTracks = paths.Files(StudioPaths::BGM, {".ogg"});
        }
        if (mTracks.empty())
        {
            ImGui::TextDisabled("No .ogg files in the BGM folder");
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
    if (ImGui::SliderFloat("Volume##bgm", &bgm.volume, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp))
    {
        audioSystem.SetLayerVolume(MusicLayer::Preview, bgm.volume);
    }
    ImGui::DragFloat("Fade In (sec)", &bgm.fadeInSec, .1f, 0, std::numeric_limits<float>::max(), "%.1f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("曲の再生開始から設定音量に達するまでの秒数です。");
    ImGui::BeginDisabled(!bgm.Valid());
    if (ImGui::Button("Preview##bgm"))
    {
        mPreviewFailed = !bgm.Play(audioSystem, MusicLayer::Preview);
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("曲を選択して試聴します。シーンに反映するには Audio を保存します。");
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!audioSystem.IsPlaying(toy::MusicLayer::Preview));
    if (ImGui::Button("Stop##bgm"))
    {
        audioSystem.StopMusic(toy::MusicLayer::Preview);
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("試聴を終了し、元の BGM に戻します。");
    }
    if (bgm.file.empty())
    {
        ImGui::TextDisabled("Select music before saving.");
    }
    else
    {
        ImGui::TextDisabled(audioSystem.IsPlaying(toy::MusicLayer::Preview) ? "Previewing. Stop to resume." : "Save to apply. Fade in on track start.");
    }
    if (mPreviewFailed)
    {
        ImGui::TextWrapped("Cannot preview. Check the Ogg file and audio device.");
    }
}

} // namespace toy::kit::gear
