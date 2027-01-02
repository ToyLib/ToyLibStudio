#pragma once

#include "KitCore/Project/ProjectPaths.h"
#include "GearEditor/EditorPanel.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearEditor/SceneViewer.h"
#include "Layout/LayoutPreview.h"
#include "Layout/LayoutOverview.h"
#include "HUD/HudEditor.h"
#include "Menu/MenuEditor.h"
#include "Layout/StagePanel.h"
#include "Common/SceneFileControls.h"
#include "AudioPanel.h"
#include "DirectionPanel.h"
#include "GearEditor/Environment/EnvironmentEditor.h"
#include "UI/UIStack.h"
#include "KitScene/IScene.h"
#include "Engine/Core/Application.h"
#include "Environment/EnvironmentSystem.h"
#include "Render/IRenderer.h"
#include "Render/LightingManager.h"
#include "Asset/AssetManager.h"
#include "Audio/AudioSystem.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace toy::kit::gear {

// 編集値とプレイ中の座標は分ける。重力などで JSON から移動済みの個体も
// キャンセル時には Viewer を開いた時点の位置に戻す。
struct SceneViewer::Session
{
    IScene* owner{};
    const DefinitionPaths paths;
    const SceneLayoutDocument& document;
    LayoutDraft draft;
    std::unique_ptr<HudEditor> hud;
    MenuEditor menu{paths};
    DirectionPanel direction;
    LayoutPreview preview;
    Matrix4 view{Matrix4::Identity};
    LayoutOverview overview;
    struct PlacementDrag
    {
        size_t group, index;
        int editId;
        Vector3 start;
    };
    std::optional<PlacementDrag> placementDrag;
    bool overhead{};
    bool fit{true};
    float panelShift{};
    std::optional<Matrix4> savedProjection;
    bool savedAtmosphere{true};

    const std::optional<PlayArea>& PreviewArea() const
    {
        if (draft.desc.playArea && draft.desc.playArea->Valid())
        {
            return draft.desc.playArea;
        }
        if (!draft.desc.playArea && document.desc.playArea)
        {
            return owner->GetStage().GetTerrainArea();
        }
        return owner->GetStage().GetPlayArea();
    }

    void RestoreOverview(IRenderer& renderer)
    {
        placementDrag.reset();
        if (!savedProjection)
        {
            return;
        }
        renderer.SetProjectionMatrix(*savedProjection);
        if (auto lighting = renderer.GetLightingManager())
        {
            lighting->SetAtmosphereEnabled(savedAtmosphere);
        }
        savedProjection.reset();
    }

    float angle{};
    float distance{18};
    bool failed{};
    bool LayoutDirty() const { return draft.desc != document.desc; }
    bool reveal{};
    std::unique_ptr<IScene> reload;

    EnvironmentEditor environmentEditor;
    // 補間の残り時間と秒の端数も含めて退避する。
    TimeOfDaySystem pausedClock;
    EnvironmentSnapshot pausedEnvironment;
    std::string editorPreset{"Default"};
    std::string runtimePreset;

    static bool SwitchPresetKeepingPreview(Application& app, EnvironmentEditing& env, const std::string& id)
    {
        const auto clock = *app.GetTimeOfDaySystem();
        const auto snapshot = app.GetEnvironmentSystem()->Capture();
        if (!env.OpenPresetForEditing(id))
        {
            return false;
        }
        *app.GetTimeOfDaySystem() = clock;
        auto preview = snapshot;
        preview.settings = app.GetEnvironmentSystem()->Settings();
        preview.settings.weather.type = snapshot.settings.weather.type;
        app.GetEnvironmentSystem()->Restore(preview);
        return true;
    }

    // ゲームが選んだプリセットを誤って上書きしない。エディタで明示的に選んだものは維持する。
    bool PrepareEnvironment(Application& app, EnvironmentEditing& env)
    {
        if (env.Document().PresetID() == editorPreset)
        {
            return true;
        }
        const auto current = env.Document().PresetID();
        if (env.HasUnsavedChanges() || !SwitchPresetKeepingPreview(app, env, "Default"))
        {
            return false;
        }
        runtimePreset = current == "Default" ? "" : current;
        editorPreset = "Default";
        return true;
    }

    void RestorePhaseEnvironment(Application& app, const TimeOfDaySystem& snapshot,
                                 const EnvironmentSnapshot& environment)
    {
        const auto* phase = owner->Phases().State();
        if (!phase)
        {
            return;
        }
        if (phase->time)
        {
            auto& clock = *app.GetTimeOfDaySystem();
            const bool running = clock.IsRunning();
            const float scale = clock.GetTimeScale();
            clock = snapshot;
            clock.SetRunning(running);
            clock.SetTimeScale(scale);
        }
        auto* system = app.GetEnvironmentSystem();
        // 編集用の設定を適用して消えた補間を、標準天候への復帰中も含めて再開する。
        if (environment.transition.RemainingSeconds() > 0.f && system->WeatherFadeRemaining() == 0.f &&
            phase->weather.value_or(system->Settings().weather.type) == environment.settings.weather.type)
        {
            auto restored = environment;
            restored.settings = system->Settings();
            restored.settings.weather.type = environment.settings.weather.type;
            system->Restore(restored);
        }
        else if (phase->weather && system->Settings().weather.type != *phase->weather)
        {
            system->SetWeather(*phase->weather, system->Settings().weather.intensity);
        }
    }

    AudioPanel audio;
    SceneFileControls files;
    StagePanel stagePanel;
    std::string layoutStatus;
    std::vector<std::string> diagnostics;

    void CheckScene(bool layoutDirty)
    {
        if (layoutDirty)
        {
            owner->PrepareDraftTerrains(draft.desc);
        }
        diagnostics = owner->CheckScene({
            .layout = layoutDirty ? &draft.desc : nullptr,
            .audio = audio.Dirty() ? &audio.Draft() : nullptr,
            .hud = hud && hud->Dirty() ? &hud->hud : nullptr});
        menu.Check(diagnostics);
        direction.Check(paths, owner->GetSceneID(), draft.desc, diagnostics);
    }

    // ID のないシーンや読込失敗時も空の下書きから別名保存できる。
    static const SceneLayoutDocument& LayoutSource(IScene& owner)
    {
        static const SceneLayoutDocument empty;
        const auto* source = owner.Editing().Layout();
        return source ? *source : empty;
    }

    bool EnvironmentDirty() const
    {
        const auto* env = owner->GetEnvironment();
        return env && !env->IsCodeDefined() && owner->Editing().Environment().HasUnsavedChanges();
    }

    bool HasCodeLayout() const
    {
        return owner->GetSceneLayoutDesc() && !owner->Editing().Layout();
    }

    explicit Session(IScene& owner)
        : owner(&owner), paths(owner.Paths()),
          document(LayoutSource(owner)), draft(document, owner.Editing().Layout() ? owner.GetSceneLayoutDesc() : nullptr),
          preview(owner), audio(owner), files(paths) {}

    void Restore()
    {
        if (!HasCodeLayout())
        {
            stagePanel.Restore(*owner, draft.Source());
        }
        preview.RestoreAll();
    }

    Vector3 PlacementPosition(const LayoutDraft::Row& row) const
    {
        auto p = row.Position();
        if (row.OnTop())
        {
            owner->SnapToTop(p, row.source);
        }
        return p;
    }

    void AddMenu(const char* title, LayoutDraft::Kind kind, const auto& registry);
    void Rows();
    void Inspector(float scale);
    void Placements(Application& app, float scale);
    bool Layout(SceneEditorTab tab, Application& app, float scale);
};

} // namespace toy::kit::gear
