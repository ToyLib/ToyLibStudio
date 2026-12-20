#include "../SceneViewerSession.h"

namespace toy::kit::gear {

// 選択中の配置を種類別に編集する。リセット用の初期値と、このフレームの変更検出用の値を分けて保持する。
void SceneViewer::Session::Inspector(float scale)
{
    auto& row = draft.Current();
    auto& data = row.data;
    const auto& group = draft.groups[draft.group];
    const auto before = data;
    ImGui::PushID(static_cast<int>(draft.group));
    ImGui::PushID(static_cast<int>(draft.index));
    ImGui::TextColored({0.40f, 0.86f, 0.80f, 1}, "%s #%zu", data.value("type", group.name).c_str(), draft.index + 1);
    ImGui::SameLine();
    if (ImGui::Button("Reset"))
    {
        data = row.initial;
    }
    ImGui::SetItemTooltip("選択した配置だけを編集開始時または追加時の値に戻します。");
    auto p = row.Position();
    ImGui::SameLine();
    auto ground = p;
    const bool hit = owner->SnapToTerrain(ground);
    const bool defaultOnTop = group.kind == LayoutDraft::Enemy ? SpawnPointDesc{}.onTop : PlacementDesc{}.onTop;
    bool onTop = group.kind != LayoutDraft::Marker && data.value("onTop", defaultOnTop);
    ImGui::BeginDisabled(!hit || onTop);
    if (ImGui::Button("Ground Snap"))
    {
        p.y = ground.y;
        if (group.kind == LayoutDraft::Enemy)
        {
            data["onTop"] = false;
        }
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("%s", onTop ? "Place on top をオフにすると手動で接地できます。" :
            hit ? "現在の X/Z で地面の高さを Y に一度だけ反映します。" : "この位置には接地できる地面がありません。");
    }
    if (group.kind == LayoutDraft::Static && data.value("type", std::string{}).starts_with("Capture/"))
    {
        int output = data.contains("worldSurface") ? (data.at("worldSurface").get<bool>() ? 1 : 2) : 0;
        if (ImGui::Combo("World surface", &output, "Asset default\0Enabled\0Disabled (HUD only)\0"))
        {
            if (output == 0)
            {
                // 未指定ならアセット側の既定値に追従する。明示的な false は HUD 専用を意味する。
                data.erase("worldSurface");
            }
            else
            {
                data["worldSurface"] = output == 1;
            }
        }
        auto id = data.value("captureId", std::string{});
        if (ImGui::InputText("Capture ID", &id))
        {
            if (id.empty())
            {
                data.erase("captureId");
            }
            else
            {
                data["captureId"] = id;
            }
        }
        ImGui::SetItemTooltip("HUD から参照する一意の名前。保存してシーンを再起動すると反映されます。");
        if (owner->IsMountedCapture(data.at("type").get<std::string>()))
        {
            auto selected = data.value("captureTarget", PlacementDesc{}.captureTarget);
            if (ImGui::BeginCombo("Attachment target", selected.c_str()))
            {
                if (ImGui::Selectable("Player", selected == "Player"))
                {
                    data.erase("captureTarget");
                }
                for (const auto& g : draft.groups)
                {
                    for (const auto& candidate : g.rows)
                    {
                        auto name = candidate.data.value("targetId", "");
                        if (!name.empty() && ImGui::Selectable(name.c_str(), name == selected))
                        {
                            data["captureTarget"] = name;
                        }
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SetItemTooltip("Follow Actor / Follow Bone / Look At 用。シーン再起動後に反映。");
        }
    }
    else if (group.kind == LayoutDraft::NPC || group.kind == LayoutDraft::Companion || group.kind == LayoutDraft::Static)
    {
        auto name = data.value("targetId", "");
        if (ImGui::InputText("Target ID", &name))
        {
            if (name.empty())
            {
                data.erase("targetId");
            }
            else
            {
                data["targetId"] = name;
            }
        }
        ImGui::SetItemTooltip("カメラ追従用の一意の名前。Player は予約済みです。");
    }
    if (group.kind == LayoutDraft::Player && owner->LayoutPlayerDefault())
    {
        const auto& fallback = *owner->LayoutPlayerDefault();
        const auto selected = data.value("type", std::string{});
        const auto label = selected.empty() ? "Default: " + fallback : selected;
        ImGui::SetNextItemWidth(240 * scale);
        if (ImGui::BeginCombo("Player character", label.c_str()))
        {
            if (!fallback.empty() && !owner->PlayerIssue(fallback) && ImGui::Selectable(("Default: " + fallback).c_str(), selected.empty()))
            {
                data.erase("type");
            }
            for (const auto& [id, entry] : owner->Players())
            {
                if (const auto* issue = owner->PlayerIssue(id))
                {
                    ImGui::Selectable(id.c_str(), selected == id, ImGuiSelectableFlags_Disabled);
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    {
                        ImGui::SetTooltip("%s", issue);
                    }
                    continue;
                }
                if (ImGui::Selectable(id.c_str(), selected == id))
                {
                    data["type"] = id;
                }
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("%s", entry.name.c_str());
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("再起動後に反映");
    }
    if (group.kind == LayoutDraft::NPC)
    {
        const auto current = data.value("patrolGroup", std::string{});
        ImGui::SetNextItemWidth(170 * scale);
        if (ImGui::BeginCombo("Patrol group", current.empty() ? "(None)" : current.c_str()))
        {
            if (ImGui::Selectable("(None)", current.empty()))
            {
                data.erase("patrolGroup");
                data.erase("patrolSpeed");
            }
            for (const auto& [name, points] : draft.PatrolGroups())
            {
                if (ImGui::Selectable(name.c_str(), name == current))
                {
                    data["patrolGroup"] = name;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("自動生成 NPC 用。マーカーが 2 個以上あるグループを配置順に巡回します。");
        if (data.contains("patrolGroup"))
        {
            float speed = data.value("patrolSpeed", PlacementDesc{}.patrolSpeed);
            ImGui::SetNextItemWidth(100 * scale);
            if (ImGui::InputFloat("Patrol speed", &speed) && speed > 0 && std::isfinite(speed))
            {
                data["patrolSpeed"] = speed;
            }
        }
    }
    if (group.kind == LayoutDraft::Marker)
    {
        auto& id = data.at("id").get_ref<std::string&>();
        ImGui::SetNextItemWidth(200 * scale);
        ImGui::InputText("Marker ID", &id);
        if (id.find_first_not_of(" \t\r\n\f\v") == std::string::npos ||
            std::ranges::any_of(group.rows, [&](const auto& r) { return &r != &row && r.data.at("id") == id; }))
        {
            ImGui::SameLine();
            ImGui::TextColored({1, .5f, .3f, 1}, "Enter a unique ID");
        }
        auto name = data.value("group", std::string{});
        ImGui::SetNextItemWidth(200 * scale);
        if (ImGui::InputText("Group", &name))
        {
            if (name.empty())
            {
                data.erase("group");
            }
            else
            {
                data["group"] = name;
            }
        }
        float wait = data.value("wait", MarkerDesc{}.wait);
        ImGui::SetNextItemWidth(110 * scale);
        if (ImGui::InputFloat("Patrol wait (s)", &wait) && wait >= 0 && std::isfinite(wait))
        {
            if (wait == 0)
            {
                data.erase("wait");
            }
            else
            {
                data["wait"] = wait;
            }
        }
        const auto target = data.contains("route") ? data.at("route").at("to").get<std::string>() : std::string{};
        ImGui::SetNextItemWidth(200 * scale);
        if (ImGui::BeginCombo("Route to", target.empty() ? "(None)" : target.c_str()))
        {
            if (ImGui::Selectable("(None)", target.empty()))
            {
                data.erase("route");
            }
            for (const auto& candidate : group.rows)
            {
                const auto& dest = candidate.data.at("id").get_ref<const std::string&>();
                if (&candidate == &row || dest.empty())
                {
                    continue;
                }
                ImGui::PushID(&candidate);
                if (ImGui::Selectable(dest.c_str(), target == dest))
                {
                    data["route"]["to"] = dest;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (data.contains("route"))
        {
            auto& route = data["route"];
            float period = route.value("period", MarkerRoute{}.period);
            float phase = route.value("phase", MarkerRoute{}.phase);
            ImGui::SetNextItemWidth(110 * scale);
            if (ImGui::InputFloat("Period (s)", &period) && period > 0 && std::isfinite(period))
            {
                route["period"] = period;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90 * scale);
            if (ImGui::InputFloat("Phase (deg)", &phase) && std::isfinite(phase))
            {
                route["phase"] = phase;
            }
        }
    }
    else if (ImGui::Checkbox("Place on top", &onTop))
    {
        if (onTop || group.kind == LayoutDraft::Enemy)
        {
            data["onTop"] = onTop;
        }
        else
        {
            data.erase("onTop");
        }
    }
    if (group.kind != LayoutDraft::Marker)
    {
        ImGui::SetItemTooltip("X/Z にある最も高い地形か Ground の上に配置します。\n床が見つからない場合は手動の Y を使います。");
    }
    const auto manualY = row.Position().y;
    ImGui::SameLine();
    if (onTop)
    {
        if (owner->SnapToTop(p, row.source))
        {
            ImGui::TextDisabled("Manual Y %.2f", manualY);
        }
        else
        {
            ImGui::TextDisabled("No floor - using manual Y");
        }
    }
    else
    {
        ImGui::TextDisabled("Manual Y");
    }
    auto axis = [&](const char* name, float& value) {
        ImGui::PushID(name);
        ImGui::TextUnformatted(name);
        ImGui::SameLine();
        if (ImGui::Button("-"))
        {
            value -= 0.1f;
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(72 * scale);
        ImGui::DragFloat("##axis", &value, 0.1f, 0, 0, "%.2f");
        ImGui::SameLine();
        if (ImGui::Button("+"))
        {
            value += 0.1f;
        }
        ImGui::PopID();
    };
    axis("X", p.x);
    ImGui::SameLine();
    ImGui::BeginDisabled(onTop);
    axis("Y", p.y);
    ImGui::EndDisabled();
    if (onTop)
    {
        p.y = manualY;
    }
    else if (p.y != manualY && group.kind == LayoutDraft::Enemy)
    {
        data["onTop"] = false;
    }
    ImGui::SameLine();
    axis("Z", p.z);
    if (p != row.Position())
    {
        row.Move(p);
    }

    auto number = [&](const char* key, const char* label, float fallback, float speed, float min) {
        float v = data.value(key, fallback);
        ImGui::SetNextItemWidth(116 * scale);
        if (ImGui::DragFloat(label, &v, speed, 0, 0, "%.3f") && std::isfinite(v))
        {
            data[key] = std::round(double(std::max(min, v)) * 1000) / 1000;
        }
    };
    if (group.kind == LayoutDraft::Enemy)
    {
        number("radius", "Radius", SpawnPointDesc{}.radius, 0.1f, 0);
        ImGui::SameLine();
        int count = data.value("maxAlive", SpawnPointDesc{}.maxAlive);
        ImGui::SetNextItemWidth(105 * scale);
        if (ImGui::InputInt("Max alive", &count))
        {
            data["maxAlive"] = std::clamp(count, 1, 1000);
        }
        number("respawnDelaySec", "Respawn (sec)", group.spawner.at("respawnDelaySec").get<float>(), 0.1f, 0);
        ImGui::SameLine();
        if (ImGui::Button("Use group delay"))
        {
            data.erase("respawnDelaySec");
        }
        ImGui::SetItemTooltip("個別の復活時間を解除し、グループの設定を使います。");
    }
    else if (group.kind == LayoutDraft::Marker)
    {
        number("yaw", "Yaw", 0, 0.5f, std::numeric_limits<float>::lowest());
    }
    else
    {
        if (group.kind != LayoutDraft::Particle)
        {
            number("yaw", "Yaw", 0, 0.5f, std::numeric_limits<float>::lowest());
            ImGui::SameLine();
        }
        auto* target = row.source ? owner->FindPreviewTarget(*row.source) : nullptr;
        number("scale", "Scale", target ? target->get().scale : 1.f, 0.001f, 0.001f);
        if (!data.contains("scale") && !target)
        {
            ImGui::TextDisabled("Scale uses the factory default until edited.");
        }
    }
    if (before != data)
    {
        dirty = true;
        Preview(row);
    }
    ImGui::BeginDisabled(overhead);
    ImGui::SetNextItemWidth(150 * scale);
    ImGui::SliderFloat("Orbit", &angle, -180, 180, "%.0f");
    ImGui::SetItemTooltip("選択した配置を中心にプレビューカメラを回します。");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150 * scale);
    ImGui::SliderFloat("Distance", &distance, 3, 100, "%.1f");
    ImGui::SetItemTooltip("プレビューカメラと選択した配置の距離を調整します。");
    ImGui::EndDisabled();
    if (group.kind != LayoutDraft::Player)
    {
        const bool copy = ImGui::Button("Duplicate");
        ImGui::SetItemTooltip("選択した配置の設定をコピーして追加します。");
        ImGui::SameLine();
        const bool remove = ImGui::Button("Delete");
        ImGui::SetItemTooltip("選択した配置を削除します。元のアセットは残ります。");
        if (remove)
        {
            // 下書きから削除する前に、プレビューで移動した実行中の個体を元の姿勢に戻す。
            if (row.source && originals.contains(row.source))
            {
                if (auto* target = owner->FindPreviewTarget(*row.source))
                {
                    target->set(originals.at(row.source));
                }
            }
            draft.Delete();
            dirty = true;
        }
        else if (copy)
        {
            draft.Duplicate();
            dirty = reveal = true;
        }
    }
    ImGui::PopID();
    ImGui::PopID();
}

} // namespace toy::kit::gear
