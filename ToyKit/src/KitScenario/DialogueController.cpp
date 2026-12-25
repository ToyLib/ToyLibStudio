#include "Utils/Log.h"
#include "KitScenario/DialogueController.h"
#include "KitScene/IScene.h"
#include "KitPrefab/Prefab.h"
#include <algorithm>
#include <utility>

namespace toy::kit {

DialogueController::DialogueController(IScene& scene, DialogueShot& shot, Display display,
                                       const std::filesystem::path& assets)
    : mScene(scene), mShot(shot), mDisplay(std::move(display)), mAssets(assets)
{
}

const ScenarioDesc* DialogueController::FindPlayable(const std::string& eventID) const
{
    try
    {
        // C++ のみのシーンでは Scenarios ディレクトリも不要。
        const auto registered = mScene.mCodeScenarios.find(eventID);
        const bool inScene = registered != mScene.mCodeScenarios.end();
        if (!inScene && !mCatalog)
        {
            mCatalog.emplace().Load(mAssets);
        }
        const auto& scenario = inScene ? registered->second : mCatalog->Get(eventID);
        // リストなしで選択肢を開くと決定通知を受け取れず、会話が終了しない。
        if (!mDisplay.choices && std::ranges::any_of(scenario.lines, [](const auto& entry) {
                return !entry.second.choices.empty();
            }))
        {
            toy::LogError("Scenario %s requires a choice list", eventID.c_str());
            return nullptr;
        }
        return &scenario;
    }
    catch (const std::exception& error)
    {
        toy::LogError("Scenario %s: %s", eventID.c_str(), error.what());
        return nullptr;
    }
}

bool DialogueController::Supports(const std::string& eventID) const
{
    return FindPlayable(eventID) != nullptr;
}

bool DialogueController::Play(const std::string& eventID, DialogueActor first, DialogueActor second,
                              ScenarioPlayer::OnEnd finished, const DialogueShotDesc& desc)
{
    if (IsPlaying())
    {
        return false;
    }
    auto* a = first.target.Resolve();
    auto* b = second.target.Resolve();
    if (!a || !b || !a->IsActive() || !b->IsActive() || first.id == second.id)
    {
        return false;
    }

    try
    {
        const auto* scenario = FindPlayable(eventID);
        if (!scenario)
        {
            return false;
        }
        if (!mShot.Begin(*a, *b, desc))
        {
            return false;
        }
        mPlayer.Play(
            mDisplay.present, *scenario,
            [this, finished = std::move(finished)](const std::string &signal) {
                mShot.Return([finished, signal] {
                    if (finished)
                    {
                        finished(signal);
                    }
                });
            },
            mShot.CameraHandler(mScene, {{first.id, first.target}, {second.id, second.target}}),
            mScene.EnvironmentHandler());
        return true;
    }
    catch (const std::exception& error)
    {
        Cancel();
        toy::LogError("Scenario %s: %s", eventID.c_str(), error.what());
        return false;
    }
}

void DialogueController::Cancel()
{
    if (!IsPlaying())
    {
        return;
    }
    mPlayer.Cancel();
    if (mDisplay.close)
    {
        mDisplay.close();
    }
    mShot.Cancel();
}

} // namespace toy::kit
