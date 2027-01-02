#include "UI/MessageBoxActor.h"
#include "Utils/Log.h"
#include "Camera/OrbitCameraComponent.h"
#include "Engine/Core/Application.h"
#include "KitScenario/Dialogue/DialogueController.h"
#include "KitScene/IScene.h"
#include "KitWorld/Prefab/Prefab.h"
#include <algorithm>
#include <utility>

namespace toy::kit {

DialogueController::DialogueController(IScene& scene, DialogueShot& shot, Display display)
    : mScene(scene), mShot(shot), mDisplay(std::move(display))
{
}

const ScenarioDesc* DialogueController::FindPlayable(const std::string& eventID) const
{
    try
    {
        const auto& scenario = mScene.GetScenario(eventID);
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

bool DialogueController::PrepareReturnView(OrbitCameraComponent& orbit, std::string_view eyeMarker,
                                           std::string_view targetMarker)
{
    auto* cameras = mScene.GetApp()->GetCameraManager();
    const auto* eye = mScene.FindMarker(eyeMarker);
    const auto* target = mScene.FindMarker(targetMarker);
    if (!eye || !target || IsPlaying() || cameras->HasTemporaryView())
    {
        return false;
    }
    const auto direction = target->position - eye->position;
    if (direction.x * direction.x + direction.z * direction.z < .000001f)
    {
        return false;
    }
    const CameraPose pose{eye->position, target->position};
    orbit.InheritView(pose.eye, pose.target);
    cameras->SetManualView(pose.ToViewMatrix());
    return true;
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
        mCaption.clear();
        mPlayer.Play(mScene.GetEventBus(), mDisplay.present, *scenario, std::move(finished),
            mShot.CameraHandler(mScene, {{first.id, first.target}, {second.id, second.target}}),
            mScene.EnvironmentHandler(), [this](ScenarioPlayer::OnEnd finish) { mShot.Return(std::move(finish)); });
        return true;
    }
    catch (const std::exception& error)
    {
        Cancel();
        toy::LogError("Scenario %s: %s", eventID.c_str(), error.what());
        return false;
    }
}

bool DialogueController::PlaySolo(const std::string& eventID, DialogueActor actor)
{
    auto* body = actor.target.Resolve();
    if (IsPlaying() || !body || !body->IsActive())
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
        const auto& cue = scenario->lines.at(scenario->start).camera;
        if (!cue || cue->actor != actor.id)
        {
            return false;
        }
        const auto* eye = mScene.FindMarker(cue->position);
        const auto target = cue->marker.empty() ? std::optional<Vector3>(body->GetPosition())
                                                : body->FindMarkerWorldPosition(cue->marker);
        if (!eye || !target || !mShot.BeginSolo(*body, eye->position,
            *target + Vector3(cue->offset[0], cue->offset[1], cue->offset[2])))
        {
            return false;
        }
        mCaption.clear();
        mPlayer.Play(mScene.GetEventBus(), mDisplay.present, *scenario, {},
            mShot.CameraHandler(mScene, {{actor.id, actor.target}}), mScene.EnvironmentHandler(),
            [this](ScenarioPlayer::OnEnd finish) { mShot.Return(std::move(finish)); });
        return true;
    }
    catch (const std::exception& error)
    {
        Cancel();
        toy::LogError("Scenario %s: %s", eventID.c_str(), error.what());
        return false;
    }
}

void DialogueController::SetCaption(const std::string& text)
{
    auto* box = mDisplay.box;
    if (!box || IsPlaying() || box->IsVisible() || mCaption == text)
    {
        return;
    }
    mCaption = text;
    if (text.empty())
    {
        box->SetEnabled(false);
    }
    else if (box->PreviewMessage(text) > 1)
    {
        LogError("DialogueBox caption exceeds one page: %s", text.c_str());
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
