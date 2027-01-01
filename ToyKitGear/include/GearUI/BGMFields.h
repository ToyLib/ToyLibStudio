#pragma once

#include "GearUI/Text.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitScene/Audio/SceneAudioDesc.h"
#include <imgui.h>
#include <limits>
#include <vector>

namespace toy::kit::gear {

inline void DrawBGMFields(SceneAudioDesc& bgm, const DefinitionPaths& paths,
                          std::vector<std::string>& tracks, const char* stopHint)
{
    int mode = static_cast<int>(bgm.mode);
    // 保存値の BGMModeNames はそのままに、表示だけ訳す。
    const char* modes[IM_ARRAYSIZE(BGMModeNames)];
    for (int i = 0; i < IM_ARRAYSIZE(BGMModeNames); ++i)
    {
        modes[i] = Tr(BGMModeNames[i]);
    }
    if (ImGui::Combo(Label("Mode##bgm"), &mode, modes, IM_ARRAYSIZE(modes)))
    {
        bgm.mode = static_cast<BGMMode>(mode);
    }
    if (bgm.mode != BGMMode::Play)
    {
        ImGui::TextDisabled("%s", bgm.mode == BGMMode::Stop ? Tr(stopHint) : Tr("Keep the previous music and volume."));
        return;
    }

    if (ImGui::BeginCombo(Label("Music"), bgm.file.empty() ? Tr("Select Ogg Vorbis...") : bgm.file.c_str()))
    {
        if (ImGui::IsWindowAppearing())
        {
            tracks = paths.Files(DefinitionPaths::BGM, {".ogg"});
        }
        if (tracks.empty())
        {
            ImGui::TextDisabled("%s", Tr("No .ogg files in the BGM folder"));
        }
        for (const auto& file : tracks)
        {
            if (ImGui::Selectable(file.c_str(), bgm.file == file))
            {
                bgm.file = file;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SliderFloat(Label("Volume##bgm"), &bgm.volume, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat(Label("Fade In (sec)"), &bgm.fadeInSec, .1f, 0, std::numeric_limits<float>::max(), "%.1f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("%s", Tr("Seconds from the start of the track until it reaches the set volume."));
    if (bgm.file.empty())
    {
        ImGui::TextDisabled("%s", Tr("Select music before saving."));
    }
}

} // namespace toy::kit::gear
