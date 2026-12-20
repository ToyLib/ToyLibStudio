#include "KitCore/ProjectPaths.h"
#include "../SceneViewerSession.h"

namespace toy::kit::gear {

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
        ImGui::SetTooltip("No %s registered for this scene.",
            kind == LayoutDraft::Particle ? "particles" : kind == LayoutDraft::Static ? "static objects" : kind == LayoutDraft::NPC ? "NPCs" :
            kind == LayoutDraft::Companion ? "companions" : kind == LayoutDraft::Player ? "players" : "enemy types");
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
                    dirty = reveal = true;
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
            dirty = reveal = true;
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
        const auto title = (g.kind == LayoutDraft::Enemy ? "Spawn / " : "") + g.name +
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
                const auto type = r.data.value(g.kind == LayoutDraft::Marker ? "id" : "type", g.name);
                const bool missing = (g.kind == LayoutDraft::Player && owner->LayoutPlayerDefault() &&
                                      owner->PlayerIssue(r.data.value("type", *owner->LayoutPlayerDefault()))) ||
                                     (g.kind == LayoutDraft::Particle && !owner->Particles().contains(type)) ||
                                     (g.kind == LayoutDraft::Static && !owner->StaticObjects().contains(type)) ||
                                     (g.kind == LayoutDraft::Companion && !owner->Companions().contains(type)) ||
                                     (g.kind == LayoutDraft::NPC && !owner->NPCs().contains(type)) ||
                                     (g.kind == LayoutDraft::Enemy && !owner->Enemies().contains(g.name));
                char text[192];
                std::snprintf(text, sizeof(text), "%c %02zu  %-16s %8.2f %8.2f %8.2f###row",
                    missing ? '!' : !r.source ? '+' : r.initial != r.data ? '*' : ' ', j + 1,
                    type.c_str(), pos.x, pos.y, pos.z);
                ImGui::PushID(static_cast<int>(j));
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
                        ImGui::SetTooltip("Missing definition in %s for %s. Placement will be kept.",
                                          g.name.c_str(), type.c_str());
                    }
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
    if (ImGui::Checkbox("Top View", &overhead))
    {
        fit = true;
    }
    ImGui::SetItemTooltip("真上から配置を確認します。点を左クリックで選択、左ドラッグで配置を移動。右ドラッグで視点を移動、ホイールで拡大縮小。");
    if (overhead)
    {
        ImGui::SameLine();
        if (ImGui::Button("Fit All"))
        {
            fit = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!draft.selected);
        if (ImGui::Button("Center Selected") && draft.selected)
        {
            overview.center = draft.Current().Position();
            fit = false;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(105 * scale);
        ImGui::SliderFloat("Zoom", &overview.zoom, .25f, 10.f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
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
    AddMenu("+ Static", LayoutDraft::Static, owner->StaticObjects());
    ImGui::SameLine();
    AddMenu("+ NPC", LayoutDraft::NPC, owner->NPCs());
    ImGui::SameLine();
    AddMenu("+ Spawn", LayoutDraft::Enemy, owner->Enemies());
    ImGui::SameLine();
    if (ImGui::Button("+ Marker"))
    {
        draft.Add(LayoutDraft::Marker, {});
        dirty = reveal = true;
    }
    ImGui::SetItemTooltip("選択中の配置の座標に、未選択なら原点に地点を追加します。");
    AddMenu("+ Companion", LayoutDraft::Companion, owner->Companions());
    ImGui::SameLine();
    AddMenu("+ Particle", LayoutDraft::Particle, owner->Particles());
    if (paths.Enabled() || !owner->CharacterNames().empty())
    {
        ImGui::SameLine();
        if (ImGui::Button("Refresh Assets"))
        {
            owner->RefreshStudioObjects();
            owner->RefreshCharacters();
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("配置候補を読み直します。配置済みのアクターは変わりません。");
        }
    }
    const bool noPlayer = draft.groups.front().rows.empty();
    if (noPlayer && owner->LayoutPlayerDefault())
    {
        AddMenu("+ Player", LayoutDraft::Player, owner->Players());
    }
    if (owner->Particles().empty() && owner->StaticObjects().empty() && owner->NPCs().empty() &&
        owner->Companions().empty() && owner->Enemies().empty() &&
        std::ranges::none_of(draft.groups, [](const auto& group) { return !group.rows.empty(); }))
    {
        ImGui::Spacing();
        ImGui::TextWrapped("No placement types or player start configured for this scene.");
        ImGui::TextDisabled("Use Stage for terrain or Environment for lighting. Use Audio for BGM.");
        return;
    }
    if (noPlayer && !owner->LayoutPlayerDefault())
    {
        ImGui::TextDisabled("Player (not configured)");
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("This layout has no player start position.");
        }
    }
    ImGui::TextDisabled("     Source layout          X        Y        Z");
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
        ImGui::TextDisabled("Select a row to focus or add at the origin.");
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
            dirty = true;
        }
    }
    else
    {
        Placements(app, scale);
    }
    ImGui::EndChild();
    ImGui::Separator();
    const bool unsavedTabs = (hud && hud->Dirty()) || audio.Dirty();
    const bool canRestart = !unsavedTabs && !scene.sourcePath.empty() && owner->CanReload();
    ImGui::BeginDisabled(!canRestart || (!dirty && !scene.newLayout));
    if (editor::FileButton("Save JSON + restart", editor::Action::FirstSave))
    {
        auto next = owner->CreateReload();
        if (next && SaveSceneLayout(scene, draft.Serialize().dump()))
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
        ImGui::SetTooltip("Stage と Layout を一緒に保存して再起動します。\nEnvironment、Audio、HUD の変更は先に別途保存してください。\n%s", scene.sourcePath.c_str());
    }
    files.SaveAs("Layout.json", layoutStatus, [&](const std::string& path) {
        SceneDesc copy;
        const std::filesystem::path assets(ProjectPaths::Base(*app.GetAssetManager()));
        if (assets.empty())
        {
            return false;
        }
        copy.sourcePath = paths.Resolve(path).string();
        copy.newLayout = true;
        return SaveSceneLayout(copy, draft.Serialize().dump());
    });
    ImGui::BeginDisabled(!canRestart || scene.newLayout);
    if (editor::FileButton("Reload"))
    {
        if (LoadSceneDesc(scene.sourcePath) && (reload = owner->CreateReload()))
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
        ImGui::SetTooltip("%s", unsavedTabs ? "Audio と HUD の未保存の変更を保存または破棄してください。" :
            !canRestart || scene.newLayout ? "再読み込み可能な保存済みシーンが必要です。" :
            "未保存の変更を破棄し、ファイルからシーンを読み直します。");
    }
    // Stage と Layout は同じ下書きを共有する。実行中の表示を戻してから下書きを作り直す。
    if (editor::FileButton("Reset All"))
    {
        Restore();
        draft = LayoutDraft(scene);
        dirty = failed = reveal = false;
        layoutStatus.clear();
    }
    ImGui::SetItemTooltip("Stage と Layout の変更をすべて編集開始時の状態に戻します。");
    if (failed)
    {
        ImGui::TextColored({1,0.5f,0.4f,1}, "File error. Check changes or permissions.");
    }
    else if (!layoutStatus.empty())
    {
        ImGui::TextWrapped("%s", layoutStatus.c_str());
    }
    else if (unsavedTabs)
    {
        ImGui::TextDisabled("Save or reset changes in Audio and HUD before restarting.");
    }
    else if (!canRestart)
    {
        ImGui::TextDisabled("Use Save As. %s",
            scene.sourcePath.empty() ? "No scene ID or layout failed to load." : "No scene restart factory.");
    }
    else
    {
        ImGui::TextDisabled("Stage and Layout share Layout.json. Save Environment first.");
    }
    return resume;
}

} // namespace toy::kit::gear
