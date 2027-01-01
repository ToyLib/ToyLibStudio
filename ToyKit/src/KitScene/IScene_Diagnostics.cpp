#include "Layout/SceneLayoutValidation.h"
#include "KitUI/Menu/MenuJson.h"
#include "KitScene/IScene.h"
#include "KitScene/SceneDiagnostics.h"
#include "Asset/AssetManager.h"

namespace toy::kit {

void IScene::InspectLayout(SceneDiagnostics& report, const SceneLayoutDesc* layoutDraft) const
{
    const std::string id = GetSceneID();
    report.layoutFile = mDefinitions.layoutPath;
    if ((layoutDraft || GetSceneLayoutDesc() || !mDefinitions.layoutError.empty()) && report.layoutFile.empty())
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
    else if (!mDefinitions.layoutError.empty())
    {
        report.BlockLayout(id, mDefinitions.layoutError);
    }
    if (layout)
    {
        report.CheckLayout(*layout, mReferences);
        if (!layoutDraft)
        {
            for (const auto& preset : layout->capturePresets)
            {
                if (!mCapturePresets.contains(preset))
                {
                    report.Report(report.layoutFile, preset, "Unregistered capture preset");
                }
            }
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
            if (layout->staging && layout->staging->Contains(p.targetId))
            {
                continue;
            }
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
            if (mObjectInteractions.contains(p.type) && p.targetId.empty())
            {
                report.BlockLayout(p.type, "Collect requires targetId");
            }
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

void IScene::InspectHud(SceneDiagnostics& report, const HudLayoutDesc& hud) const
{
    report.CheckHud(hud, mHud);
    if (mNeedsDialogueBox && !hud.Find(StandardHud::DialogueBox))
    {
        report.Report(report.hudFile, StandardHud::DialogueBox, "Scenario playback requires DialogueBox");
    }
    auto checkMenu = [&](const std::string& id) {
        if (id.empty())
        {
            return;
        }
        try
        {
            const auto tree = ResolveMenus(Paths(), ReadMenu(Paths(), id));
            const auto providers = MenuProviderIds();
            ValidateMenuTree(tree, mEvents->Registry(), &providers);
            if (id == hud.pauseMenu && tree.at(id).dynamic)
            {
                throw std::runtime_error("Pause menu requires static actions");
            }
        }
        catch (const std::exception& e) { report.Report(report.hudFile, id, e.what()); }
    };
    checkMenu(hud.pauseMenu);
    for (const auto& slot : hud.slots)
    {
        if (slot.menu)
        {
            checkMenu(slot.menu->id);
        }
    }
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
}

std::vector<std::string> IScene::CheckScene(SceneCheckInput input) const
{
    SceneDiagnostics report{Paths()};
    InspectLayout(report, input.layout);
    const auto* environment = input.environment;
    if (!environment && mEnvironment)
    {
        environment = &mEnvironment->Runtime().Settings();
    }
    if (environment)
    {
        try
        {
            environment->Validate();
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
    if (input.hud)
    {
        report.hudFile = DefinitionPaths::HUD(input.hud->id).filename().string();
        try
        {
            input.hud->Validate();
            InspectHud(report, *input.hud);
        }
        catch (const std::exception& e) { report.Report(report.hudFile, GetSceneID(), e.what()); }
    }
    else
    {
        report.hudFile = mHudFile;
        report.issues.insert(report.issues.end(), mHudLoadIssues.begin(), mHudLoadIssues.end());
        if (mHudLoadIssues.empty())
        {
            InspectHud(report, mHud.Layout());
        }
    }
    return std::move(report.issues);
}

} // namespace toy::kit
