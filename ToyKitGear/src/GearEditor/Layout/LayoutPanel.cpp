#include "KitCore/ProjectPaths.h"
#include "../SceneViewerSession.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

namespace {
// 比例フォントでも座標が揃うように、一覧の右側の列を右寄せで置く。
void AlignColumn(int axis, const char* value)
{
    const float unit = std::min(ImGui::GetFontSize(), ImGui::GetWindowWidth() / 23);
    ImGui::SameLine();
    ImGui::SetCursorPosX(unit * (13.0f + 4.5f * axis) - ImGui::CalcTextSize(value).x);
    ImGui::TextUnformatted(value);
}
} // namespace

void SceneViewer::Session::AddMenu(const char* title, LayoutDraft::Kind kind, const auto& registry)
{
    ImGui::BeginDisabled(registry.empty());
    if (ImGui::Button(title))
    {
        if (kind == LayoutDraft::Static || kind == LayoutDraft::Particle)
        {
            owner->RefreshStudioObjects();
        }
        ImGui::OpenPopup(title);
    }
    if (registry.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip(Tr("No %s registered for this scene."),
            kind == LayoutDraft::Particle ? Tr("particles") : kind == LayoutDraft::Static ? Tr("static objects") : kind == LayoutDraft::NPC ? Tr("NPCs") :
            kind == LayoutDraft::Companion ? Tr("companions") : kind == LayoutDraft::Player ? Tr("players") : Tr("enemy types"));
    }
    if (ImGui::BeginPopup(title))
    {
        if (kind == LayoutDraft::Static && !owner->CapturePresets().empty() && ImGui::BeginMenu("SceneCapture"))
        {
            for (const auto& [id, data] : owner->CapturePresets())
            {
                if (ImGui::MenuItem(id.c_str()))
                {
                    draft.Add(kind, "Capture/" + id);
                    reveal = true;
                }
            }
            ImGui::EndMenu();
        }
        for (const auto& [type, factory] : registry)
        {
            if (kind == LayoutDraft::Static && type.starts_with("Capture/") &&
                owner->CapturePresets().contains(type.substr(8)))
            {
                continue;
            }
            if (kind == LayoutDraft::Player)
            {
                if (const auto* issue = owner->PlayerIssue(type))
                {
                    ImGui::MenuItem(type.c_str(), nullptr, false, false);
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    {
                        ImGui::SetTooltip("%s", issue);
                    }
                    continue;
                }
            }
            const bool add = ImGui::MenuItem(type.c_str());
            if (kind != LayoutDraft::Static && kind != LayoutDraft::Particle && ImGui::IsItemHovered())
            {
                const auto& names = owner->CharacterNames();
                if (auto it = names.find(type); it != names.end())
                {
                    ImGui::SetTooltip("%s", it->second.c_str());
                }
            }
            if (!add)
            {
                continue;
            }
            draft.Add(kind, type);
            reveal = true;
        }
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
}

void SceneViewer::Session::Rows()
{
    for (size_t i = 0; i < draft.groups.size(); ++i)
    {
        const auto& g = draft.groups[i];
        ImGui::PushID(static_cast<int>(i));
        const auto id = g.kind == LayoutDraft::Enemy ? draft.desc.spawners.at(g.spawnerIndex).id : std::string{};
        const auto title = (g.kind == LayoutDraft::Enemy ? Tr("Spawn / ") + g.name + (id.empty() ? "" : " / " + id)
                                                        : std::string(Tr(g.name.c_str()))) +
                           " (" + std::to_string(g.rows.size()) + ")###group";
        if (reveal && draft.group == i && g.kind != LayoutDraft::Player)
        {
            ImGui::SetNextItemOpen(true);
        }
        if (g.kind == LayoutDraft::Player || ImGui::CollapsingHeader(title.c_str(),
                g.kind == LayoutDraft::Static ? 0 : ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (size_t j = 0; j < g.rows.size(); ++j)
            {
                const auto& r = g.rows[j];
                const auto pos = PlacementPosition(r);
                const auto type = r.Label(g.name);
                const bool missing = (g.kind == LayoutDraft::Player && owner->LayoutPlayerDefault() &&
                                      owner->PlayerIssue(r.Label(*owner->LayoutPlayerDefault()))) ||
                                     (g.kind == LayoutDraft::Particle && !owner->Particles().contains(type)) ||
                                     (g.kind == LayoutDraft::Static && !owner->StaticObjects().contains(type)) ||
                                     (g.kind == LayoutDraft::Companion && !owner->Companions().contains(type)) ||
                                     (g.kind == LayoutDraft::NPC && !owner->NPCs().contains(type)) ||
                                     (g.kind == LayoutDraft::Enemy && !owner->Enemies().contains(g.name));
                char text[192];
                std::snprintf(text, sizeof(text), "%c %02zu  %s###row",
                    missing ? '!' : !r.source ? '+' : r.Changed() ? '*' : ' ', j + 1, type.c_str());
                ImGui::PushID(r.editId);
                const bool active = draft.selected && draft.group == i && draft.index == j;
                if (missing)
                {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.65f, 0.3f, 1));
                }
                if (ImGui::Selectable(text, active))
                {
                    draft.group = i;
                    draft.index = j;
                    draft.selected = true;
                }
                if (missing)
                {
                    ImGui::PopStyleColor();
                    if (ImGui::IsItemHovered())
                    {
                        ImGui::SetTooltip(Tr("Missing definition in %s for %s. Placement will be kept."),
                                          g.name.c_str(), type.c_str());
                    }
                }
                const float values[] = {pos.x, pos.y, pos.z};
                for (int axis = 0; axis < 3; ++axis)
                {
                    char value[32];
                    std::snprintf(value, sizeof(value), "%.2f", values[axis]);
                    AlignColumn(axis, value);
                }
                if (active && reveal)
                {
                    ImGui::SetScrollHereY(0.5f);
                }
                ImGui::PopID();
            }
        }
        ImGui::PopID();
    }
    reveal = false;
}

