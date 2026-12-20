#pragma once

#include "KitCore/ProjectPaths.h"
#include "GearEditor/EditorPanel.h"
#include "KitStudio/StudioPaths.h"
#include "GearEditor/SceneViewer.h"
#include "Layout/LayoutDraft.h"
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
    const SceneDesc& scene;
    LayoutDraft draft;
    std::unique_ptr<HudEditor> hud;
    std::unordered_map<const Vector3*, IScene::PreviewTransform> originals;
    Matrix4 view   { Matrix4::Identity };
    LayoutOverview overview;
    struct PlacementDrag
    {
        size_t group, index;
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
        if (draft.playArea && draft.playArea->Valid())
        {
            return draft.playArea;
        }
        if (!draft.playArea && scene.playArea)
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
    bool dirty     { false };
    bool reveal    { false };
    std::unique_ptr<IScene> reload;

    EnvironmentEditor environmentEditor;
    AudioPanel audio;
    SceneFileControls files;
    StagePanel stagePanel;
    std::string layoutStatus;
    std::vector<std::string> diagnostics;

    // ID のないシーンや読込失敗時も空の下書きから別名保存できる。
    static const SceneDesc& LayoutSource(IScene& owner)
    {
        static const SceneDesc empty{.sourceJson = "{}"};
        if (const auto* layout = owner.GetSceneDesc(); layout && !layout->sourcePath.empty())
        {
            return *layout;
        }
        return empty;
    }

    bool HasCodeLayout() const
    {
        const auto* layout = owner->GetSceneDesc();
        return layout && layout->sourcePath.empty();
    }

    Session(IScene& owner, Application& app)
        : owner(&owner), assetRoot(ProjectPaths::Base(*app.GetAssetManager()).string()), paths(assetRoot),
          scene(LayoutSource(owner)), draft(scene),
          audio(owner.GetAudio()), files(assetRoot) {}

    void Restore()
    {
        if (!HasCodeLayout())
        {
            stagePanel.Restore(*owner, scene);
        }
        for (const auto& [key, transform] : originals)
        {
            if (auto* target = owner->FindPreviewTarget(*key))
            {
                target->set(transform);
            }
        }
        originals.clear();
    }

    Vector3 PlacementPosition(const LayoutDraft::Row& row) const
    {
        auto p = row.Position();
        if (row.data.value("onTop", false))
        {
            owner->SnapToTop(p, row.source);
        }
        return p;
    }

    void Preview(const LayoutDraft::Row& row)
    {
        if (!row.source)
        {
            return;
        }
        auto* target = owner->FindPreviewTarget(*row.source);
        if (!target)
        {
            return;
        }
        auto t = originals.try_emplace(row.source, target->get()).first->second;
        const bool onTop = row.data.value("onTop", false);
        if (onTop || row.initial.value("onTop", false) || row.Position() != *row.source)
        {
            t.position = row.Position();
        }
        const float delta = row.data.value("yaw", 0.f) - row.initial.value("yaw", 0.f);
        if (delta != 0)
        {
            t.rotation = Quaternion::Concatenate(t.rotation, Quaternion(Vector3::UnitY, Math::ToRadians(delta)));
        }
        if (row.data.contains("scale"))
        {
            t.scale = row.data.at("scale").get<float>();
        }
        target->set(t);
        if (onTop && owner->SnapToTop(t.position, row.source))
        {
            target->set(t);
        }
    }

    void AddMenu(const char* title, LayoutDraft::Kind kind, const auto& registry);
    void Rows();
    void Inspector(float scale);
    void Placements(Application& app, float scale);
    bool Layout(SceneEditorTab tab, Application& app, float scale);
};

} // namespace toy::kit::gear
