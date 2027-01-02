#include "GearUI/Theme.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "KitWorld/Object/ObjectJson.h"
#include "../SceneViewerSession.h"
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Items;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

// 選択中の配置を種類別に編集する。リセット用の初期値と、このフレームの変更検出用の値を分けて保持する。
void SceneViewer::Session::Inspector(float scale)
{
    auto& row = draft.Current();
    auto* placement = row.Placement();
    const auto& group = draft.groups[draft.group];
    const auto before = row.Snapshot();
    ImGui::PushID(static_cast<int>(draft.group));
    ImGui::PushID(row.editId);
    ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s #%zu", row.Label(group.name).c_str(), draft.index + 1);
    ImGui::SameLine();
    if (ImGui::Button(Label("Revert")))
    {
        row.Revert();
    }
    ImGui::SetItemTooltip("%s", Tr("Reverts only the selected placement to its starting or added values."));
    auto p = row.Position();
    ImGui::SameLine();
    auto ground = p;
    const bool hit = owner->SnapToTerrain(ground);
    bool onTop = row.OnTop();
    ImGui::BeginDisabled(!hit || onTop);
    if (ImGui::Button(Label("Ground Snap")))
    {
        p.y = ground.y;

    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("%s", onTop ? Tr("Turn off Place on top to snap manually.") :
            hit ? Tr("Sets Y to the ground height at the current X/Z, once.") : Tr("There is no ground to snap to here."));
    }
    if (group.kind == LayoutDraft::Static && placement->type.starts_with("Capture/"))
    {
        int output = placement->worldSurface ? (*placement->worldSurface ? 1 : 2) : 0;
        if (ImGui::Combo(Label("World surface"), &output, Items("Asset default\0Enabled\0Disabled (HUD only)\0")))
        {
            if (output == 0)
            {
                // 未指定ならアセット側の既定値に追従する。明示的な false は HUD 専用を意味する。
                placement->worldSurface.reset();
            }
            else
            {
                placement->worldSurface = output == 1;
            }
        }
        ImGui::InputText(Label("Capture ID"), &placement->captureId);
        ImGui::SetItemTooltip("%s", Tr("Unique name referenced by the HUD. Applied after saving and restarting the scene."));
        if (owner->IsMountedCapture(placement->type))
        {
            auto selected = placement->captureTarget;
            if (ImGui::BeginCombo(Label("Attachment target"), selected.c_str()))
            {
                if (ImGui::Selectable(Label("Player"), selected == "Player"))
                {
                    placement->captureTarget = PlacementDesc{}.captureTarget;
                }
                for (const auto& g : draft.groups)
                {
                    for (const auto& candidate : g.rows)
                    {
                        if (!candidate.Placement())
                        {
                            continue;
                        }
                        const auto& name = candidate.Placement()->targetId;
                        if (!name.empty() && ImGui::Selectable(name.c_str(), name == selected))
                        {
                            placement->captureTarget = name;
                        }
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SetItemTooltip("%s", Tr("For Follow Actor / Follow Bone / Look At. Applied after a scene restart."));
        }
    }
    else if (group.kind == LayoutDraft::NPC || group.kind == LayoutDraft::Companion || group.kind == LayoutDraft::Static)
    {
        ImGui::InputText(Label("Target ID"), &placement->targetId);
        ImGui::SetItemTooltip("%s", Tr("Unique ID for interaction and camera following. Player is reserved."));
        if (group.kind == LayoutDraft::Static && placement->type.starts_with("Object/"))
        {
            ImGui::Checkbox(Label("Play sound on spawn"), &placement->playSoundOnSpawn);
            ImGui::SetItemTooltip("%s", Tr("Play the sound assigned to the object. Save and reload the scene to apply."));
        }
    }
    if (group.kind == LayoutDraft::Player && owner->LayoutPlayerDefault())
    {
        const auto& fallback = *owner->LayoutPlayerDefault();
        const auto selected = placement->type;
        const auto label = selected.empty() ? Tr("Default: ") + fallback : selected;
        ImGui::SetNextItemWidth(240 * scale);
        if (ImGui::BeginCombo(Label("Player character"), label.c_str()))
        {
            if (!fallback.empty() && !owner->PlayerIssue(fallback) && ImGui::Selectable((Label("Default: ") + fallback).c_str(), selected.empty()))
            {
                placement->type.clear();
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
                    placement->type = id;
                }
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("%s", entry.name.c_str());
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", Tr("Applied after restart"));
    }
    if (group.kind == LayoutDraft::NPC && draft.desc.staging && draft.desc.staging->Contains(placement->targetId))
    {
        if (ImGui::BeginCombo(Label("Cast character"), placement->type.c_str()))
        {
            auto pick = [&](const auto& entries) {
                for (const auto& [id, entry] : entries)
                {
                    if (ImGui::Selectable(id.c_str(), placement->type == id))
                    {
                        placement->type = id;
                    }
                }
            };
            pick(owner->Players());
            pick(owner->CharacterNames());
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("%s", Tr("Applied after restart"));
    }
    else if (group.kind == LayoutDraft::NPC)
    {
        const auto current = placement->patrolGroup;
        ImGui::SetNextItemWidth(170 * scale);
        if (ImGui::BeginCombo(Label("Patrol group"), current.empty() ? Tr("(None)") : current.c_str()))
        {
            if (ImGui::Selectable(Label("(None)"), current.empty()))
            {
                placement->patrolGroup.clear();
                placement->patrolSpeed = PlacementDesc{}.patrolSpeed;
            }
            for (const auto& [name, points] : draft.PatrolGroups())
            {
                if (ImGui::Selectable(name.c_str(), name == current))
                {
                    placement->patrolGroup = name;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("%s", Tr("For spawned NPCs. They patrol a group of two or more markers in placement order."));
        if (!placement->patrolGroup.empty())
        {
            float speed = placement->patrolSpeed;
            ImGui::SetNextItemWidth(100 * scale);
            if (ImGui::InputFloat(Label("Patrol speed"), &speed) && speed > 0 && std::isfinite(speed))
            {
                placement->patrolSpeed = speed;
            }
        }
    }
    if (group.kind == LayoutDraft::Marker)
    {
        auto& marker = row.MarkerData();
        auto& id = marker.id;
        ImGui::SetNextItemWidth(200 * scale);
        ImGui::InputText(Label("Marker ID"), &id);
        if (id.find_first_not_of(" \t\r\n\f\v") == std::string::npos ||
            std::ranges::any_of(group.rows, [&](const auto& r) { return &r != &row && r.MarkerData().id == id; }))
        {
            ImGui::SameLine();
            ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", Tr("Enter a unique ID"));
        }
        ImGui::SetNextItemWidth(200 * scale);
        ImGui::InputText(Label("Group"), &marker.group);
        float wait = marker.wait;
        ImGui::SetNextItemWidth(110 * scale);
        if (ImGui::InputFloat(Label("Patrol wait (s)"), &wait) && wait >= 0 && std::isfinite(wait))
        {
            marker.wait = wait;
        }
        const auto target = marker.route ? marker.route->to : std::string{};
        ImGui::SetNextItemWidth(200 * scale);
        if (ImGui::BeginCombo(Label("Route to"), target.empty() ? Tr("(None)") : target.c_str()))
        {
            if (ImGui::Selectable(Label("(None)"), target.empty()))
            {
                marker.route.reset();
            }
            for (const auto& candidate : group.rows)
            {
                const auto& dest = candidate.MarkerData().id;
                if (&candidate == &row || dest.empty())
                {
                    continue;
                }
                ImGui::PushID(candidate.editId);
                if (ImGui::Selectable(dest.c_str(), target == dest))
                {
                    if (!marker.route)
                    {
                        marker.route.emplace();
                    }
                    marker.route->to = dest;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (marker.route)
        {
            auto& route = *marker.route;
            float period = route.period;
            float phase = route.phase;
            ImGui::SetNextItemWidth(110 * scale);
            if (ImGui::InputFloat(Label("Period (s)"), &period) && period > 0 && std::isfinite(period))
            {
                route.period = period;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90 * scale);
            if (ImGui::InputFloat(Label("Phase (deg)"), &phase) && std::isfinite(phase))
            {
                route.phase = phase;
            }
        }
    }
    else if (ImGui::Checkbox(Label("Place on top"), &onTop))
    {
        if (placement)
        {
            placement->onTop = onTop;
        }
        else
        {
            row.Point().onTop = onTop;
        }
    }
    if (group.kind != LayoutDraft::Marker)
    {
        ImGui::SetItemTooltip("%s", Tr("Places it on the highest terrain or ground at X/Z.\nThe manual Y is used if there is no floor."));
    }
    const auto manualY = row.Position().y;
    ImGui::SameLine();
    if (onTop)
    {
        if (owner->SnapToTop(p, row.source))
        {
            ImGui::TextDisabled(Tr("Manual Y %.2f"), manualY);
        }
        else
        {
            ImGui::TextDisabled("%s", Tr("No floor - using manual Y"));
        }
    }
    else
    {
        ImGui::TextDisabled("%s", Tr("Manual Y"));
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

    ImGui::SameLine();
    axis("Z", p.z);
    if (p != row.Position())
    {
        row.Move(p);
    }

    auto number = [&](const char* label, float& value, float speed, float min) {
        float v = value;
        ImGui::SetNextItemWidth(116 * scale);
        if (ImGui::DragFloat(label, &v, speed, 0, 0, "%.3f") && std::isfinite(v))
        {
            value = std::max(min, v);
            return true;
        }
        return false;
    };
    if (group.kind == LayoutDraft::Enemy)
    {
        auto& point = row.Point();
        ImGui::InputText(Label("Spawner ID"), &draft.desc.spawners.at(group.spawnerIndex).id);
        auto& spawn = draft.desc.spawners.at(group.spawnerIndex);
        auto& delay = spawn.respawnDelaySec;
        ImGui::Text(Tr("Candidate locations: %zu"), spawn.points.size());
        int sample = static_cast<int>(spawn.sampleCount.value_or(0));
        if (ImGui::InputInt(Label("Spawn count (0 = auto)"), &sample))
        {
            spawn.sampleCount = sample > 0 ? std::optional<size_t>(sample) : std::nullopt;
        }
        if (ImGui::TreeNode(Label("Drop settings and roll preview")))
        {
            auto& pools = draft.desc.dropPools;
            if (ImGui::Button(Label("Add definition")))
            {
                pools.emplace_back();
            }
            for (size_t i = 0; i < pools.size(); ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                auto& pool = pools[i];
                ImGui::Separator();
                ImGui::InputText(Label("Drop ID"), &pool.id);
                if (ImGui::BeginCombo(Label("Collectible"), pool.object.c_str()))
                {
                    const DefinitionFiles objects(paths, DefinitionPaths::Objects);
                    for (const auto& [key, file] : objects.Entries())
                    {
                        try
                        {
                            const auto object = ReadProjectObject(paths, paths.JsonSource(DefinitionPaths::Objects, objects.Require(key)));
                            if (object.interaction && object.interaction->IsCollect() && ImGui::Selectable(key.c_str()))
                            {
                                pool.object = "Object/" + key;
                            }
                        }
                        catch (const std::exception& error)
                        {
                            ImGui::TextWrapped("%s", error.what());
                        }
                    }
                    ImGui::EndCombo();
                }
                int amount = static_cast<int>(pool.count);
                if (ImGui::InputInt(Label("Carrier count"), &amount))
                {
                    pool.count = std::max(1, amount);
                }
                size_t candidates{}, selected{};
                for (const auto& enemy : draft.desc.spawners)
                {
                    bool included = std::ranges::find(pool.groups, enemy.id) != pool.groups.end();
                    if (ImGui::Checkbox(enemy.id.c_str(), &included))
                    {
                        std::erase(pool.groups, enemy.id);
                        if (included)
                        {
                            pool.groups.push_back(enemy.id);
                        }
                    }
                    if (included)
                    {
                        candidates += enemy.points.size();
                        selected += enemy.sampleCount.value_or(0);
                    }
                }
                ImGui::Text(Tr("Candidates %zu → Spawned %zu → Carriers %zu"), candidates, selected, pool.count);
                const bool remove = ImGui::Button(Label("Delete definition"));
                ImGui::PopID();
                if (remove)
                {
                    pools.erase(pools.begin() + i);
                    break;
                }
            }
            const auto seedId = ImGui::GetID("dropSeed");
            int seed = ImGui::GetStateStorage()->GetInt(seedId, 1);
            ImGui::InputInt(Label("Seed"), &seed);
            if (ImGui::Button(Label("Reroll")))
            {
                seed = static_cast<int>(static_cast<unsigned>(seed) + 1);
            }
            ImGui::GetStateStorage()->SetInt(seedId, seed);
            try
            {
                const auto plan = PlanSpawns(draft.desc.spawners, pools, seed);
                for (size_t g = 0; g < draft.desc.spawners.size(); ++g)
                {
                    const auto& enemy = draft.desc.spawners[g];
                    if (!enemy.sampleCount)
                    {
                        continue;
                    }
                    for (size_t j = 0; j < enemy.points.size(); ++j)
                    {
                        auto slot = std::ranges::find_if(plan, [&](const auto& s) { return s.group == g && s.point == j; });
                        const auto& pos = enemy.points[j].position;
                        ImGui::Text("%s #%zu (%.1f, %.1f) %s", enemy.id.c_str(), j + 1, pos.x, pos.z,
                                    slot == plan.end() ? Tr("Excluded") : slot->pool.empty() ? Tr("Spawned") : slot->pool.c_str());
                    }
                }
            }
            catch (const std::exception& error)
            {
                ImGui::TextWrapped("%s", error.what());
            }
            ImGui::TreePop();
        }
        number(Label("Group respawn (sec)"), delay, .1f, 0);
        number(Label("Radius"), point.radius, .1f, 0);
        ImGui::SameLine();
        int count = static_cast<int>(point.maxAlive);
        ImGui::SetNextItemWidth(105 * scale);
        if (ImGui::InputInt(Label("Max alive"), &count))
        {
            point.maxAlive = std::clamp(count, 1, 1000);
        }
        float seconds = point.respawnDelaySec.value_or(delay);
        if (number(Label("Respawn (sec)"), seconds, .1f, 0))
        {
            point.respawnDelaySec = seconds;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Use group delay")))
        {
            point.respawnDelaySec.reset();
        }
        ImGui::SetItemTooltip("%s", Tr("Clears the individual respawn time and uses the group's."));
    }
    else if (group.kind == LayoutDraft::Marker)
    {
        number(Label("Yaw"), row.MarkerData().yaw, .5f, std::numeric_limits<float>::lowest());
    }
    else
    {
        EditLayoutRotation(placement->rotation);
        auto* target = row.source ? owner->FindPreviewTarget(*row.source) : nullptr;
        float value = placement->scale.value_or(target ? target->get().scale : 1.f);
        if (number(Label("Scale"), value, .001f, .001f))
        {
            placement->scale = value;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Default scale")))
        {
            placement->scale.reset();
        }
        if (!placement->scale && !target)
        {
            ImGui::TextDisabled("%s", Tr("Scale uses the factory default until edited."));
        }
    }
    if (before != row.Snapshot())
    {
        preview.Apply(row);
    }
    ImGui::BeginDisabled(overhead);
    ImGui::SetNextItemWidth(150 * scale);
    ImGui::SliderFloat(Label("Orbit"), &angle, -180, 180, "%.0f");
    ImGui::SetItemTooltip("%s", Tr("Orbits the preview camera around the selected placement."));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150 * scale);
    ImGui::SliderFloat(Label("Distance"), &distance, 3, 100, "%.1f");
    ImGui::SetItemTooltip("%s", Tr("Adjusts the camera distance to the selected placement."));
    ImGui::EndDisabled();
    if (group.kind != LayoutDraft::Player)
    {
        const bool copy = ImGui::Button(Label("Duplicate"));
        ImGui::SetItemTooltip("%s", Tr("Adds a copy of the selected placement."));
        ImGui::SameLine();
        const bool remove = toy::kit::gear::editor::DangerButton(Label("Delete"));
        ImGui::SetItemTooltip("%s", Tr("Deletes the selected placement. The source asset remains."));
        const bool separate = group.kind == LayoutDraft::Enemy && ImGui::Button(Label("Duplicate as new spawner"));
        if (separate)
        {
            draft.DuplicateSpawner();
            reveal = true;
        }
        else if (remove)
        {
            // 下書きから削除する前に、プレビューで移動した実行中の個体を元の姿勢に戻す。
            preview.Restore(row.source);
            draft.Delete();
        }
        else if (copy)
        {
            draft.Duplicate();
            reveal = true;
        }
    }
    ImGui::PopID();
    ImGui::PopID();
}

} // namespace toy::kit::gear
