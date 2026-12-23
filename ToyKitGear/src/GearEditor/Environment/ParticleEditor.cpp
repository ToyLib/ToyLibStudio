#include "GearEditor/Environment/ParticleEditor.h"
#include <imgui.h>
#include "GearUI/EditorUI.h"

namespace toy::kit::gear {
//=============================================================================
// パーティクルの配置編集
//  共有定義を参照する配置の一覧を編集する。環境に追加した粒子はカメラ追従を既定とする。
//  設定を変更したときに加え、再生をやり直す操作でも true を返す。
//=============================================================================
bool EditParticles(Application& app, std::vector<ParticleRef>& refs, bool environment)
{
    if (!ImGui::CollapsingHeader("Particles"))
    {
        return false;
    }
    bool changed = false;
    ImGui::PushID("Particles");
    auto choices = [&](std::string& type) {
        auto ids = ParticleIds(app);
        if (ids.empty())
        {
            ImGui::TextDisabled("No particle definitions found");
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
        if (ImGui::BeginCombo("Effect",r.type.c_str()))
        {
            choices(r.type);
            ImGui::EndCombo();
        }
        changed |= ImGui::DragFloat3("Offset",&r.offset.x,.05f);
        changed |= ImGui::Checkbox("Use particle light", &r.useLight);
        changed |= ImGui::DragFloat("Scale",&r.scale,.01f,.01f,100,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        if (environment)
        {
            changed |= ImGui::Checkbox("Follow camera",&r.followCamera);
            ImGui::SetItemTooltip("カメラの移動に合わせてエフェクトの発生位置を動かします。");
        }
        if (toy::kit::gear::editor::DangerButton("Remove", {}, true))
        {
            refs.erase(refs.begin()+i);
            changed = true;
            ImGui::PopID();
            break;
        }
        ImGui::SetItemTooltip("この配置を外します。パーティクル定義は残ります。");
        ImGui::Separator();
        ImGui::PopID();
    }
    if (ImGui::Button("+ Particle"))
    {
        ImGui::OpenPopup("Add");
    }
    ImGui::SetItemTooltip("登録済みのパーティクルを選んで追加します。");
    if (ImGui::BeginPopup("Add"))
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
    changed |= ImGui::Button("Replay");
    ImGui::SetItemTooltip("現在の設定でパーティクルを再生し直します。");
    ImGui::PopID();
    return changed;
}
}