// 配置を種類ごとに一覧し、編集対象の選択をシーン上のマーカーと共有する。
void SceneViewer::Session::Placements(Application& app, float scale)
{
    if (ImGui::Checkbox(Label("Top View"), &overhead))
    {
        fit = true;
    }
    ImGui::SetItemTooltip("%s", Tr("Views the layout from above. Left click selects, left drag moves. Right drag pans, wheel zooms."));
    if (overhead)
    {
        ImGui::SameLine();
        if (ImGui::Button(Label("Fit All")))
        {
            fit = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!draft.selected);
        if (ImGui::Button(Label("Center Selected")) && draft.selected)
        {
            overview.center = draft.Current().Position();
            fit = false;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(105 * scale);
        ImGui::SliderFloat(Label("Zoom"), &overview.zoom, .25f, 10.f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
        const auto width = ImGui::GetIO().DisplaySize.x;
        float shift = 0;
        if (!ImGuiSystem::Get(app)->HasEditorWindow() && width > 0)
        {
            const auto left = ImGui::GetWindowPos().x;
            const auto right = left + ImGui::GetWindowWidth();
            shift = std::clamp(left > width - right ? 1 - left / width : -right / width, -.75f, .75f);
        }
        if (panelShift != shift)
        {
            fit = true;
        }
        panelShift = shift;
    }
    AddMenu(Label("+ Static"), LayoutDraft::Static, owner->StaticObjects());
    ImGui::SameLine();
    AddMenu(Label("+ NPC"), LayoutDraft::NPC, owner->NPCs());
    ImGui::SameLine();
    AddMenu(Label("+ Spawn"), LayoutDraft::Enemy, owner->Enemies());
    ImGui::SameLine();
    if (ImGui::Button(Label("+ Marker")))
    {
        draft.Add(LayoutDraft::Marker, {});
        reveal = true;
    }
    ImGui::SetItemTooltip("%s", Tr("Adds a point at the selected placement, or at the origin."));
    AddMenu(Label("+ Companion"), LayoutDraft::Companion, owner->Companions());
    ImGui::SameLine();
    AddMenu(Label("+ Particle"), LayoutDraft::Particle, owner->Particles());
    if (paths.Enabled() || !owner->CharacterNames().empty())
    {
        ImGui::SameLine();
        if (ImGui::Button(Label("Refresh Assets")))
        {
            owner->RefreshStudioObjects();
            owner->RefreshCharacters();
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s", Tr("Reloads the placement choices. Placed actors are not changed."));
        }
    }
    const bool noPlayer = draft.groups.front().rows.empty();
    if (noPlayer && owner->LayoutPlayerDefault())
    {
        AddMenu(Label("+ Player"), LayoutDraft::Player, owner->Players());
    }
    if (owner->Particles().empty() && owner->StaticObjects().empty() && owner->NPCs().empty() &&
        owner->Companions().empty() && owner->Enemies().empty() &&
        std::ranges::none_of(draft.groups, [](const auto& group) { return !group.rows.empty(); }))
    {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", Tr("No placement types or player start configured for this scene."));
        ImGui::TextDisabled("%s", Tr("Use Stage for terrain or Environment for lighting. Use Audio for BGM."));
        return;
    }
    if (noPlayer && !owner->LayoutPlayerDefault())
    {
        ImGui::TextDisabled("%s", Tr("Player (not configured)"));
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s", Tr("This layout has no player start position."));
        }
    }
    ImGui::TextDisabled("%s", Tr("Source layout"));
    const char* axes[] = {"X", "Y", "Z"};
    for (int axis = 0; axis < 3; ++axis)
    {
        AlignColumn(axis, axes[axis]);
    }
    const bool marker = draft.selected && draft.groups[draft.group].kind == LayoutDraft::Marker;
    const bool player = draft.selected && draft.groups[draft.group].kind == LayoutDraft::Player;
    const bool npc = draft.selected && draft.groups[draft.group].kind == LayoutDraft::NPC;
    const float inspectorHeight = (marker ? 416.f : npc ? 330.f : player ? 284.f : 254.f) * scale;
    ImGui::BeginChild("Layout", {0, std::max(80.0f, ImGui::GetContentRegionAvail().y - inspectorHeight)});
    Rows();
    ImGui::EndChild();
    ImGui::Separator();
    if (draft.selected)
    {
        Inspector(scale);
    }
    else
    {
        ImGui::TextDisabled("%s", Tr("Select a row to focus or add at the origin."));
    }
}

// 現在のレイアウトに対する編集をまとめ、配置一覧と選択中の詳細を同じ下書きから表示する。
bool SceneViewer::Session::Layout(SceneEditorTab tab, Application& app, float scale)
{
    const bool stage = tab == SceneEditorTab::Stage;
    bool resume = false;
    ImGui::BeginChild(stage ? "StageTab" : "LayoutTab",
        {0, -ImGui::GetFrameHeightWithSpacing() - ImGui::GetTextLineHeightWithSpacing() - 8 * scale});
    if (stage)
    {
        if (stagePanel.Draw(draft, paths, *owner, *app.GetAssetManager()))
        {
            fit = true;
        }
    }
    else
    {
        Placements(app, scale);
    }
    ImGui::EndChild();
    ImGui::Separator();
    const bool unsavedTabs = EnvironmentDirty() || (hud && hud->Dirty()) || audio.Dirty();
    const bool canRestart = !unsavedTabs && !document.path.empty() && owner->CanReload();
    ImGui::BeginDisabled(!canRestart || (!LayoutDirty() && !document.isNew));
    if (editor::FileButton(Label("Save JSON + restart"), editor::Action::FirstSave))
    {
        auto next = owner->CreateReload();
        if (next && draft.Save(document))
        {
            reload = std::move(next);
            resume = true;
        }
        else
        {
            failed = true;
        }
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip(Tr("Saves Stage and Layout together and restarts.\nSave Environment, Audio and HUD changes first.\n%s"), document.path.c_str());
    }
    files.SaveAs("Layout.json", layoutStatus, [&](const std::string& path) {
        SceneLayoutDocument copy;
        const std::filesystem::path assets(ProjectPaths::Base(*app.GetAssetManager()));
        if (assets.empty())
        {
            return false;
        }
        copy.path = paths.Resolve(path).string();
        copy.isNew = true;
        return draft.Save(copy);
    });
    ImGui::BeginDisabled(!canRestart || document.isNew);
    if (editor::FileButton(Label("Reload")))
    {
        if (LoadSceneLayout(document.path) && (reload = owner->CreateReload()))
        {
            resume = true;
        }
        else
        {
            failed = true;
        }
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
    {
        ImGui::SetTooltip("%s", unsavedTabs ? Tr("Save or discard unsaved Environment, Audio and HUD changes.") :
            !canRestart || document.isNew ? Tr("A saved, reloadable scene is required.") :
            Tr("Discards unsaved changes and reloads the scene from file."));
    }
    // Stage と Layout は同じ下書きを共有する。実行中の表示を戻してから下書きを作り直す。
    if (editor::FileButton(Label("Revert All")))
    {
        Restore();
        draft.RevertAll(document);
        failed = reveal = false;
        layoutStatus.clear();
    }
    ImGui::SetItemTooltip("%s", Tr("Reverts all Stage and Layout changes to when editing began."));
    if (failed)
    {
        ImGui::TextColored({1,0.5f,0.4f,1}, "%s", Tr("File error. Check changes or permissions."));
    }
    else if (!layoutStatus.empty())
    {
        ImGui::TextWrapped("%s", layoutStatus.c_str());
    }
    else if (unsavedTabs)
    {
        ImGui::TextDisabled("%s", Tr("Save or revert changes in Environment, Audio and HUD before restarting."));
    }
    else if (!canRestart)
    {
        ImGui::TextDisabled(Tr("Use Save As. %s"),
            document.path.empty() ? Tr("No scene ID or layout failed to load.") : Tr("No scene restart factory."));
    }
    else
    {
        ImGui::TextDisabled("%s", Tr("Stage and Layout share Layout.json."));
    }
    return resume;
}

} // namespace toy::kit::gear
