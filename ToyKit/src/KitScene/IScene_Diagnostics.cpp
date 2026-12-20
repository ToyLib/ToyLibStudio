#include "KitCore/ProjectPaths.h"
#include "Utils/Log.h"
#include "../KitUI/HUD/HudValidation.h"
#include "KitScene/IScene.h"
#include "KitScene/SceneDiagnostics.h"
#include "KitStudio/StudioPaths.h"
#include "Asset/AssetManager.h"
#include <filesystem>

namespace toy::kit {

void IScene::InspectLayout(SceneDiagnostics& report, const std::string* layoutDraft) const
{
    const std::string id = GetSceneID();
    const auto* document = GetLayoutDocument();
    report.layoutFile = document ? document->path : mLayoutPath;
    if ((GetSceneLayoutDesc() || !mLayoutError.empty()) && report.layoutFile.empty())
    {
        report.layoutFile = id + " (C++ Layout)";
    }
    std::string error = mLayoutError;
    std::optional<SceneLayoutDocument> draft;
    const auto* layout = GetSceneLayoutDesc();
    if (layoutDraft)
    {
        // 下書きの解析に失敗した場合も、読み込み済みのレイアウトに戻さず下書きのエラーを報告する。
        draft = ParseSceneLayoutDocument(report.layoutFile, *layoutDraft, error);
        layout = draft ? &draft->desc : nullptr;
    }
    if (!error.empty())
    {
        report.BlockLayout(id, error);
    }
    if (layout)
    {
        report.CheckLayout(*layout);
        auto missing = [&](const std::string& type, const char* kind) {
            report.Report(report.layoutFile, type, std::string("missing ") + kind + " definition");
        };
        if (mLayoutPlayerDefault)
        {
            const auto& type = layout->player && !layout->player->type.empty() ? layout->player->type : *mLayoutPlayerDefault;
            if (const auto* issue = PlayerIssue(type))
            {
                report.Report(report.layoutFile, type, issue);
            }
        }
        for (const auto& p : layout->npcs)
        {
            if (!NPCs().contains(p.type))
            {
                missing(p.type, "NPC");
            }
        }
        for (const auto& p : layout->companions)
        {
            if (!Companions().contains(p.type))
            {
                missing(p.type, "Companion");
            }
        }
        for (const auto& p : layout->spawners)
        {
            if (!Enemies().contains(p.type))
            {
                missing(p.type, "Enemy");
            }
        }
        for (const auto& p : layout->staticObjects)
        {
            if (!StaticObjects().contains(p.type))
            {
                missing(p.type, "Object");
            }
        }
        for (const auto& p : layout->particles)
        {
            if (!Particles().contains(p.type))
            {
                missing(p.type, "Particle");
            }
        }
        ValidateLayout(*layout, report);
    }
}

void IScene::SetHudLayout(HudLayoutDesc layout)
{
    detail::ValidateHudLayout(layout);
    mCodeHud = std::move(layout);
}

HudLayoutDesc IScene::InspectHud(SceneDiagnostics& report, const HudLayoutDesc* hudDraft) const
{
    HudLayoutDesc hud;
    if (mCodeHud)
    {
        report.hudFile = mCodeHud->id + " (C++ HUD)";
        hud = *mCodeHud;
    }
    else
    {
        const std::string id = GetSceneID();
        if (!StudioPaths::ValidId(id) || report.assets.SplitPath(toy::Mount::Studio).first != toy::Mount::Studio)
        {
            return {};
        }
        const auto base = ProjectPaths::Base(report.assets);
        const StudioPaths paths(base);
        report.hudFile = (paths.Resolve(StudioPaths::Scene(id)) / "HUD.json").string();
        try
        {
            const auto assignment = LoadHudAssignment(base, id);
            report.hudFile = paths.Resolve(StudioPaths::HUD(assignment.hudID)).string();
            if (hudDraft)
            {
                detail::ValidateHudLayout(*hudDraft);
                hud = *hudDraft;
            }
            else if (assignment.hudID != id || std::filesystem::exists(report.hudFile))
            {
                hud = LoadHudLayout(report.hudFile);
            }
        }
        catch (const std::exception& e)
        {
            report.Report(report.hudFile, id, e.what());
            return {};
        }
    }
    report.CheckHud(hud, mHud);
    auto checkCaptures = [&](auto&& self, const std::vector<HudSlotDesc>& slots) -> void {
        for (const auto& slot : slots)
        {
            if (!slot.capturePreset.empty() && !mCapturePresets.contains(slot.capturePreset))
            {
                report.Report(report.hudFile, slot.id, "Unregistered capture preset: " + slot.capturePreset);
            }
            if (!slot.captureId.empty() && !CaptureActor(slot.captureId))
            {
                report.Report(report.hudFile, slot.id, "Missing capture instance: " + slot.captureId);
            }
            self(self, slot.children);
        }
    };
    checkCaptures(checkCaptures, hud.slots);
    ValidateHud(hud, report);
    return hud;
}

std::vector<std::string> IScene::CheckScene(const std::string* layoutDraft, const HudLayoutDesc* hudDraft) const
{
    SceneDiagnostics report{*mApp->GetAssetManager()};
    InspectLayout(report, layoutDraft);
    InspectHud(report, hudDraft);
    return std::move(report.issues);
}

void IScene::ReloadHud()
{
    SceneDiagnostics report{*mApp->GetAssetManager()};
    auto layout = InspectHud(report, nullptr);
    for (const auto& issue : report.issues)
    {
        toy::LogWarn("[Scene] %s", issue.c_str());
    }
    mHud.SetLayout(std::move(layout), GetUIRootRect(mApp->GetRenderer()));
}

} // namespace toy::kit
