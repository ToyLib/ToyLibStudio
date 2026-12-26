#include "KitCore/ProjectPaths.h"
#include "EnvironmentJson.h"
#include "SceneLayoutValidation.h"
#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "KitScene/SceneDiagnostics.h"
#include "KitCore/DefinitionPaths.h"
#include "Asset/AssetManager.h"
#include <filesystem>

namespace toy::kit {

void IScene::InspectLayout(SceneDiagnostics& report, const SceneLayoutDesc* layoutDraft) const
{
    const std::string id = GetSceneID();
    const auto* document = GetLayoutDocument();
    report.layoutFile = document ? document->path : mLayoutPath;
    if ((layoutDraft || GetSceneLayoutDesc() || !mLayoutError.empty()) && report.layoutFile.empty())
    {
        report.layoutFile = id + " (C++ Layout)";
    }
    const auto* layout = layoutDraft ? layoutDraft : GetSceneLayoutDesc();
    if (layoutDraft)
    {
        std::string location;
        try
        {
            detail::ValidateSceneLayout(*layoutDraft, location);
        }
        catch (const std::invalid_argument& e)
        {
            report.BlockLayout(id, location + ": " + e.what());
            return;
        }
    }
    else if (!mLayoutError.empty())
    {
        report.BlockLayout(id, mLayoutError);
    }
    if (layout)
    {
        report.CheckLayout(*layout);
        if (!layoutDraft)
        {
            for (const auto& preset : layout->capturePresets)
                if (!mCapturePresets.contains(preset))
                    report.Report(report.layoutFile, preset, "Unregistered capture preset");
        }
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
            if (layout->staging && layout->staging->Contains(p.targetId)) continue;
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
    ValidateHudLayout(layout);
    mCodeHud = std::move(layout);
}

HudLayoutDesc IScene::InspectHud(SceneDiagnostics& report, const HudLayoutDesc* hudDraft) const
{
    HudLayoutDesc hud;
    if (hudDraft)
    {
        report.hudFile = hudDraft->id + ".json";
        try
        {
            ValidateHudLayout(*hudDraft);
            hud = *hudDraft;
        }
        catch (const std::exception& e)
        {
            report.Report(report.hudFile, GetSceneID(), e.what());
            return {};
        }
    }
    else if (mCodeHud)
    {
        report.hudFile = mCodeHud->id + " (C++ HUD)";
        hud = *mCodeHud;
    }
    else
    {
        const std::string id = GetSceneID();
        if (!DefinitionPaths::ValidId(id) || report.assets.SplitPath(toy::Mount::Definitions).first != toy::Mount::Definitions)
        {
            return {};
        }
        const DefinitionPaths paths(report.assets);
        report.hudFile = (paths.Resolve(DefinitionPaths::Scene(id)) / DefinitionPaths::HudAssignmentFile).string();
        try
        {
            const auto assignment = LoadHudAssignment(paths, id);
            report.hudFile = paths.Resolve(DefinitionPaths::HUD(assignment.hudID)).string();
            if (assignment.hudID != id || std::filesystem::exists(report.hudFile))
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
    auto checkItems = [&](const std::vector<HudMenuItem>& items) {
        for (const auto& item : items)
        {
            if (item.event.empty()) continue;
            try
            {
                const auto* event = mEvents->Registry().Find(item.event);
                if (!event) throw std::invalid_argument("Unknown menu event: " + item.event);
                event->ValidatePayload({});
            }
            catch (const std::exception& e) { report.Report(report.hudFile, item.label, e.what()); }
        }
    };
    checkItems(hud.pauseItems);
    for (const auto& slot : hud.slots) if (slot.menu) checkItems(slot.menu->items);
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

std::vector<std::string> IScene::CheckScene(SceneCheckInput input) const
{
    SceneDiagnostics report{*mApp->GetAssetManager()};
    InspectLayout(report, input.layout);
    const auto* environment = input.environment;
    if (!environment && mEnvironment)
    {
        environment = &mEnvironment->Settings();
    }
    if (environment)
    {
        try
        {
            detail::ValidateEnvironment(*environment);
        }
        catch (const std::invalid_argument& e)
        {
            report.Report("Environment", GetSceneID(), e.what());
        }
    }
    const auto& audio = input.audio ? *input.audio : mAudio.Settings();
    if (!audio.Valid())
    {
        report.Report("Audio", GetSceneID(), "Invalid scene audio settings");
    }
    InspectHud(report, input.hud);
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
