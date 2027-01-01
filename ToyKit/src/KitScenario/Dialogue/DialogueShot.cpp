#include "Utils/Log.h"
#include "KitScenario/Dialogue/DialogueShot.h"
#include "Engine/Core/Application.h"
#include "KitWorld/Prefab/Prefab.h"
#include "KitScene/IScene.h"
#include <cmath>
#include <utility>

namespace toy::kit {

namespace {
std::optional<Vector3> FocusPoint(const Prefab& actor, const std::string& marker)
{
    if (marker.empty())
    {
        return actor.GetPosition();
    }
    return actor.FindMarkerWorldPosition(marker);
}
} // namespace

DialogueShot::DialogueShot(Application* app)
    : UIScreen(app)
{
    SetPausesGame(true);
    SetKeepEnvironmentRunning(true);
    SetModal(true);
    SetTransition({.duration = 0.f});
}

DialogueShot::~DialogueShot()
{
    Cancel();
}

bool DialogueShot::BeginSolo(Prefab& actor, const Vector3& eye, const Vector3& target)
{
    if (IsPlaying() || (eye - target).IsZero())
    {
        return false;
    }
    mViewID = GetApp()->GetCameraManager()->BeginTemporaryView(eye, target, 0.f);
    if (!mViewID)
    {
        return false;
    }
    mFirst = {actor.GetTargetHandle(), actor.GetRotation(), actor.GetRotation()};
    mSecond = {};
    mFacing = Tween(0.f);
    mDuration = 0.f;
    Show();
    return true;
}

bool DialogueShot::Begin(Prefab& first, Prefab& second, const DialogueShotDesc& desc)
{
    if (IsPlaying() || &first == &second || !std::isfinite(desc.duration) || desc.duration < 0.f)
    {
        return false;
    }
    const auto a = first.GetPosition();
    const auto b = second.GetPosition();
    Vector3 towardFirst = a - b;
    towardFirst.y = 0.f;
    if (towardFirst.IsZero())
    {
        towardFirst = Vector3::UnitZ;
    }
    towardFirst.Normalize();

    // 二人を斜め横から捉え、二人目の顔が見えやすい側を選ぶ。
    Vector3 side = Vector3::Cross(Vector3::UnitY, towardFirst);
    if (Vector3::Dot(side, second.GetForward()) < 0.f)
    {
        side = side * -1.f;
    }
    const auto center = (a + b) * .5f;
    const auto eye = center + side * desc.sideDistance + towardFirst * desc.towardFirst
                   + Vector3(0, desc.eyeHeight, 0);
    const auto target = center + Vector3(0, desc.targetHeight, 0);
    mViewID = GetApp()->GetCameraManager()->BeginTemporaryView(eye, target, desc.duration);
    if (!mViewID)
    {
        return false;
    }

    mFirst = {first.GetTargetHandle(), first.GetRotation(),
              Quaternion(Vector3::UnitY, std::atan2(-towardFirst.x, -towardFirst.z))};
    mSecond = {second.GetTargetHandle(), second.GetRotation(),
               Quaternion(Vector3::UnitY, std::atan2(towardFirst.x, towardFirst.z))};
    mDuration = desc.duration;
    mFacing = Tween(mDuration * .5f, Ease::SmoothStep);
    if (mFacing.IsFinished())
    {
        FaceEachOther(1.f);
    }
    Show();
    return true;
}

ScenarioPlayer::OnCamera DialogueShot::CameraHandler(const IScene& scene, std::map<std::string, TargetHandle> cast)
{
    return [this, &scene, cast = std::move(cast)](const ScenarioCamera& cue) {
        const auto* marker = scene.FindMarker(cue.position);
        const auto it = cast.find(cue.actor);
        auto* actor = it == cast.end() ? nullptr : it->second.Resolve();
        if (marker && actor && actor->IsActive())
        {
            const Vector3 offset(cue.offset[0], cue.offset[1], cue.offset[2]);
            const auto point = FocusPoint(*actor, cue.marker);
            if (!point)
            {
                toy::LogWarn("DialogueShot: missing marker '%s' on '%s'", cue.marker.c_str(), cue.actor.c_str());
                return;
            }
            const auto target = *point + offset;
            if (GetApp()->GetCameraManager()->RetargetTemporaryView(mViewID,
                    marker->position, target, cue.duration))
            {
                mFocus = Focus{it->second, marker->position, offset, target, cue.marker};
                return;
            }
        }
        toy::LogWarn("DialogueShot: cannot frame actor '%s' from marker '%s'", cue.actor.c_str(), cue.position.c_str());
    };
}

void DialogueShot::Return(std::function<void()> done)
{
    if (!IsPlaying())
    {
        return;
    }
    auto* cameras = GetApp()->GetCameraManager();
    // 早送り時も二人とカメラを同時に戻す。
    const float seconds = mFocus ? mDuration : mDuration * std::sqrt(cameras->TemporaryViewWeight(mViewID));
    if (!cameras->ReturnTemporaryView(mViewID, seconds))
    {
        return;
    }
    mDone = std::move(done);
    mFacing.Retarget(0.f, seconds);
}

void DialogueShot::Cancel()
{
    if (!IsPlaying())
    {
        return;
    }
    GetApp()->GetCameraManager()->CancelTemporaryView(mViewID);
    Finish(false);
}

void DialogueShot::OnUpdate(float dt)
{
    if (!IsPlaying())
    {
        return;
    }
    using State = CameraManager::ViewState;
    const auto state = GetApp()->GetCameraManager()->UpdateTemporaryView(mViewID, dt);
    if (state == State::Restored || state == State::Inactive)
    {
        Finish(state == State::Restored);
        return;
    }
    if (state == State::Holding && mFocus)
    {
        if (auto* actor = mFocus->actor.Resolve(); actor && actor->IsActive())
        {
            if (const auto point = FocusPoint(*actor, mFocus->marker))
            {
                const auto target = *point + mFocus->offset;
                if (target != mFocus->target && GetApp()->GetCameraManager()->RetargetTemporaryView(
                        mViewID, mFocus->eye, target, 0.f))
                {
                    mFocus->target = target;
                }
            }
        }
    }
    // 構図が確定した後も、選択肢の表示中を含めて二人の待機モーションを進める。
    if (auto* first = mFirst.actor.Resolve())
    {
        first->UpdatePausedIdle(dt);
    }
    if (auto* second = mSecond.actor.Resolve())
    {
        second->UpdatePausedIdle(dt);
    }
    if (!mFacing.IsFinished())
    {
        mFacing.Update(dt);
        FaceEachOther(mFacing.GetValue());
    }
}

void DialogueShot::Finish(bool completed)
{
    auto done = std::exchange(mDone, {});
    mViewID = 0;
    mFocus.reset();
    FaceEachOther(0.f);
    Hide();
    if (completed && done)
    {
        done();
    }
}

void DialogueShot::Turn::Apply(float weight) const
{
    if (auto* body = actor.Resolve())
    {
        body->SetRotation(weight == 0.f ? from : Quaternion::Slerp(from, to, weight));
    }
}

void DialogueShot::FaceEachOther(float weight)
{
    mFirst.Apply(weight);
    mSecond.Apply(weight);
}

} // namespace toy::kit
