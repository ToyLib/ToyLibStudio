#include "Engine/Core/Application.h"
#include "KitCore/DefinitionPaths.h"
#include "KitParticle/ParticleJson.h"
#include "GearEditor/Environment/ParticleEditor.h"
#include <imgui.h>
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {
//=============================================================================
// パーティクルの配置編集
//  共有定義を参照する配置の一覧を編集する。環境に追加した粒子はカメラ追従を既定とする。
//  設定を変更したときに加え、再生をやり直す操作でも true を返す。
//=============================================================================
bool EditParticles(Application& app, std::vector<ParticleRef>& refs, bool environment)
{
    if (!ImGui::CollapsingHeader(Label("Particles")))
    {
        return false;
    }
    bool changed = false;
    ImGui::PushID("Particles");
    auto choices = [&](std::string& type) {
        auto ids = ListParticleIds(DefinitionPaths(*app.GetAssetManager()));
        if (ids.empty())
        {
            ImGui::TextDisabled("%s", Tr("No particle definitions found"));
        }
        for (const auto& id : ids)
        {
            if (ImGui::Selectable(id.c_str(), type == id))
            {
                type = id;
                changed = true;
            }
        }
    };
    for (int i = 0; i < int(refs.size()); ++i)
    {
        ImGui::PushID(i);
        auto& r = refs[i];
        if (ImGui::BeginCombo(Label("Effect"),r.type.c_str()))
        {
            choices(r.type);
            ImGui::EndCombo();
        }
        changed |= ImGui::DragFloat3(Label("Offset"),&r.offset.x,.05f);
        changed |= ImGui::Checkbox(Label("Use particle light"), &r.useLight);
        changed |= ImGui::DragFloat(Label("Scale"),&r.scale,.01f,.01f,100,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        if (environment)
        {
            changed |= ImGui::Checkbox(Label("Follow camera"),&r.followCamera);
            ImGui::SetItemTooltip("%s", Tr("Moves the effect's origin with the camera."));
        }
        if (toy::kit::gear::editor::DangerButton(Label("Remove"), {}, true))
        {
            refs.erase(refs.begin()+i);
            changed = true;
            ImGui::PopID();
            break;
        }
        ImGui::SetItemTooltip("%s", Tr("Removes this placement. The particle definition remains."));
        ImGui::Separator();
        ImGui::PopID();
    }
    if (ImGui::Button(Label("+ Particle")))
    {
        ImGui::OpenPopup(Label("Add"));
    }
    ImGui::SetItemTooltip("%s", Tr("Choose a registered particle to add."));
    if (ImGui::BeginPopup(Label("Add")))
    {
        std::string type;
        choices(type);
        if (!type.empty())
        {
            refs.push_back({type, Vector3::Zero, 1, environment});
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    changed |= ImGui::Button(Label("Replay"));
    ImGui::SetItemTooltip("%s", Tr("Replays the particle with the current settings."));
    ImGui::PopID();
    return changed;
}
}
