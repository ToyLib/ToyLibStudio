#pragma once

#include "KitCore/ProjectPaths.h"
#include "GearEditor/EditorPanel.h"
#include "KitStudio/StudioPaths.h"
#include "GearEditor/SceneViewer.h"
#include "Layout/LayoutPreview.h"
#include "Layout/LayoutOverview.h"
#include "HUD/HudEditor.h"
#include "Layout/StagePanel.h"
#include "Common/SceneFileControls.h"
#include "AudioPanel.h"
#include "GearEditor/Environment/EnvironmentEditor.h"
#include "UI/UIStack.h"
#include "KitScene/IScene.h"
#include "Engine/Core/Application.h"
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
    IScene* owner { nullptr };
    const std::string assetRoot;
    const StudioPaths paths;
    const SceneLayoutDocument& document;
    LayoutDraft draft;
    std::unique_ptr<HudEditor> hud;
    LayoutPreview preview;
    Matrix4 view   { Matrix4::Identity };
    LayoutOverview overview;
    struct PlacementDrag
    {
        size_t group, index;
        int editId;
        Vector3 start;
    };
    std::optional<PlacementDrag> placementDrag;
    bool overhead { false };
    bool fit { true };
    float panelShift {};
    std::optional<Matrix4> savedProjection;
    bool savedAtmosphere { true };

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

    float angle    { 0 };
    float distance { 18 };
    bool failed    { false };
    bool LayoutDirty() const { return draft.desc != document.desc; }
    bool reveal    { false };
    std::unique_ptr<IScene> reload;

    EnvironmentEditor environmentEditor;
    AudioPanel audio;
    SceneFileControls files;
    StagePanel stagePanel;
    std::string layoutStatus;
    std::vector<std::string> diagnostics;

    // ID のないシーンや読込失敗時も空の下書きから別名保存できる。
    static const SceneLayoutDocument& LayoutSource(IScene& owner)
    {
        static const SceneLayoutDocument empty;
        const auto* source = owner.GetLayoutDocument();
        return source ? *source : empty;
    }

    bool EnvironmentDirty() const
    {
        const auto* env = owner->GetEnvironment();
        return env && !env->IsCodeDefined() && env->HasUnsavedChanges();
    }

    bool HasCodeLayout() const
    {
        return owner->GetSceneLayoutDesc() && !owner->GetLayoutDocument();
    }

    Session(IScene& owner, Application& app)
        : owner(&owner), assetRoot(ProjectPaths::Base(*app.GetAssetManager()).string()), paths(assetRoot),
          document(LayoutSource(owner)), draft(document, owner.GetLayoutDocument() ? owner.GetSceneLayoutDesc() : nullptr),
          preview(owner), audio(owner.GetAudio()), files(assetRoot) {}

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
